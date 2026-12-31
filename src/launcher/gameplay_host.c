// GamePlay-Tesla native X11 host & control daemon (GPL-3.0).
// - Opens in side-panel (1180x1020) by default and launches Steam login UI via gamescope :1.
// - Top 48px touch toolbar: [Full/Side] [Steam] [Library] [Close] + free disk display.
// - Library tab lists installed Steam games (appmanifest_*.acf), supports 2-tap safe delete.
// - Fullscreen expansion requires parked safety gate (--park-confirmed or IPC "park 1").
#define _GNU_SOURCE
#include <X11/Xatom.h>
#include <X11/keysym.h>
#include <time.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <X11/extensions/shape.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/prctl.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../gameview/gameplay_protocol.h"
#include "steam_acf.h"
#include "steam_overlay.h"
#include "gameplay_perf.h"

static volatile sig_atomic_t g_stop = 0;
static volatile sig_atomic_t g_worker_pid = 0;
static volatile sig_atomic_t g_session_pid = 0;
static void on_sig(int sig) {
    (void)sig;
    g_stop = 1;
    if (g_worker_pid > 0) kill((pid_t)g_worker_pid, SIGTERM);
}
static int ignore_x_err(Display *d, XErrorEvent *e) { (void)d; (void)e; return 0; }

typedef struct {
    int fullscreen;
    int tab_library;
    int park_confirmed;
    int pending_delete_idx;
    int width;
    int height;
    int game_count;
    gpt_game_entry_t games[GPT_MAX_GAMES];
    char status_msg[160];
    char steamapps_dir[256];
    char storage_script[256];
    char session_script[256];
    char sock_path[128];
    char parent_hex[32];
    int exit_on_close;
    int session_closed;
    int touch_log_count;
    int gs_input_log_count;
    int xtst_logged;
    Window focused_steam_win;
    Window game_window;
    int wide_game;
    gpt_quality_t quality;
    int quality_dirty;
    int64_t full_play_until, launch_hold_until, mode_sent_ms, verify_after;
    time_t dxvk_since;
    int buffer_w, buffer_h;
    int debug;
    int debug_supported;
    Window perf_window;
    int perf_mapped;
    int64_t perf_next_ms;
    gpt_perf_sources_t perf_sources;
    int side_canvas;
    int64_t refresh_canvas_ms;
    int restore_canvas;
    int nested_w, nested_h;
    int focused_steam_w;
    int focused_steam_h;
    Window gs_win;
    Display *gs_dpy;
    int (*fn_xtst_motion)(Display *, int, int, int, unsigned long);
    int (*fn_xtst_button)(Display *, unsigned int, int, unsigned long);
    int (*fn_xtst_key)(Display *, unsigned int, int, unsigned long);
    gpt_overlay_t overlay;
    Window gesture_game;
    int gesture_moved;
    Atom mode_atom;
    Atom state_atom;
    int last_mode_prop;
    int qtcar_managed;
    int64_t full_request_deadline;
    int64_t park_notice_until;
    pid_t session_pid;
    int64_t display_ready_deadline;
    Display *dpy;
    Window root;
    Window win;
    Window parent_win;
    GC gc;
    int listen_fd;
    int touch_down;
    int touch_scrolling;
    int touch_btn_pressed;
    int touch_down_gx;
    int touch_down_gy;
    int touch_last_gx;
    int touch_last_gy;
    int touch_scroll_accum;
    Window touch_target_win;
} host_state_t;

// Keep the supervising process independent of Xlib. A fatal I/O callback
// cannot safely reconnect or return to Xlib on the failed display.
enum { GPT_NESTED_X_LOST = 75 };
static host_state_t *io_host;

static void on_nested_timeout(int sig) {
    (void)sig;
    static const char msg[] = "gameplay-host: nested X11 handshake timed out\n";
    ssize_t ignored = write(STDERR_FILENO, msg, sizeof(msg) - 1);
    (void)ignored;
    if (g_session_pid > 0) {
        kill(-(pid_t)g_session_pid, SIGKILL);
        kill((pid_t)g_session_pid, SIGKILL);
    }
    _exit(g_stop ? 0 : GPT_NESTED_X_LOST);
}

static void fmt_bytes(uint64_t b, char *out, size_t sz) {
    double gb = (double)b / (1024.0 * 1024.0 * 1024.0);
    if (gb >= 1.0) snprintf(out, sz, "%.1f GB", gb);
    else snprintf(out, sz, "%.0f MB", (double)b / (1024.0 * 1024.0));
}

static unsigned long get_color(Display *dpy, unsigned long rgb) {
    int scr = DefaultScreen(dpy);
    (void)scr;
    return rgb;
}

static void refresh_library(host_state_t *st) {
    st->game_count = gpt_scan_steamapps(st->steamapps_dir, st->games, GPT_MAX_GAMES);
    // The car's Steam client stores libraryfolders.vdf in its own steamapps,
    // not on the persistent games partition. Keep explicit --steamapps isolated.
    if (strcmp(st->steamapps_dir, "/mnt/gameplay-games/steamapps") == 0) {
        const char *base = getenv("GPT_RUNTIME_BASE");
        if (!base || !*base) base = "/mnt/steam/steam_verify";
        char dir[256];
        int n = snprintf(dir, sizeof(dir), "%s/steam/steamapps", base);
        if (n > 0 && (size_t)n < sizeof(dir))
            st->game_count = gpt_scan_libraries(dir, st->games, st->game_count, GPT_MAX_GAMES);
    }
    st->pending_delete_idx = -1;
}

static void terminate_session(host_state_t *st) {
    pid_t pid = st->session_pid;
    if (pid <= 0) return;
    // Only signal the child we launched, never any other gamescope or Wine.
    kill(-pid, SIGTERM);
    kill(pid, SIGTERM); // The child may not have called setsid yet.
    for (int i = 0; i < 20; ++i) {
        siginfo_t info = {0};
        if (waitid(P_PID, (id_t)pid, &info, WEXITED | WNOHANG | WNOWAIT) < 0) {
            if (errno == EINTR) continue;
            if (errno == ECHILD) { st->session_pid = -1; g_session_pid = 0; return; }
            break;
        }
        if (info.si_pid == pid) break;
        usleep(100000);
    }
    // Keep the leader unreaped until after signalling its group. Gamescope
    // can leave a forked helper and another Xwayland even after it exits.
    kill(-pid, SIGKILL);
    kill(pid, SIGKILL);
    waitpid(pid, NULL, WNOHANG);
    st->session_pid = -1;
    g_session_pid = 0;
}

static int on_x_io_error(Display *dpy) {
    int nested = io_host && io_host->dpy && dpy != io_host->dpy;
    int code = g_stop ? 0 : nested ? GPT_NESTED_X_LOST : 1;
    const char *msg = nested ? "gameplay-host: nested Xwayland connection lost\n" :
                               "gameplay-host: primary X11 connection lost\n";
    ssize_t ignored = write(STDERR_FILENO, msg, strlen(msg));
    (void)ignored;
    if (io_host) terminate_session(io_host);
    _exit(code);
}

static void stop_session(host_state_t *st) {
    if (st->gs_dpy) {
        alarm(5);
        XCloseDisplay(st->gs_dpy);
        alarm(0);
        st->gs_dpy = NULL;
    }
    st->display_ready_deadline = 0;
    st->gs_win = None;
    st->refresh_canvas_ms = 0;
    st->restore_canvas = 0;
    st->game_window = None;
    st->wide_game = 0;
    st->quality_dirty = 0;
    st->nested_w = st->nested_h = 0;
    st->full_play_until = st->launch_hold_until = 0;
    st->buffer_w = st->buffer_h = 0;
    st->focused_steam_win = None;
    st->focused_steam_w = 0;
    st->focused_steam_h = 0;
    st->touch_down = 0;
    st->touch_scrolling = 0;
    st->touch_btn_pressed = 0;
    st->touch_target_win = None;
    terminate_session(st);
}

static int is_gamescope_window(Display *dpy, Window w) {
    XClassHint ch;
    memset(&ch, 0, sizeof(ch));
    if (!XGetClassHint(dpy, w, &ch)) return 0;
    int match = (ch.res_class && strcasecmp(ch.res_class, "gamescope") == 0) ||
                (ch.res_name && strcasecmp(ch.res_name, "gamescope") == 0);
    if (ch.res_name) XFree(ch.res_name);
    if (ch.res_class) XFree(ch.res_class);
    return match;
}

static int content_top(const host_state_t *st);

static void maybe_embed_gamescope(host_state_t *st) {
    if (st->session_pid <= 0 || st->gs_win != None) return;
    Window root_ret = None, parent_ret = None, *kids = NULL;
    unsigned int nkids = 0;
    if (!XQueryTree(st->dpy, st->root, &root_ret, &parent_ret, &kids, &nkids)) return;
    for (unsigned int i = 0; i < nkids; ++i) {
        if (kids[i] == st->win) continue;
        if (is_gamescope_window(st->dpy, kids[i])) {
            st->gs_win = kids[i];
            int top = content_top(st);
            int ch = st->height - top;
            if (ch < 64) ch = 64;
            XReparentWindow(st->dpy, st->gs_win, st->win, 0, top);
            XMoveResizeWindow(st->dpy, st->gs_win, 0, top,
                              (unsigned int)st->width, (unsigned int)ch);
            if (!st->tab_library && !st->session_closed) {
                XMapRaised(st->dpy, st->gs_win);
            } else {
                XUnmapWindow(st->dpy, st->gs_win);
            }
            XClearArea(st->dpy, st->win, 0, 0, (unsigned int)st->width, (unsigned int)st->height, True);
            XFlush(st->dpy);
            snprintf(st->status_msg, sizeof(st->status_msg), "Steam UI embedded (gamescope :1)");
            fprintf(stderr, "gameplay-host: embedded gamescope win=0x%lx (%dx%d)\n",
                    (unsigned long)st->gs_win, st->width, ch);
            fflush(stderr);
            break;
        }
    }
    if (kids) XFree(kids);
}

static int content_top(const host_state_t *st) {
    return st->fullscreen && !st->tab_library && !st->session_closed && st->gs_win
               ? 0 : GPT_TOOLBAR_HEIGHT;
}

static void notify_gs_configure(host_state_t *st, int y, int w, int h) {
    if (!st->gs_win) return;
    XEvent cev;
    memset(&cev, 0, sizeof(cev));
    cev.type = ConfigureNotify;
    cev.xconfigure.display = st->dpy;
    cev.xconfigure.event = st->gs_win;
    cev.xconfigure.window = st->gs_win;
    cev.xconfigure.x = 0;
    cev.xconfigure.y = y;
    cev.xconfigure.width = w;
    cev.xconfigure.height = h;
    cev.xconfigure.border_width = 0;
    cev.xconfigure.above = None;
    cev.xconfigure.override_redirect = False;
    XSendEvent(st->dpy, st->gs_win, False, StructureNotifyMask, &cev);
}

static void calc_gs_geometry(const host_state_t *st, int *y_out, int *w_out, int *h_out) {
    int y = content_top(st);
    int ch = st->height - y;
    if (ch < 64) ch = 64;
    // This gamescope build retains the original SDL output aspect after a
    // nested mode change. Center the padded canvas; the host clips only bars.
    if (st->side_canvas && st->wide_game && st->fullscreen) {
        int canvas = (st->width * (GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT) +
                      GPT_SIDE_WIDTH - 1) / GPT_SIDE_WIDTH;
        if (canvas > ch) {
            y -= (canvas - ch) / 2;
            ch = canvas;
        }
    }
    *y_out = y;
    *w_out = st->width;
    *h_out = ch;
}

static void sync_gamescope_visibility(host_state_t *st) {
    if (!st->gs_win) return;
    if (!st->tab_library && !st->session_closed) {
        int y = 0, w = 0, ch = 0;
        calc_gs_geometry(st, &y, &w, &ch);
        XMoveResizeWindow(st->dpy, st->gs_win, 0, y,
                          (unsigned int)w, (unsigned int)ch);
        XMapRaised(st->dpy, st->gs_win);
        notify_gs_configure(st, y, w, ch);
        if (st->perf_mapped) XRaiseWindow(st->dpy, st->perf_window);
    } else {
        XUnmapWindow(st->dpy, st->gs_win);
    }
    XFlush(st->dpy);
}

static Display *open_gamescope_display(host_state_t *st, char *used_out, size_t used_sz) {
    (void)st;
    // Gamescope usually grabs :1, or :2..:5 if another Xwayland is still exiting.
    for (int n = 1; n <= 5; ++n) {
        char disp[16], sock[64];
        snprintf(disp, sizeof(disp), ":%d", n);
        snprintf(sock, sizeof(sock), "/tmp/.X11-unix/X%d", n);
        if (access(sock, F_OK) != 0) continue;
        Display *d = XOpenDisplay(disp);
        if (!d) continue;
        // Confirm this Xwayland actually hosts steamcompmgr or steamwebhelper/steam.
        Window root = DefaultRootWindow(d), rr = None, pr = None, *kids = NULL;
        unsigned int nk = 0;
        int match = 0;
        if (XQueryTree(d, root, &rr, &pr, &kids, &nk)) {
            for (unsigned int i = 0; i < nk; ++i) {
                char *nm = NULL;
                if (XFetchName(d, kids[i], &nm) && nm) {
                    if (strcmp(nm, "steamcompmgr") == 0 || strcmp(nm, "Steam") == 0) match = 1;
                    XFree(nm);
                }
                if (match) break;
            }
            if (kids) XFree(kids);
        }
        if (match) {
            if (used_out && used_sz) snprintf(used_out, used_sz, "%s", disp);
            return d;
        }
        XCloseDisplay(d);
    }
    return NULL;
}

static int ensure_gs_xtest(host_state_t *st) {
    if (!st->fn_xtst_motion || !st->fn_xtst_button) {
        void *h = dlopen("libXtst.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!h) {
            if (!st->xtst_logged) {
                st->xtst_logged = 1;
                fprintf(stderr, "gameplay-host: dlopen(libXtst.so.6) failed: %s\n", dlerror());
                fflush(stderr);
            }
            return 0;
        }
        void *sym_motion = dlsym(h, "XTestFakeMotionEvent");
        void *sym_button = dlsym(h, "XTestFakeButtonEvent");
        if (!sym_motion || !sym_button) {
            if (!st->xtst_logged) {
                st->xtst_logged = 1;
                fprintf(stderr, "gameplay-host: dlsym(XTest*) failed\n");
                fflush(stderr);
            }
            return 0;
        }
        memcpy(&st->fn_xtst_motion, &sym_motion, sizeof(sym_motion));
        memcpy(&st->fn_xtst_button, &sym_button, sizeof(sym_button));
        void *sym_key = dlsym(h, "XTestFakeKeyEvent");
        memcpy(&st->fn_xtst_key, &sym_key, sizeof(sym_key));
    }
    if (!st->gs_dpy && st->gs_win != None) {
        char disp[16] = "";
        // Gamescope can leave a listening socket behind without an Xwayland
        // process; XOpenDisplay may then block indefinitely during setup.
        alarm(5);
        st->gs_dpy = open_gamescope_display(st, disp, sizeof(disp));
        alarm(0);
        if (st->gs_dpy) st->display_ready_deadline = 0;
        if (st->gs_dpy || !st->xtst_logged) {
            st->xtst_logged = 1;
            int rw = st->gs_dpy ? DisplayWidth(st->gs_dpy, DefaultScreen(st->gs_dpy)) : 0;
            int rh = st->gs_dpy ? DisplayHeight(st->gs_dpy, DefaultScreen(st->gs_dpy)) : 0;
            fprintf(stderr, "gameplay-host: xtst_ok=%d disp=%s gs_dpy=%p root=%dx%d\n",
                    st->gs_dpy ? 1 : 0, disp[0] ? disp : "none", (void *)st->gs_dpy, rw, rh);
            fflush(stderr);
        }
    }
    return st->gs_dpy != NULL;
}

static void write_mode_prop(host_state_t *st, int mode) {
    if (!st->dpy || !st->mode_atom) return;
    unsigned long val = mode ? 1UL : 0UL;
    XChangeProperty(st->dpy, st->root, st->mode_atom, XA_CARDINAL, 32, PropModeReplace,
                    (const unsigned char *)&val, 1);
    XFlush(st->dpy);
    st->last_mode_prop = mode ? 1 : 0;
}

static int read_state_prop(host_state_t *st, int *w_out, int *h_out, int *mode_out) {
    if (!st->dpy || !st->state_atom) return 0;
    Atom type = None;
    int fmt = 0;
    unsigned long n = 0, rem = 0;
    unsigned char *data = NULL;
    int ok = 0;
    if (XGetWindowProperty(st->dpy, st->root, st->state_atom, 0, 3, False, XA_CARDINAL,
                           &type, &fmt, &n, &rem, &data) == Success &&
        data && type == XA_CARDINAL && fmt == 32 && n >= 3) {
        unsigned long *vals = (unsigned long *)data;
        if (vals[0] >= 600 && vals[0] <= 3840 && vals[1] >= 400 && vals[1] <= 2160) {
            *w_out = (int)vals[0];
            *h_out = (int)vals[1];
            *mode_out = vals[2] ? 1 : 0;
            ok = 1;
        }
    }
    if (data) XFree(data);
    return ok;
}

static int read_mode_prop(host_state_t *st, int *ok_out) {
    if (ok_out) *ok_out = 0;
    if (!st->dpy || !st->mode_atom) return 0;
    Atom type = None;
    int fmt = 0;
    unsigned long n = 0, rem = 0;
    unsigned char *data = NULL;
    int val = 0;
    if (XGetWindowProperty(st->dpy, st->root, st->mode_atom, 0, 1, False, XA_CARDINAL,
                           &type, &fmt, &n, &rem, &data) == Success &&
        data && type == XA_CARDINAL && fmt == 32 && n >= 1) {
        unsigned long raw = *(unsigned long *)data;
        val = raw ? 1 : 0;
        if (ok_out) *ok_out = 1;
    }
    if (data) XFree(data);
    return val;
}

static void get_utf8_name(Display *d, Window w, char *buf, size_t sz) {
    buf[0] = '\0';
    Atom prop = XInternAtom(d, "_NET_WM_NAME", False);
    Atom utf8 = XInternAtom(d, "UTF8_STRING", False);
    Atom type = None;
    int fmt = 0;
    unsigned long n = 0, rem = 0;
    unsigned char *data = NULL;
    if (XGetWindowProperty(d, w, prop, 0, 256, False, utf8, &type, &fmt, &n, &rem, &data) == Success && data) {
        snprintf(buf, sz, "%.*s", (int)n, (char *)data);
        XFree(data);
        return;
    }
    char *nm = NULL;
    if (XFetchName(d, w, &nm) && nm) {
        snprintf(buf, sz, "%s", nm);
        XFree(nm);
    }
}

static int is_steam_or_helper_class(Display *d, Window w, int *is_cef_out, int *is_crash_dbg_out) {
    if (is_cef_out) *is_cef_out = 0;
    if (is_crash_dbg_out) *is_crash_dbg_out = 0;
    XClassHint ch;
    memset(&ch, 0, sizeof(ch));
    if (!XGetClassHint(d, w, &ch)) return 0;
    const char *rc = ch.res_class ? ch.res_class : "";
    const char *rn = ch.res_name ? ch.res_name : "";
    int cef = (strcasestr(rc, "steamwebhelper") != NULL) || (strcasestr(rn, "steamwebhelper") != NULL);
    int dbg = (strcasestr(rc, "winedbg") != NULL) || (strcasestr(rn, "winedbg") != NULL) ||
              (strcasestr(rc, "conhost") != NULL) || (strcasestr(rn, "conhost") != NULL) ||
              (strcasestr(rc, "steamerrorreporter") != NULL) || (strcasestr(rn, "steamerrorreporter") != NULL);
    int helper = cef || dbg ||
                 strcasecmp(rc, "steam.exe") == 0 || strcasecmp(rn, "steam.exe") == 0 ||
                 strcasecmp(rc, "explorer.exe") == 0 || strcasecmp(rn, "explorer.exe") == 0 ||
                 strcasecmp(rc, "regedit.exe") == 0 || strcasecmp(rn, "regedit.exe") == 0 ||
                 strcasecmp(rc, "cmd.exe") == 0 || strcasecmp(rn, "cmd.exe") == 0 ||
                 strcasecmp(rc, "gameoverlayui64.exe") == 0 || strcasecmp(rn, "gameoverlayui64.exe") == 0 ||
                 strcasecmp(rc, "steamservice.exe") == 0 || strcasecmp(rn, "steamservice.exe") == 0;
    if (ch.res_name) XFree(ch.res_name);
    if (ch.res_class) XFree(ch.res_class);
    if (is_cef_out) *is_cef_out = cef;
    if (is_crash_dbg_out) *is_crash_dbg_out = dbg;
    return helper;
}

static int64_t monotonic_ms(void) {
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    return (int64_t)t.tv_sec * 1000 + t.tv_nsec / 1000000;
}

static void request_gs_mode(host_state_t *st, int wide, int wait_ms) {
    Display *d = st->gs_dpy;
    if (!d) return;
    Window root = DefaultRootWindow(d);
    st->wide_game = wide;
    st->quality_dirty = 0;
    int rw = GPT_SIDE_WIDTH, rh = GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT;
    if (wide) gpt_render_mode(st->quality, st->width, st->height, &rw, &rh);
    // Filter 3 = FSR 1.0. Keep side-panel text at native size and preserve
    // the fullscreen viewport aspect across both QtCar plugin versions.
    unsigned long filter = wide && st->quality != GPT_QUALITY_NATIVE ? 3 : 0, sharpness = 8;
    Atom sharp = XInternAtom(d, "GAMESCOPE_FSR_SHARPNESS", False);
    Atom scaling = XInternAtom(d, "GAMESCOPE_SCALING_FILTER", False);
    XChangeProperty(d, root, scaling, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&filter, 1);
    XChangeProperty(d, root, sharp, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)&sharpness, 1);
    // The last field disables clamping against the temporary 1px-smaller
    // output during rebind. The fixed presets themselves bound resolution.
    unsigned long mode[] = {0, (unsigned long)rw, (unsigned long)rh, 1};
    Atom ctl = XInternAtom(d, "GAMESCOPE_XWAYLAND_MODE_CONTROL", False);
    XChangeProperty(d, root, ctl, XA_CARDINAL, 32, PropModeReplace, (unsigned char *)mode, 4);
    XFlush(d);
    st->mode_sent_ms = monotonic_ms();
    st->verify_after = wide && st->game_window ? st->mode_sent_ms + 4000 : 0;
    st->perf_next_ms = 0;
    fprintf(stderr, "gameplay-host: requested gamescope %dx%d wide=%d fsr=%d\n", rw, rh, wide, filter == 3);
    fflush(stderr);
    if (wait_ms > 0 && XInternAtom(d, "GAMESCOPE_FSR_FEEDBACK", True) != None) {
        int64_t deadline = monotonic_ms() + wait_ms;
        for (;;) {
            XWindowAttributes screen;
            if (XGetWindowAttributes(d, root, &screen) &&
                screen.width == rw && screen.height == rh) {
                st->nested_w = rw;
                st->nested_h = rh;
                break;
            }
            if (monotonic_ms() >= deadline) break;
            usleep(10000);
        }
    }
}

static int is_steam_dialog_popup(Display *d, Window w, int *x_out, int *y_out,
                                 int *w_out, int *h_out, int gs_rw, int gs_rh) {
    if (!d || w == None || w == PointerRoot) return 0;
    XWindowAttributes a;
    if (!XGetWindowAttributes(d, w, &a) || a.map_state != IsViewable ||
        a.override_redirect || a.width < 120 || a.height < 60) return 0;
    if (gs_rw > 0 && gs_rh > 0 && a.width >= gs_rw && a.height >= gs_rh) return 0;
    int cef = 0, dbg = 0;
    if (!is_steam_or_helper_class(d, w, &cef, &dbg) || dbg) return 0;
    char nm[256];
    get_utf8_name(d, w, nm, sizeof(nm));
    if (nm[0] == '\0' || strcmp(nm, "Steam") == 0 ||
        strcmp(nm, "Default IME") == 0 || strcmp(nm, "steamcompmgr") == 0 ||
        strcmp(nm, "Program Error") == 0 || strcmp(nm, "Wine Debugger") == 0) return 0;
    if (x_out) *x_out = a.x;
    if (y_out) *y_out = a.y;
    if (w_out) *w_out = a.width;
    if (h_out) *h_out = a.height;
    return 1;
}

static Window find_top_steam_popup(host_state_t *st, int *x_out, int *y_out,
                                   int *w_out, int *h_out) {
    if (!st->gs_dpy || st->game_window) return None;
    Display *d = st->gs_dpy;
    int gs_rw = st->nested_w, gs_rh = st->nested_h;
    Window focus = None;
    int revert = 0;
    XGetInputFocus(d, &focus, &revert);
    if (is_steam_dialog_popup(d, focus, x_out, y_out, w_out, h_out, gs_rw, gs_rh))
        return focus;
    Window root = DefaultRootWindow(d), rr = None, pr = None, *kids = NULL;
    unsigned int nk = 0;
    if (!XQueryTree(d, root, &rr, &pr, &kids, &nk)) return None;
    Window found = None;
    for (unsigned int i = nk; i > 0; --i) {
        Window w = kids[i - 1];
        if (w == st->focused_steam_win) break;
        if (is_steam_dialog_popup(d, w, x_out, y_out, w_out, h_out, gs_rw, gs_rh)) {
            found = w;
            break;
        }
    }
    if (kids) XFree(kids);
    return found;
}

static void maybe_focus_steam_main(host_state_t *st) {
    if (!st->gs_win || st->tab_library || st->session_closed) return;
    if (!ensure_gs_xtest(st)) return;
    Display *d = st->gs_dpy;
    Window root = DefaultRootWindow(d), rr = None, pr = None, *kids = NULL;
    // DisplayWidth caches the connection's original size across RandR changes.
    XWindowAttributes screen;
    if (!XGetWindowAttributes(d, root, &screen)) return;
    // The first wide swapchain can retain the loading frame in its bottom
    // strip. Reconfigure once AFTER RandR and DXVK have settled.
    if (!st->wide_game || !st->fullscreen || !st->side_canvas) {
        st->refresh_canvas_ms = 0;
        st->restore_canvas = 0;
    } else if (screen.width != st->nested_w || screen.height != st->nested_h) {
        st->refresh_canvas_ms = monotonic_ms() + 1500;
    } else if (st->refresh_canvas_ms && monotonic_ms() >= st->refresh_canvas_ms) {
        st->refresh_canvas_ms = 0;
        XWindowAttributes canvas;
        if (st->restore_canvas) {
            st->restore_canvas = 0;
            sync_gamescope_visibility(st);
        } else if (XGetWindowAttributes(st->dpy, st->gs_win, &canvas) &&
                   canvas.height > st->height + 2) {
            XMoveResizeWindow(st->dpy, st->gs_win, 0, canvas.y + 1,
                              (unsigned)canvas.width, (unsigned)canvas.height - 2);
            XFlush(st->dpy);
            st->restore_canvas = 1;
            st->refresh_canvas_ms = monotonic_ms() + 200;
        }
    }
    int gs_rw = st->nested_w = screen.width;
    int gs_rh = st->nested_h = screen.height;
    unsigned int nk = 0;
    if (!XQueryTree(d, root, &rr, &pr, &kids, &nk)) return;
    Window game_win = None;
    int game_w = 0, game_h = 0;
    Window steam_win = None;
    int steam_is_cef = 0;
    int steam_w = 0, steam_h = 0;
    for (unsigned int i = 0; i < nk; ++i) {
        XWindowAttributes a;
        if (!XGetWindowAttributes(d, kids[i], &a) || a.map_state != IsViewable || a.override_redirect) continue;
        char nm[256];
        get_utf8_name(d, kids[i], nm, sizeof(nm));
        if (strcmp(nm, "steamcompmgr") == 0 || strcmp(nm, "Default IME") == 0) continue;
        int cef = 0, dbg = 0;
        int is_helper = is_steam_or_helper_class(d, kids[i], &cef, &dbg);
        if (dbg || strcmp(nm, "Program Error") == 0 || strcmp(nm, "Wine Debugger") == 0 ||
            strstr(nm, "\xe5\xa5\xbd\xe5\x8f\x8b") || strstr(nm, "Friends")) {
            XUnmapWindow(d, kids[i]);
        } else if (!is_helper && a.width >= 320 && a.height >= 240) {
            // Active launched game window inside gamescope :1 takes priority over Steam UI!
            if (!game_win || a.width * a.height >= game_w * game_h) {
                game_win = kids[i];
                game_w = a.width;
                game_h = a.height;
            }
        } else if (strcmp(nm, "Steam") == 0 && a.width >= 400) {
            if (!steam_win || (cef && !steam_is_cef) || (cef == steam_is_cef && a.width * a.height > steam_w * steam_h)) {
                steam_win = kids[i];
                steam_is_cef = cef;
                steam_w = a.width;
                steam_h = a.height;
            }
        }
    }
    if (kids) XFree(kids);
    if (game_win != st->game_window) memset(&st->overlay, 0, sizeof(st->overlay));
    st->game_window = game_win;
    // Steam may unmap its window while starting the game. Keep the negotiated
    // size during that gap instead of reverting to the side-panel resolution.
    if (game_win || !st->fullscreen) st->launch_hold_until = 0;
    int wide = st->fullscreen && (game_win || steam_win || st->full_play_until ||
                                  st->launch_hold_until > monotonic_ms());
    if (wide != st->wide_game || (wide && st->quality_dirty)) {
        int geometry_changed = wide != st->wide_game;
        request_gs_mode(st, wide, 0);
        if (geometry_changed) sync_gamescope_visibility(st);
        return;
    }
    Window target = game_win ? game_win : steam_win;
    int tw = game_win ? game_w : steam_w;
    int th = game_win ? game_h : steam_h;
    if (target && (target != st->focused_steam_win ||
                   gs_rw != st->focused_steam_w || gs_rh != st->focused_steam_h)) {
        // Apply only on a new target or RandR size. Some games restore their
        // own window size; fighting each ConfigureNotify flickers indefinitely.
        XMoveResizeWindow(d, target, 0, 0, (unsigned int)gs_rw, (unsigned int)gs_rh);
        XMapRaised(d, target);
        XSetInputFocus(d, target, RevertToParent, CurrentTime);
        st->focused_steam_win = target;
        st->focused_steam_w = gs_rw;
        st->focused_steam_h = gs_rh;
        fprintf(stderr, "gameplay-host: focused %s win=0x%lx cef=%d (%dx%d -> %dx%d)\n",
                game_win ? "GAME" : "Steam main",
                (unsigned long)target, game_win ? 0 : steam_is_cef, tw, th, gs_rw, gs_rh);
        fflush(stderr);
    }
    XFlush(d);
}

// Map host window coords (below 48px toolbar) onto gamescope Xwayland :1 coords
// using aspect-preserving fit matching gamescope's default scaling.
static void map_to_gs(host_state_t *st, int x, int y, int *gx_out, int *gy_out,
                      Window *target_out) {
    int win_w = st->width;
    int win_h = st->height - content_top(st);
    int lx = x;
    int ly = y - content_top(st);
    if (lx < 0) lx = 0;
    if (ly < 0) ly = 0;
    if (win_w <= 0) win_w = 1;
    if (win_h <= 0) win_h = 1;

    int gs_rw = win_w, gs_rh = win_h;
    if (st->nested_w > 0 && st->nested_h > 0) {
        gs_rw = st->nested_w;
        gs_rh = st->nested_h;
    }

    double sx = (double)win_w / (double)gs_rw;
    double sy = (double)win_h / (double)gs_rh;
    double scale = sx < sy ? sx : sy;
    if (scale <= 0.0) scale = 1.0;
    double draw_w = (double)gs_rw * scale;
    double draw_h = (double)gs_rh * scale;
    double off_x = ((double)win_w - draw_w) * 0.5;
    double off_y = ((double)win_h - draw_h) * 0.5;

    int gx = (int)(((double)lx - off_x) / scale + 0.5);
    int gy = (int)(((double)ly - off_y) / scale + 0.5);
    if (gx < 0) gx = 0;
    if (gy < 0) gy = 0;
    if (gx >= gs_rw) gx = gs_rw - 1;
    if (gy >= gs_rh) gy = gs_rh - 1;

    // Gamescope scales focused Steam dialogs (e.g. ShowLaunchOption) to fill
    // the nested output without resizing their X11 window. Map taps into the
    // popup's native geometry so buttons match what is shown on screen.
    Window target = st->focused_steam_win;
    int px = 0, py = 0, pw = 0, ph = 0;
    Window popup = find_top_steam_popup(st, &px, &py, &pw, &ph);
    if (popup && pw > 0 && ph > 0) {
        double psx = (double)gs_rw / (double)pw;
        double psy = (double)gs_rh / (double)ph;
        double pscale = psx < psy ? psx : psy;
        if (pscale > 0.0) {
            double pdraw_w = (double)pw * pscale;
            double pdraw_h = (double)ph * pscale;
            double poff_x = ((double)gs_rw - pdraw_w) * 0.5;
            double poff_y = ((double)gs_rh - pdraw_h) * 0.5;
            int local_x = (int)(((double)gx - poff_x) / pscale + 0.5);
            int local_y = (int)(((double)gy - poff_y) / pscale + 0.5);
            if (local_x < 0) local_x = 0;
            if (local_y < 0) local_y = 0;
            if (local_x >= pw) local_x = pw - 1;
            if (local_y >= ph) local_y = ph - 1;
            gx = px + local_x;
            gy = py + local_y;
            target = popup;
        }
    }
    if (target_out) *target_out = target;
    *gx_out = gx;
    *gy_out = gy;
}

static void emit_gs_wheel(host_state_t *st, unsigned int btn, int gx, int gy) {
    if (!st->gs_dpy || !st->fn_xtst_motion || !st->fn_xtst_button) return;
    st->fn_xtst_motion(st->gs_dpy, -1, gx, gy, CurrentTime);
    st->fn_xtst_button(st->gs_dpy, btn, True, CurrentTime);
    st->fn_xtst_button(st->gs_dpy, btn, False, CurrentTime);
    XFlush(st->gs_dpy);
}

static int is_itt_window(Display *d, Window win) {
    XClassHint hint = {0};
    if (!d || !win || !XGetClassHint(d, win, &hint)) return 0;
    int match = hint.res_class && !strcasecmp(hint.res_class, "ItTakesTwo.exe");
    if (hint.res_name) XFree(hint.res_name);
    if (hint.res_class) XFree(hint.res_class);
    return match;
}

static int it_takes_two_focused(host_state_t *st) {
    if (!st->game_window || !st->fn_xtst_key) return 0;
    // Pass overlay taps to the existing mouse path, never synthesize Enter
    // on an invitation dialog or on a gesture that straddled its opening.
    const char *base = getenv("GPT_RUNTIME_BASE");
    if (!base || !*base) base = "/mnt/steam/steam_verify";
    char logpath[512];
    int n = snprintf(logpath, sizeof(logpath), "%s/steam/logs/gameoverlay_renderer.txt", base);
    if (n > 0 && (size_t)n < sizeof(logpath) && gpt_overlay_visible(&st->overlay, logpath)) return 0;
    Window focus = None;
    int revert;
    XGetInputFocus(st->gs_dpy, &focus, &revert);
    return focus == st->game_window && is_itt_window(st->gs_dpy, focus);
}

// Only the focused It Takes Two window uses keyboard gestures. Commit on
// release so a swipe or a cancelled two-finger pinch cannot also press Enter.
static int game_gesture(host_state_t *st, long phase, int gx, int gy) {
    if (phase == GPT_TOUCH_DOWN) {
        st->gesture_game = None;
        if (!it_takes_two_focused(st)) return 0;
        st->gesture_game = st->game_window;
        st->gesture_moved = 0;
        st->touch_down = 1;
        st->touch_down_gx = gx;
        st->touch_down_gy = gy;
        return 1;
    }
    if (!st->gesture_game) return 0;
    int dx = gx - st->touch_down_gx, dy = gy - st->touch_down_gy;
    if (abs(dx) > 18 || abs(dy) > 18) st->gesture_moved = 1;
    if (phase == GPT_TOUCH_MOVE) return 1;
    Window game = st->gesture_game;
    st->gesture_game = None;
    int valid = st->touch_down && phase == GPT_TOUCH_UP && game == st->game_window;
    st->touch_down = 0;
    if (!valid || !it_takes_two_focused(st)) return 1;
    KeySym key = NoSymbol;
    if (!st->gesture_moved) key = XK_Return;
    else if (abs(dx) >= 48 && abs(dx) > abs(dy)) key = dx < 0 ? XK_Left : XK_Right;
    else if (abs(dy) >= 48 && abs(dy) > abs(dx)) key = dy < 0 ? XK_Up : XK_Down;
    if (key != NoSymbol) {
        KeyCode code = XKeysymToKeycode(st->gs_dpy, key);
        if (code) {
            st->fn_xtst_key(st->gs_dpy, code, True, CurrentTime);
            st->fn_xtst_key(st->gs_dpy, code, False, 100);
            XFlush(st->gs_dpy);
        }
    }
    return 1;
}

static void forward_mouse_to_gs(host_state_t *st, long phase, int x, int y) {
    if (!st->gs_win || st->tab_library || st->session_closed) return;
    if (phase == GPT_TOUCH_DOWN && y < content_top(st)) return;

    int gx = 0, gy = 0;
    Window target_win = None;
    map_to_gs(st, x, y, &gx, &gy, &target_win);

    // Prefer XTest directly on gamescope's isolated Xwayland (:1):
    // bypasses SDL2 XSendEvent filtering and never moves QtCar's :0.0 cursor.
    if (ensure_gs_xtest(st)) {
        if (game_gesture(st, phase, gx, gy)) return;
        if (phase == GPT_TOUCH_DOWN) {
            st->touch_down = 1;
            st->touch_scrolling = 0;
            st->touch_btn_pressed = 0;
            st->touch_target_win = target_win;
            st->touch_down_gx = gx;
            st->touch_down_gy = gy;
            st->touch_last_gx = gx;
            st->touch_last_gy = gy;
            st->touch_scroll_accum = 0;
            st->fn_xtst_motion(st->gs_dpy, -1, gx, gy, CurrentTime);
            XFlush(st->gs_dpy);
        } else if (phase == GPT_TOUCH_MOVE && st->touch_down) {
            int dx = gx - st->touch_down_gx;
            int dy = gy - st->touch_down_gy;
            int step_y = gy - st->touch_last_gy;
            st->touch_last_gx = gx;
            st->touch_last_gy = gy;
            if (!st->touch_scrolling && !st->touch_btn_pressed &&
                (abs(dx) >= 18 || abs(dy) >= 18)) {
                if (abs(dy) >= abs(dx)) {
                    // Vertical swipe in Steam desktop UI -> mouse wheel scroll.
                    st->touch_scrolling = 1;
                    st->touch_scroll_accum = dy;
                    if (st->gs_input_log_count < 16) {
                        ++st->gs_input_log_count;
                        fprintf(stderr, "gameplay-host: gs scroll start (%d,%d) dy=%d\n", gx, gy, dy);
                        fflush(stderr);
                    }
                } else {
                    // Horizontal drag (sliders/carousels) -> left button drag.
                    st->touch_btn_pressed = 1;
                    st->fn_xtst_motion(st->gs_dpy, -1, st->touch_down_gx, st->touch_down_gy, CurrentTime);
                    st->fn_xtst_button(st->gs_dpy, Button1, True, CurrentTime);
                }
            }
            if (st->touch_scrolling) {
                st->touch_scroll_accum += step_y;
                while (st->touch_scroll_accum >= 28) {
                    emit_gs_wheel(st, Button4, st->touch_down_gx, st->touch_down_gy);
                    st->touch_scroll_accum -= 28;
                }
                while (st->touch_scroll_accum <= -28) {
                    emit_gs_wheel(st, Button5, st->touch_down_gx, st->touch_down_gy);
                    st->touch_scroll_accum += 28;
                }
            } else {
                st->fn_xtst_motion(st->gs_dpy, -1, gx, gy, CurrentTime);
                XFlush(st->gs_dpy);
            }
        } else if (phase == GPT_TOUCH_UP && st->touch_down) {
            if (st->touch_btn_pressed) {
                st->fn_xtst_motion(st->gs_dpy, -1, gx, gy, CurrentTime);
                st->fn_xtst_button(st->gs_dpy, Button1, False, CurrentTime);
                XFlush(st->gs_dpy);
            } else if (!st->touch_scrolling) {
                // Clean tap: hold Button1 briefly so Wine/CEF reliably registers the click.
                Window raise_win = st->touch_target_win ? st->touch_target_win : st->focused_steam_win;
                if (raise_win) {
                    XRaiseWindow(st->gs_dpy, raise_win);
                }
                st->fn_xtst_motion(st->gs_dpy, -1, st->touch_down_gx, st->touch_down_gy, CurrentTime);
                st->fn_xtst_button(st->gs_dpy, Button1, True, CurrentTime);
                XFlush(st->gs_dpy);
                usleep(35000);
                st->fn_xtst_button(st->gs_dpy, Button1, False, CurrentTime);
                XFlush(st->gs_dpy);
                if (st->gs_input_log_count < 16) {
                    ++st->gs_input_log_count;
                    fprintf(stderr, "gameplay-host: gs click (%d,%d) win=0x%lx mode=%s\n",
                            st->touch_down_gx, st->touch_down_gy,
                            (unsigned long)raise_win,
                            st->fullscreen ? "full" : "side");
                    fflush(stderr);
                }
            }
            st->touch_down = 0;
            st->touch_scrolling = 0;
            st->touch_btn_pressed = 0;
            st->touch_target_win = None;
        } else if (phase == GPT_TOUCH_CANCEL) {
            if (st->touch_btn_pressed) {
                st->fn_xtst_button(st->gs_dpy, Button1, False, CurrentTime);
                XFlush(st->gs_dpy);
            }
            st->touch_down = 0;
            st->touch_scrolling = 0;
            st->touch_btn_pressed = 0;
            st->touch_target_win = None;
        }
        return;
    }

    int local_y = y - content_top(st);
    if (local_y < 0) local_y = 0;
    XEvent mev;
    memset(&mev, 0, sizeof(mev));
    mev.type = MotionNotify;
    mev.xmotion.display = st->dpy;
    mev.xmotion.window = st->gs_win;
    mev.xmotion.root = st->root;
    mev.xmotion.x = x;
    mev.xmotion.y = local_y;
    mev.xmotion.x_root = x;
    mev.xmotion.y_root = y;
    mev.xmotion.same_screen = True;
    mev.xmotion.time = CurrentTime;
    mev.xmotion.state = (phase == GPT_TOUCH_MOVE || phase == GPT_TOUCH_UP) ? Button1Mask : 0;
    XSendEvent(st->dpy, st->gs_win, False, PointerMotionMask | Button1MotionMask, &mev);

    if (phase == GPT_TOUCH_DOWN || phase == GPT_TOUCH_UP) {
        XEvent bev;
        memset(&bev, 0, sizeof(bev));
        bev.type = (phase == GPT_TOUCH_DOWN) ? ButtonPress : ButtonRelease;
        bev.xbutton.display = st->dpy;
        bev.xbutton.window = st->gs_win;
        bev.xbutton.root = st->root;
        bev.xbutton.x = x;
        bev.xbutton.y = local_y;
        bev.xbutton.x_root = x;
        bev.xbutton.y_root = y;
        bev.xbutton.same_screen = True;
        bev.xbutton.time = CurrentTime;
        bev.xbutton.button = Button1;
        bev.xbutton.state = (phase == GPT_TOUCH_UP) ? Button1Mask : 0;
        XSendEvent(st->dpy, st->gs_win, False,
                   (phase == GPT_TOUCH_DOWN) ? ButtonPressMask : ButtonReleaseMask, &bev);
    }
    XFlush(st->dpy);
}

static void start_session(host_state_t *st) {
    if (!st->session_script[0]) return;
    stop_session(st);
    st->session_closed = 0;
    st->side_canvas = !st->fullscreen;
    pid_t owner = getpid();
    pid_t pid = fork();
    if (pid == 0) {
        signal(SIGTERM, SIG_DFL);
        signal(SIGINT, SIG_DFL);
        if (prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || getppid() != owner || setsid() < 0) _exit(1);
        char mode_arg[16];
        snprintf(mode_arg, sizeof(mode_arg), "%s", st->fullscreen ? "full" : "side");
        char *args[8];
        int n = 0;
        args[n++] = st->session_script;
        args[n++] = "--mode";
        args[n++] = mode_arg;
        if (st->fullscreen && st->park_confirmed) args[n++] = "--park-confirmed";
        args[n] = NULL;
        execv(st->session_script, args);
        _exit(127);
    }
    if (pid > 0) {
        st->session_pid = pid;
        g_session_pid = pid;
        st->display_ready_deadline = monotonic_ms() + 30000;
        snprintf(st->status_msg, sizeof(st->status_msg),
                 st->fullscreen ? "Starting Fullscreen Steam (FSR 1.0)..." : "Starting Steam login UI (gamescope :1)...");
    }
}

static void derive_library_root(const char *steamapps_dir, char *out, size_t sz) {
    snprintf(out, sz, "%s", steamapps_dir);
    size_t len = strlen(out);
    while (len > 1 && out[len - 1] == '/') out[--len] = '\0';
    const char *suffix = "/steamapps";
    size_t slen = strlen(suffix);
    if (len > slen && strcmp(out + len - slen, suffix) == 0) {
        out[len - slen] = '\0';
    }
}

static int run_storage_cmd(host_state_t *st, const char *action, uint64_t appid) {
    if (!st->storage_script[0]) return -1;
    const char *steam_display = NULL;
    if (strcmp(action, "launch") == 0) {
        if (!ensure_gs_xtest(st)) {
            snprintf(st->status_msg, sizeof(st->status_msg), "Steam display not ready; try again shortly");
            return -1;
        }
        steam_display = DisplayString(st->gs_dpy);
    }
    const char *src_steamapps = st->steamapps_dir;
    for (int i = 0; i < st->game_count; ++i) {
        if (st->games[i].appid == appid && st->games[i].steamapps_path[0]) {
            src_steamapps = st->games[i].steamapps_path;
            break;
        }
    }
    char idbuf[32], lib_root[256];
    snprintf(idbuf, sizeof(idbuf), "%llu", (unsigned long long)appid);
    derive_library_root(src_steamapps, lib_root, sizeof(lib_root));
    pid_t pid = fork();
    if (pid == 0) {
        setenv("GPT_STEAM_LIBRARY", lib_root, 1);
        if (steam_display) {
            setenv("GPT_STEAM_DISPLAY", steam_display, 1);
            if (appid == 1426210 && st->fullscreen) {
                int w, h;
                char resolution[32];
                gpt_render_mode(st->quality, st->width, st->height, &w, &h);
                snprintf(resolution, sizeof(resolution), "%dx%d", w, h);
                setenv("GPT_ITT_RENDER_SIZE", resolution, 1);
            } else unsetenv("GPT_ITT_RENDER_SIZE");
        }
        if (strcmp(action, "delete") == 0) {
            execl(st->storage_script, st->storage_script, "delete", idbuf, "--yes", (char *)NULL);
        } else {
            execl(st->storage_script, st->storage_script, action, idbuf, (char *)NULL);
        }
        _exit(127);
    }
    if (pid < 0) return -1;
    if (strcmp(action, "delete") == 0) {
        int status = 0;
        pid_t r = -1;
        do { r = waitpid(pid, &status, 0); } while (r < 0 && errno == EINTR);
        int ok = (r == pid && WIFEXITED(status) && WEXITSTATUS(status) == 0);
        if (ok) {
            snprintf(st->status_msg, sizeof(st->status_msg), "Deleted AppID %s", idbuf);
        } else {
            snprintf(st->status_msg, sizeof(st->status_msg), "Delete failed for AppID %s", idbuf);
        }
        refresh_library(st);
        return ok ? 0 : -1;
    }
    snprintf(st->status_msg, sizeof(st->status_msg), "Requested Steam launch for AppID %s", idbuf);
    return 0;
}

static void draw_rect(host_state_t *st, int x, int y, int w, int h, unsigned long fill, unsigned long border) {
    XSetForeground(st->dpy, st->gc, get_color(st->dpy, fill));
    XFillRectangle(st->dpy, st->win, st->gc, x, y, (unsigned int)w, (unsigned int)h);
    if (border) {
        XSetForeground(st->dpy, st->gc, get_color(st->dpy, border));
        XDrawRectangle(st->dpy, st->win, st->gc, x, y, (unsigned int)(w - 1), (unsigned int)(h - 1));
    }
}

static void draw_text(host_state_t *st, int x, int y, const char *s, unsigned long color) {
    XSetForeground(st->dpy, st->gc, get_color(st->dpy, color));
    XDrawString(st->dpy, st->win, st->gc, x, y, s, (int)strlen(s));
}

static const char *quality_name(gpt_quality_t level) {
    static const char *names[] = {"smooth", "balanced", "sharp", "native"};
    return names[level];
}

static void perf_text(Display *dpy, Drawable dest, GC gc, int y, unsigned long color, const char *s) {
    XSetForeground(dpy, gc, color);
    XDrawString(dpy, dest, gc, 11, y, s, (int)strlen(s));
}

static void metric(char *out, size_t len, int n, const char *unit) {
    if (n < 0) snprintf(out, len, "--");
    else snprintf(out, len, "%d%s", n, unit);
}

static int fsr_active(host_state_t *st) {
    if (!st->wide_game || !st->gs_dpy) return 0;
    Display *d = st->gs_dpy;
    Atom prop = XInternAtom(d, "GAMESCOPE_FSR_FEEDBACK", True), type = None;
    int format = 0, active = -1;
    unsigned long n = 0, rem = 0;
    unsigned char *data = NULL;
    if (prop && XGetWindowProperty(d, DefaultRootWindow(d), prop, 0, 1, False, XA_CARDINAL,
                                    &type, &format, &n, &rem, &data) == Success &&
        data && type == XA_CARDINAL && format == 32 && n == 1)
        active = *(const unsigned long *)data != 0;
    if (data) XFree(data);
    return active;
}

static void refresh_buffer(host_state_t *st) {
    st->buffer_w = st->buffer_h = 0;
    if (!is_itt_window(st->gs_dpy, st->game_window)) return;
    const char *base = getenv("GPT_RUNTIME_BASE");
    if (!base || !*base) base = "/mnt/steam/steam_verify";
    char path[512], tail[16385];
    int n = snprintf(path, sizeof(path), "%s/logs/dxvk_session/ItTakesTwo_d3d11.log", base);
    if (n < 0 || (size_t)n >= sizeof(path)) return;
    FILE *f = fopen(path, "r");
    if (!f) return;
    struct stat sb;
    if (!fstat(fileno(f), &sb) && S_ISREG(sb.st_mode) && sb.st_mtime >= st->dxvk_since &&
        (sb.st_size <= 16384 || !fseeko(f, -16384, SEEK_END))) {
        size_t len = fread(tail, 1, sizeof(tail) - 1, f);
        tail[len] = 0;
        gpt_dxvk_buffer(tail, &st->buffer_w, &st->buffer_h);
    }
    fclose(f);
}

static const char *quality_report(host_state_t *st, int *w, int *h) {
    *w = GPT_SIDE_WIDTH; *h = GPT_SIDE_HEIGHT - GPT_TOOLBAR_HEIGHT;
    if (st->fullscreen) gpt_render_mode(st->quality, st->width, st->height, w, h);
    if (!st->game_window) return "no-game";
    if (st->quality_dirty && st->fullscreen) return "pending";
    if (st->nested_w != *w || st->nested_h != *h ||
        (st->buffer_w && (st->buffer_w != *w || st->buffer_h != *h)))
        return monotonic_ms() - st->mode_sent_ms < 4000 ? "pending" : "mismatch";
    return st->buffer_w ? "matched" : "unverified";
}

static const char *fsr_report(host_state_t *st) {
    int state = fsr_active(st);
    return state < 0 ? "--" : state ? "on" : "off";
}

static void update_perf_hud(host_state_t *st) {
    int64_t now = monotonic_ms();
    int notice = !st->debug && st->fullscreen && st->verify_after && now >= st->verify_after &&
                 now < st->verify_after + 5000;
    if (notice && now >= st->perf_next_ms) {
        int rw, rh;
        refresh_buffer(st);
        if (strcmp(quality_report(st, &rw, &rh), "mismatch")) {
            notice = 0;
            st->perf_next_ms = now + 1000;
        }
    } else if (notice && !st->perf_mapped) return;
    const int w = 382, h = notice ? 55 : 176;
    if ((!st->debug && !notice) || !st->debug_supported || !st->game_window || !st->gs_win || st->tab_library) {
        if (st->perf_mapped) {
            XUnmapWindow(st->dpy, st->perf_window);
            st->perf_mapped = 0;
            st->perf_next_ms = 0;
            st->perf_sources.prev_cpu = (gpt_cpu_sample_t){0};
        }
        return;
    }
    if (now < st->perf_next_ms) return;
    st->perf_next_ms = now + 1000;
    if (!st->perf_window) {
        st->perf_window = XCreateSimpleWindow(st->dpy, st->win, 0, 0, w, h, 1, 0x364C64, 0x0B1522);
        XStoreName(st->dpy, st->perf_window, "GamePlay performance HUD");
        // Empty input shape: allow touch/mouse to go through to the game.
        XShapeCombineRectangles(st->dpy, st->perf_window, ShapeInput, 0, 0, NULL, 0, ShapeSet, Unsorted);
        gpt_perf_probe(&st->perf_sources);
    }
    XMoveResizeWindow(st->dpy, st->perf_window, st->width - w - 14, content_top(st) + 12, w, h);
    if (!st->perf_mapped) {
        XMapRaised(st->dpy, st->perf_window);
        st->perf_mapped = 1;
    }
    XClearWindow(st->dpy, st->perf_window);
    if (notice) {
        perf_text(st->dpy, st->perf_window, st->gc, 20, 0xFBBF24, "Resolution mismatch");
        perf_text(st->dpy, st->perf_window, st->gc, 42, 0xF1F5F9, "Exit, sync, then Library > Full");
        XFlush(st->dpy);
        return;
    }
    const char *base = getenv("GPT_RUNTIME_BASE");
    if (!base || !*base) base = "/mnt/steam/steam_verify";
    char path[512];
    if (snprintf(path, sizeof(path), "%s/logs/session/gamescope.stats", base) >= (int)sizeof(path)) path[0] = '\0';
    gpt_perf_t p;
    gpt_perf_read(&st->perf_sources, path, &p);
    char line[96], other[38], a[16], b[16];
    if (p.fps >= 0) snprintf(a, sizeof(a), "%.1f", p.fps); else snprintf(a, sizeof(a), "--");
    snprintf(line, sizeof(line), "Display FPS %s   FSR %s", a, fsr_report(st));
    perf_text(st->dpy, st->perf_window, st->gc, 22, 0x7DD3FC, line);
    metric(a, sizeof(a), p.cpu_pct, "%"); metric(b, sizeof(b), p.gpu_pct, "%");
    snprintf(line, sizeof(line), "CPU %s   GPU %s", a, b);
    perf_text(st->dpy, st->perf_window, st->gc, 44, 0xF1F5F9, line);
    if (p.ram_total_kib > 0) snprintf(line, sizeof(line), "RAM %.1f / %.1f GiB",
                                     p.ram_used_kib / 1048576.0, p.ram_total_kib / 1048576.0);
    else snprintf(line, sizeof(line), "RAM --");
    perf_text(st->dpy, st->perf_window, st->gc, 66, 0xF1F5F9, line);
    if (p.vram_used >= 0 && p.vram_total > 0) snprintf(line, sizeof(line), "VRAM %.0f/%.0f MiB",
                                                       p.vram_used / 1048576.0, p.vram_total / 1048576.0);
    else snprintf(line, sizeof(line), "VRAM --");
    if (p.gtt_used >= 0) {
        snprintf(other, sizeof(other), "   GTT %.2f GiB", p.gtt_used / 1073741824.0);
        strncat(line, other, sizeof(line) - strlen(line) - 1);
    }
    perf_text(st->dpy, st->perf_window, st->gc, 88, 0xF1F5F9, line);
    metric(a, sizeof(a), p.cpu_temp, "C"); metric(b, sizeof(b), p.gpu_temp, "C");
    snprintf(line, sizeof(line), "Temp CPU %s   GPU %s", a, b);
    perf_text(st->dpy, st->perf_window, st->gc, 110, 0xC8DBEE, line);
    refresh_buffer(st);
    int rw, rh;
    const char *report = quality_report(st, &rw, &rh);
    if (st->buffer_w) snprintf(other, sizeof(other), "%dx%d", st->buffer_w, st->buffer_h);
    else snprintf(other, sizeof(other), "--");
    snprintf(line, sizeof(line), "DXVK %s   View %dx%d", other, st->width, st->height - content_top(st));
    perf_text(st->dpy, st->perf_window, st->gc, 132, 0xC8DBEE, line);
    snprintf(line, sizeof(line), "Target %dx%d   GS %dx%d   %s", rw, rh, st->nested_w, st->nested_h, report);
    perf_text(st->dpy, st->perf_window, st->gc, 154, !strcmp(report, "matched") ? 0x6EE7B7 : 0xFBBF24, line);
    XFlush(st->dpy);
}

static void render(host_state_t *st) {
    // Background
    draw_rect(st, 0, 0, st->width, st->height, 0x0F172A, 0);
    // Top 48px toolbar
    draw_rect(st, 0, 0, st->width, GPT_TOOLBAR_HEIGHT, 0x1E293B, 0x334155);

    const char *mode_lbl = st->fullscreen ? "Side Panel" : st->full_request_deadline ? "Waiting..." :
                           st->park_notice_until ? "P required" : "Fullscreen";
    draw_rect(st, 10, 6, 140, 36, st->fullscreen ? 0x0284C7 :
              st->park_notice_until ? 0x78350F : 0x334155, 0x475569);
    draw_text(st, 34, 29, mode_lbl, 0xF8FAFC);

    draw_rect(st, 160, 6, 100, 36, !st->tab_library ? 0x0284C7 : 0x334155, 0x475569);
    draw_text(st, 187, 29, "Steam", 0xF8FAFC);

    draw_rect(st, 270, 6, 110, 36, st->tab_library ? 0x0284C7 : 0x334155, 0x475569);
    draw_text(st, 294, 29, "Library", 0xF8FAFC);

    // Free space indicator
    struct statvfs vfs;
    char space_lbl[64] = "Disk: --";
    if (statvfs(st->steamapps_dir, &vfs) == 0) {
        char fbuf[24], tbuf[24];
        fmt_bytes((uint64_t)vfs.f_bavail * (uint64_t)vfs.f_frsize, fbuf, sizeof(fbuf));
        fmt_bytes((uint64_t)vfs.f_blocks * (uint64_t)vfs.f_frsize, tbuf, sizeof(tbuf));
        snprintf(space_lbl, sizeof(space_lbl), "Free: %s / %s", fbuf, tbuf);
    }
    draw_text(st, 400, 29, space_lbl, 0x94A3B8);

    if (!st->tab_library && st->width >= 1180) {
        static const char *labels[] = {"Full: Smooth", "Full: Balance", "Full: Sharp", "Full: Native"};
        draw_rect(st, 685, 6, 132, 36, 0x334155, 0x475569);
        draw_text(st, 694, 29, labels[st->quality], 0xF8FAFC);
        draw_rect(st, 827, 6, 98, 36, st->debug ? 0x0284C7 : 0x334155, 0x475569);
        draw_text(st, 855, 29, "HUD", 0xF8FAFC);
    }

    if (st->gs_dpy && !st->tab_library && st->width >= 920) {
        draw_rect(st, st->width - 232, 6, 116, 36, 0x0369A1, 0x38BDF8);
        draw_text(st, st->width - 218, 29, st->game_window ? "Overlay" : "Close Chat", 0xFFFFFF);
    }

    // Right-aligned Close button
    int close_x = st->width - 106;
    draw_rect(st, close_x, 6, 96, 36, 0xB91C1C, 0xEF4444);
    const char *label = st->exit_on_close ? "Close" : st->tab_library ? "Back" :
                        st->game_window ? "Close" : "Hide";
    draw_text(st, close_x + 26, 29, label, 0xFFFFFF);

    if (!st->tab_library) {
        draw_text(st, 24, 90, "GamePlay-Tesla  |  Steam Login & Client Container", 0xE2E8F0);
        draw_text(st, 24, 120, st->status_msg, 0x38BDF8);
        draw_text(st, 24, 150, st->park_confirmed ? "Park Gate: CONFIRMED (Fullscreen Allowed)" : "Park Gate: LOCKED (Side Panel Only)", st->park_confirmed ? 0x34D399 : 0xFBBF24);
        draw_text(st, 24, 185, "Use Steam to sign in and download games to the persistent disk library.", 0x94A3B8);
    } else {
        draw_rect(st, 24, 64, 110, 36, 0x334155, 0x475569);
        draw_text(st, 48, 87, "Refresh", 0xF8FAFC);
        draw_text(st, 150, 87, st->status_msg, 0x38BDF8);

        int y = 120;
        if (st->game_count == 0) {
            draw_text(st, 24, y + 20, "No installed Steam games found in persistent steamapps/.", 0x94A3B8);
        }
        for (int i = 0; i < st->game_count && y + 52 < st->height; ++i) {
            char szbuf[24], line[256];
            fmt_bytes(st->games[i].size_bytes, szbuf, sizeof(szbuf));
            snprintf(line, sizeof(line), "%s  (AppID %llu  |  %s)",
                     st->games[i].name, (unsigned long long)st->games[i].appid, szbuf);
            draw_rect(st, 24, y, st->width - 48, 46, 0x1E293B, 0x334155);
            draw_text(st, 38, y + 28, line, 0xF1F5F9);

            int launch_x = st->width - 250;
            if (st->games[i].appid == 1426210) {
                char preset[32];
                snprintf(preset, sizeof(preset), "Full: %s", quality_name(st->quality));
                draw_rect(st, launch_x - 160, y + 6, 150, 34, 0x0369A1, 0x38BDF8);
                draw_text(st, launch_x - 151, y + 28, preset, 0xFFFFFF);
            }
            draw_rect(st, launch_x, y + 6, 96, 34, 0x059669, 0x34D399);
            draw_text(st, launch_x + 24, y + 28, "Play", 0xFFFFFF);

            int del_x = st->width - 144;
            int confirm = (st->pending_delete_idx == i);
            draw_rect(st, del_x, y + 6, 108, 34, confirm ? 0xDC2626 : 0x7F1D1D, 0xEF4444);
            draw_text(st, del_x + (confirm ? 12 : 28), y + 28, confirm ? "Confirm?" : "Delete", 0xFFFFFF);
            y += 56;
        }
    }
    XFlush(st->dpy);
}

static void commit_window_geometry(host_state_t *st, int w, int h, int is_full, int force_rebind) {
    st->touch_down = 0;
    st->touch_scrolling = 0;
    st->touch_btn_pressed = 0;
    st->touch_target_win = None;
    st->fullscreen = is_full ? 1 : 0;
    if (st->width != w || st->height != h) st->quality_dirty = 1;
    st->perf_next_ms = 0;
    st->width = w;
    st->height = h;
    // Update gamescope's nested Xwayland mode and active client window BEFORE
    // resizing st->gs_win / bouncing st->win so QtCar rebinds XComposite to a
    // matching-aspect framebuffer instead of a stale pre-transition frame.
    int synced_target = 0;
    if (!st->tab_library && !st->session_closed && st->gs_win && st->gs_dpy) {
        int target_wide = st->fullscreen && (st->game_window || st->focused_steam_win ||
                                             st->full_play_until ||
                                             st->launch_hold_until > monotonic_ms());
        if (target_wide != st->wide_game || (target_wide && st->quality_dirty)) {
            request_gs_mode(st, target_wide, force_rebind ? 250 : 0);
        }
        Window target = st->game_window ? st->game_window : st->focused_steam_win;
        if (target && st->nested_w > 0 && st->nested_h > 0) {
            XMoveResizeWindow(st->gs_dpy, target, 0, 0,
                              (unsigned int)st->nested_w, (unsigned int)st->nested_h);
            XSync(st->gs_dpy, False);
            st->focused_steam_win = target;
            st->focused_steam_w = st->nested_w;
            st->focused_steam_h = st->nested_h;
            synced_target = 1;
        }
    }
    int gy = 0, gw = 0, gh = 0;
    calc_gs_geometry(st, &gy, &gw, &gh);
    if (force_rebind) {
        // Resize gamescope child window to its exact aspect-matched target
        // geometry during the 1px bounce before QtCar rebinds XComposite.
        if (st->gs_win && !st->tab_library && !st->session_closed) {
            XMoveResizeWindow(st->dpy, st->gs_win, 0, gy,
                              (unsigned int)gw, (unsigned int)(gh - 1));
            notify_gs_configure(st, gy, gw, gh - 1);
        }
        XResizeWindow(st->dpy, st->win, (unsigned int)st->width, (unsigned int)(st->height - 1));
        XSync(st->dpy, False);
        usleep(50000);
    }
    XResizeWindow(st->dpy, st->win, (unsigned int)st->width, (unsigned int)st->height);
    XClearArea(st->dpy, st->win, 0, 0, (unsigned int)st->width, (unsigned int)st->height, True);
    if (!st->tab_library) {
        sync_gamescope_visibility(st);
        if (!synced_target) st->focused_steam_win = None;
        if (st->session_pid > 0 && !st->session_closed)
            snprintf(st->status_msg, sizeof(st->status_msg),
                     st->fullscreen ? "Fullscreen Steam" : "Side Panel Steam (1180x1020)");
    } else {
        sync_gamescope_visibility(st);
        snprintf(st->status_msg, sizeof(st->status_msg),
                 st->fullscreen ? "Fullscreen Library" : "Side Panel Library (1180x1020)");
    }
    render(st);
    XSync(st->dpy, False);
    fprintf(stderr, "gameplay-host: committed geometry %dx%d full=%d rebind=%d\n",
            st->width, st->height, st->fullscreen, force_rebind);
    fflush(stderr);
}

static void show_park_notice(host_state_t *st) {
    st->park_notice_until = monotonic_ms() + 4000;
    snprintf(st->status_msg, sizeof(st->status_msg), "Fullscreen unavailable: confirm P gear and open GamePlay");
    render(st);
}

static void sync_from_qtcar_state(host_state_t *st) {
    int64_t now = monotonic_ms();
    if (st->park_notice_until && now >= st->park_notice_until) {
        st->park_notice_until = 0;
        render(st);
    }
    if (st->full_request_deadline) {
        int valid = 0;
        int request = read_mode_prop(st, &valid);
        if (!valid || !request || now >= st->full_request_deadline) {
            st->full_request_deadline = 0;
            write_mode_prop(st, 0);
            show_park_notice(st);
        }
    }
    int sw = 0, sh = 0, smode = 0;
    if (!read_state_prop(st, &sw, &sh, &smode)) return;
    st->qtcar_managed = 1;
    // Ignore a fullscreen geometry left by an earlier UI/host until the
    // current view answers a request we sent from an acknowledged side view.
    if (smode && !st->fullscreen && !st->full_request_deadline) return;
    if (smode) st->full_request_deadline = 0;
    if (sw != st->width || sh != st->height || smode != st->fullscreen) {
        st->park_notice_until = 0;
        commit_window_geometry(st, sw, sh, smode, 1);
    }
}

enum { MODE_DENIED, MODE_APPLIED, MODE_PENDING };
static int apply_mode_internal(host_state_t *st, int want_full, int publish_prop) {
    int target_full = want_full ? 1 : 0;
    int sw = 0, sh = 0, smode = 0;
    int have_state = read_state_prop(st, &sw, &sh, &smode);
    if (have_state) st->qtcar_managed = 1;
    if (st->qtcar_managed) {
        if (!publish_prop) return MODE_DENIED;
        if (target_full && !st->fullscreen) {
            if (!have_state || smode) { show_park_notice(st); return MODE_DENIED; }
            // Only QtCar knows the current gear, app and safety overlay state.
            // A request here is not permission to resize the game's X window.
            st->full_request_deadline = monotonic_ms() + 2000;
        } else if (!target_full) {
            st->full_request_deadline = 0;
        }
        st->park_notice_until = 0;
        write_mode_prop(st, target_full);
        snprintf(st->status_msg, sizeof(st->status_msg), "%s",
                 target_full ? "Waiting for QtCar confirmation..." : "Restoring Side Panel...");
        render(st);
        return target_full == st->fullscreen ? MODE_APPLIED : MODE_PENDING;
    }
    // Standalone X11 mode has no live vehicle data: retain its explicit gate.
    if (target_full && !st->park_confirmed) { show_park_notice(st); return MODE_DENIED; }
    if (publish_prop) write_mode_prop(st, target_full);
    else st->last_mode_prop = target_full;
    st->park_notice_until = 0;
    int w = target_full ? GPT_FULL_WIDTH : GPT_SIDE_WIDTH;
    int h = target_full ? GPT_FULL_PANEL_HEIGHT : GPT_SIDE_HEIGHT;
    commit_window_geometry(st, w, h, target_full, 0);
    return MODE_APPLIED;
}

static int apply_mode(host_state_t *st, int want_full) {
    return apply_mode_internal(st, want_full, 1);
}

// Only launch after both the vehicle view and nested X display agree. Never
// restart a running game or launch later after a denied/cancelled request.
static void advance_full_play(host_state_t *st) {
    if (!st->full_play_until) return;
    if (!st->fullscreen && st->full_request_deadline && !st->game_window) return;
    int rw, rh;
    gpt_render_mode(st->quality, st->width, st->height, &rw, &rh);
    if (st->game_window || !st->fullscreen || st->session_closed || st->tab_library ||
        monotonic_ms() >= st->full_play_until) {
        st->full_play_until = 0;
        if (st->game_window) return;
        st->tab_library = 1;
        if (st->fullscreen) apply_mode(st, 0);
        snprintf(st->status_msg, sizeof(st->status_msg), "Full launch cancelled: check Park and display mode");
        sync_gamescope_visibility(st);
        render(st);
        return;
    }
    if (!st->wide_game || st->quality_dirty || st->nested_w != rw || st->nested_h != rh) return;
    if (st->qtcar_managed) {
        int w, h, full;
        if (!read_state_prop(st, &w, &h, &full) || !full || w != st->width || h != st->height) return;
    }
    st->full_play_until = 0;
    if (run_storage_cmd(st, "launch", 1426210) == 0) {
        st->launch_hold_until = monotonic_ms() + 30000;
        st->dxvk_since = time(NULL) - 1;
    } else {
        st->tab_library = 1;
        sync_gamescope_visibility(st);
        render(st);
    }
}

static int request_window_close(Display *d, Window w) {
    if (!d || !w) return 0;
    XWindowAttributes a;
    if (!XGetWindowAttributes(d, w, &a) || a.map_state != IsViewable) return 0;
    XEvent ev = {0};
    ev.xclient.type = ClientMessage;
    ev.xclient.display = d;
    ev.xclient.window = w;
    ev.xclient.message_type = XInternAtom(d, "WM_PROTOCOLS", False);
    ev.xclient.format = 32;
    ev.xclient.data.l[0] = (long)XInternAtom(d, "WM_DELETE_WINDOW", False);
    ev.xclient.data.l[1] = CurrentTime;
    int sent = XSendEvent(d, w, False, NoEventMask, &ev);
    XFlush(d);
    return sent;
}

// Steam stays running so it can observe normal game exit and sync saves.
static int request_game_close(host_state_t *st) {
    if (!st->game_window || st->game_window != st->focused_steam_win ||
        !request_window_close(st->gs_dpy, st->game_window)) return 0;
    fprintf(stderr, "gameplay-host: requested game close win=0x%lx; keeping Steam alive\n", st->game_window);
    return 1;
}

static int is_closable_steam_popup(Display *d, Window w, char *title, size_t cap) {
    if (!d || w == None || w == PointerRoot) return 0;
    XWindowAttributes a;
    if (!XGetWindowAttributes(d, w, &a) || a.map_state != IsViewable ||
        a.override_redirect || a.width < 200 || a.height < 200) return 0;
    int cef = 0, dbg = 0;
    if (!is_steam_or_helper_class(d, w, &cef, &dbg) || !cef || dbg) return 0;
    title[0] = '\0';
    get_utf8_name(d, w, title, cap);
    if (title[0] == '\0' || strcmp(title, "Steam") == 0 ||
        strcmp(title, "Default IME") == 0 || strcmp(title, "steamcompmgr") == 0 ||
        strcmp(title, "Program Error") == 0 || strcmp(title, "Wine Debugger") == 0) {
        return 0;
    }
    return 1;
}

static int request_chat_close(host_state_t *st) {
    if (!st->gs_dpy || st->game_window) return 0;
    Display *d = st->gs_dpy;
    char title[256];
    Window focus = None;
    int revert = 0;
    XGetInputFocus(d, &focus, &revert);
    if (is_closable_steam_popup(d, focus, title, sizeof(title))) {
        if (request_window_close(d, focus)) {
            fprintf(stderr, "gameplay-host: requested chat close (focus) win=0x%lx title=%s\n",
                    focus, title);
            return 1;
        }
        return 0;
    }
    // Steam 1:1 chat windows use the friend's nickname as title, and focus may
    // have moved to the toolbar or main window. Scan topmost-first for any
    // viewable titled steamwebhelper popup that is not the main "Steam" window.
    Window root = DefaultRootWindow(d), rr = None, pr = None, *kids = NULL;
    unsigned int nk = 0;
    if (!XQueryTree(d, root, &rr, &pr, &kids, &nk)) return 0;
    int closed = 0;
    for (unsigned int i = nk; i > 0; --i) {
        Window w = kids[i - 1];
        if (!is_closable_steam_popup(d, w, title, sizeof(title))) continue;
        if (request_window_close(d, w)) {
            fprintf(stderr, "gameplay-host: requested chat close (scan) win=0x%lx title=%s\n",
                    w, title);
            closed = 1;
        }
        break;
    }
    if (kids) XFree(kids);
    return closed;
}

// This shortcut must work even if overlay detection fails, and must never
// reach a different application or the parent car display.
static void toggle_steam_overlay(host_state_t *st) {
    Display *d = st->gs_dpy;
    if (!d || !st->game_window || !st->fn_xtst_key) return;
    Window focus = None;
    int revert;
    XGetInputFocus(d, &focus, &revert);
    if (focus != st->game_window) return;
    KeyCode shift = XKeysymToKeycode(d, XK_Shift_L);
    KeyCode tab = XKeysymToKeycode(d, XK_Tab);
    if (!shift || !tab) return;
    st->fn_xtst_key(d, shift, True, CurrentTime);
    st->fn_xtst_key(d, tab, True, 30);
    st->fn_xtst_key(d, tab, False, 100);
    st->fn_xtst_key(d, shift, False, 30);
    XFlush(d);
}

static void handle_click(host_state_t *st, int x, int y) {
    if (content_top(st) == 0 && y < GPT_TOOLBAR_HEIGHT) {
        if (x < 72) apply_mode(st, 0);
        else {
            forward_mouse_to_gs(st, GPT_TOUCH_DOWN, x, y);
            forward_mouse_to_gs(st, GPT_TOUCH_UP, x, y);
        }
        return;
    }
    if (y >= 6 && y <= 42) {
        if (x >= 10 && x <= 150) {
            apply_mode(st, !st->fullscreen);
            return;
        }
        if (x >= 160 && x <= 260) {
            st->tab_library = 0;
            if (st->session_closed || st->session_pid <= 0) start_session(st);
            st->focused_steam_win = None;
            sync_gamescope_visibility(st);
            render(st);
            return;
        }
        if (x >= 270 && x <= 380) {
            st->tab_library = 1;
            refresh_library(st);
            sync_gamescope_visibility(st);
            render(st);
            return;
        }
        if (!st->tab_library && st->width >= 1180) {
            if (x >= 685 && x < 817) {
                st->quality = (st->quality + 1) % GPT_QUALITY_COUNT;
                st->quality_dirty = 1;
                render(st);
                return;
            }
            if (x >= 827 && x < 925 && st->debug_supported) {
                st->debug = !st->debug;
                st->perf_next_ms = 0;
                render(st);
                return;
            }
        }
        if (st->gs_dpy && !st->tab_library && st->width >= 920 &&
            x >= st->width - 232 && x < st->width - 116) {
            if (st->game_window) toggle_steam_overlay(st);
            else request_chat_close(st);
            return;
        }
        if (x >= st->width - 106 && x <= st->width - 10) {
            if (st->exit_on_close) {
                g_stop = 1;
            } else if (!st->tab_library && st->game_window) {
                request_game_close(st);
            } else {
                st->tab_library = !st->tab_library;
                if (st->tab_library) refresh_library(st);
                sync_gamescope_visibility(st);
                render(st);
            }
            return;
        }
    }
    if (!st->tab_library) {
        forward_mouse_to_gs(st, GPT_TOUCH_DOWN, x, y);
        forward_mouse_to_gs(st, GPT_TOUCH_UP, x, y);
        return;
    }
    if (y >= 64 && y <= 100 && x >= 24 && x <= 134) {
        refresh_library(st);
        snprintf(st->status_msg, sizeof(st->status_msg), "Refreshed (%d games)", st->game_count);
        render(st);
        return;
    }
    int row_y = 120;
    for (int i = 0; i < st->game_count && row_y + 52 < st->height; ++i) {
        if (y >= row_y + 6 && y <= row_y + 40) {
            int launch_x = st->width - 250;
            int del_x = st->width - 144;
            int full_button = st->games[i].appid == 1426210 && x >= launch_x - 160 && x <= launch_x - 10;
            if (full_button || (x >= launch_x && x <= launch_x + 96)) {
                if (st->session_closed || st->session_pid <= 0) {
                    snprintf(st->status_msg, sizeof(st->status_msg), "Open Steam and sign in before launching");
                } else if (st->games[i].appid == 1426210 && (full_button || st->fullscreen)) {
                    if (st->game_window || st->full_play_until) {
                        snprintf(st->status_msg, sizeof(st->status_msg), "Game already active; exit and sync before relaunching");
                    } else if (st->fullscreen || apply_mode(st, 1) != MODE_DENIED) {
                        st->full_play_until = monotonic_ms() + 8000;
                        st->tab_library = 0;
                        st->quality_dirty = 1;
                        sync_gamescope_visibility(st);
                    }
                } else if (run_storage_cmd(st, "launch", st->games[i].appid) == 0) {
                    st->tab_library = 0;
                    st->focused_steam_win = None;
                    sync_gamescope_visibility(st);
                }
                render(st);
                return;
            }
            if (x >= del_x && x <= del_x + 108) {
                if (st->pending_delete_idx == i) {
                    run_storage_cmd(st, "delete", st->games[i].appid);
                } else {
                    st->pending_delete_idx = i;
                    snprintf(st->status_msg, sizeof(st->status_msg), "Tap 'Confirm?' again to delete AppID %llu",
                             (unsigned long long)st->games[i].appid);
                }
                render(st);
                return;
            }
        }
        row_y += 56;
    }
    st->pending_delete_idx = -1;
    render(st);
}

static void handle_ipc(host_state_t *st, int cfd) {
    char cmd[256];
    ssize_t n = read(cfd, cmd, sizeof(cmd) - 1);
    if (n <= 0) return;
    cmd[n] = '\0';
    while (n > 0 && (cmd[n - 1] == '\n' || cmd[n - 1] == '\r')) cmd[--n] = '\0';

    char resp[256];
    if (strcmp(cmd, "status") == 0) {
        snprintf(resp, sizeof(resp), "mode=%s tab=%s park=%d games=%d\n",
                 st->fullscreen ? "full" : "side", st->tab_library ? "library" : "steam",
                 st->park_confirmed, st->game_count);
    } else if (strcmp(cmd, "debug on") == 0 || strcmp(cmd, "debug off") == 0) {
        if (!st->debug_supported) {
            snprintf(resp, sizeof(resp), "ERR hud_unavailable\n");
        } else {
            st->debug = !strcmp(cmd, "debug on");
            st->perf_next_ms = 0;
            render(st);
            snprintf(resp, sizeof(resp), "OK debug=%d\n", st->debug);
        }
    } else if (!strcmp(cmd, "quality status")) {
        refresh_buffer(st);
        int rw, rh;
        const char *report = quality_report(st, &rw, &rh);
        char buffer[32] = "--";
        if (st->buffer_w) snprintf(buffer, sizeof(buffer), "%dx%d", st->buffer_w, st->buffer_h);
        snprintf(resp, sizeof(resp), "quality=%s target=%dx%d gs=%dx%d dxvk=%s view=%dx%d fsr=%s result=%s\n",
                 quality_name(st->quality), rw, rh, st->nested_w, st->nested_h, buffer, st->width,
                 st->height - content_top(st), fsr_report(st), report);
    } else if (strncmp(cmd, "quality ", 8) == 0) {
        int level;
        for (level = GPT_QUALITY_SMOOTH; level < GPT_QUALITY_COUNT; ++level)
            if (!strcmp(cmd + 8, quality_name((gpt_quality_t)level))) break;
        if (level >= GPT_QUALITY_COUNT) snprintf(resp, sizeof(resp), "ERR invalid_quality\n");
        else {
            if (st->quality != (gpt_quality_t)level) st->quality_dirty = 1;
            st->quality = (gpt_quality_t)level;
            render(st);
            snprintf(resp, sizeof(resp), "OK quality=%s\n", quality_name(st->quality));
        }
    } else if (strcmp(cmd, "mode side") == 0 || strcmp(cmd, "mode full") == 0 || strcmp(cmd, "mode toggle") == 0) {
        int want_full = !strcmp(cmd, "mode full") || (!strcmp(cmd, "mode toggle") && !st->fullscreen);
        int result = apply_mode(st, want_full);
        if (result == MODE_PENDING) snprintf(resp, sizeof(resp), "OK pending=%s\n", want_full ? "full" : "side");
        else if (result == MODE_DENIED) snprintf(resp, sizeof(resp), "DENIED not_parked\n");
        else snprintf(resp, sizeof(resp), "OK mode=%s\n", st->fullscreen ? "full" : "side");
    } else if (strcmp(cmd, "tab steam") == 0) {
        st->tab_library = 0;
        if (st->session_closed || st->session_pid <= 0) start_session(st);
        st->focused_steam_win = None;
        sync_gamescope_visibility(st);
        render(st);
        snprintf(resp, sizeof(resp), "OK tab=steam\n");
    } else if (strcmp(cmd, "tab library") == 0) {
        st->tab_library = 1; refresh_library(st); sync_gamescope_visibility(st); render(st);
        snprintf(resp, sizeof(resp), "OK tab=library games=%d\n", st->game_count);
    } else if (strcmp(cmd, "park 1") == 0) {
        st->park_confirmed = 1;
        snprintf(st->status_msg, sizeof(st->status_msg), "Park confirmed: Fullscreen FSR 1.0 allowed");
        render(st);
        snprintf(resp, sizeof(resp), "OK park=1\n");
    } else if (strcmp(cmd, "park 0") == 0) {
        st->park_confirmed = 0;
        if (st->fullscreen || st->full_request_deadline) apply_mode(st, 0);
        else {
            snprintf(st->status_msg, sizeof(st->status_msg), "Park cleared: Side Panel only");
            render(st);
        }
        snprintf(resp, sizeof(resp), "OK park=0\n");
    } else if (strncmp(cmd, "sleep prepare ", 14) == 0) {
        // A watcher from a previous worker must not close a new session.
        char expected[32];
        snprintf(expected, sizeof(expected), "%ld", (long)getpid());
        if (strcmp(cmd + 14, expected) || !is_itt_window(st->gs_dpy, st->game_window)) {
            snprintf(resp, sizeof(resp), "ERR wrong_session_or_game\n");
        } else if (request_game_close(st)) {
            if (st->fullscreen || st->full_request_deadline) apply_mode(st, 0);
            snprintf(resp, sizeof(resp), "OK game_close_requested\n");
        } else snprintf(resp, sizeof(resp), "ERR game_window_not_ready\n");
    } else if (strcmp(cmd, "chat dismiss") == 0) {
        snprintf(resp, sizeof(resp), "%s\n", request_chat_close(st) ? "OK chat_close_requested" : "ERR chat_not_focused");
    } else if (strcmp(cmd, "close") == 0) {
        g_stop = 1;
        snprintf(resp, sizeof(resp), "OK closing\n");
    } else if (strncmp(cmd, "delete ", 7) == 0) {
        char *end = NULL;
        unsigned long long appid = strtoull(cmd + 7, &end, 10);
        if (appid > 0 && end && *end == '\0') {
            int rc = run_storage_cmd(st, "delete", (uint64_t)appid);
            snprintf(resp, sizeof(resp), "%s %s\n", rc == 0 ? "OK" : "ERR", st->status_msg);
        } else {
            snprintf(resp, sizeof(resp), "ERR invalid_appid\n");
        }
        render(st);
    } else {
        snprintf(resp, sizeof(resp), "ERR unknown_cmd\n");
    }
    ssize_t ignored = write(cfd, resp, strlen(resp));
    (void)ignored;
}

static int setup_socket(const char *path) {
    struct sockaddr_un sa;
    if (!path || strlen(path) >= sizeof(sa.sun_path)) return -1;
    int fd = socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (fd < 0) return -1;
    unlink(path);
    memset(&sa, 0, sizeof(sa));
    sa.sun_family = AF_UNIX;
    memcpy(sa.sun_path, path, strlen(path) + 1);
    if (bind(fd, (struct sockaddr *)&sa, sizeof(sa)) < 0 || listen(fd, 8) < 0) {
        close(fd);
        return -1;
    }
    fcntl(fd, F_SETFL, O_NONBLOCK);
    return fd;
}

static pid_t start_sleep_watch(const host_state_t *st) {
    if (st->listen_fd < 0 || access("/usr/local/bin/lv", X_OK)) return -1;
    const char *base = getenv("GPT_RUNTIME_BASE");
    if (!base || !*base) base = "/mnt/steam/steam_verify";
    char watch[512], worker[32];
    snprintf(worker, sizeof(worker), "%ld", (long)getpid());
    int n = snprintf(watch, sizeof(watch), "%s/bin/gameplay-sleep-watch.sh", base);
    if (n < 0 || (size_t)n >= sizeof(watch) || access(watch, R_OK)) return -1;
    pid_t child = fork();
    if (!child) {
        execl("/bin/sh", "sh", watch, worker, st->sock_path, (char *)NULL);
        _exit(127);
    }
    return child;
}

static int run_worker(int argc, char **argv, int recovering, int manual_start) {
    host_state_t st;
    memset(&st, 0, sizeof(st));
    st.width = GPT_SIDE_WIDTH;
    st.height = GPT_SIDE_HEIGHT;
    st.quality = GPT_QUALITY_BALANCED;
    st.dxvk_since = time(NULL);
    st.pending_delete_idx = -1;
    st.session_pid = -1;
    st.listen_fd = -1;
    int start_idle = 0;
    snprintf(st.steamapps_dir, sizeof(st.steamapps_dir), "/mnt/gameplay-games/steamapps");
    snprintf(st.storage_script, sizeof(st.storage_script), "/mnt/steam/steam_verify/bin/gameplay-storage.sh");
    snprintf(st.session_script, sizeof(st.session_script), "/mnt/steam/steam_verify/bin/gameplay-session.sh");
    snprintf(st.sock_path, sizeof(st.sock_path), "%s", GPT_CONTROL_SOCK);
    snprintf(st.status_msg, sizeof(st.status_msg), "Ready (Side Panel default)");

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--park-confirmed") == 0) st.park_confirmed = 1;
        else if (strcmp(argv[i], "--debug") == 0) st.debug = 1;
        else if (strcmp(argv[i], "--idle") == 0) start_idle = 1;
        else if (strcmp(argv[i], "--fullscreen") == 0) st.fullscreen = 1;
        else if (strcmp(argv[i], "--exit-on-close") == 0) st.exit_on_close = 1;
        else if (strcmp(argv[i], "--steamapps") == 0 && i + 1 < argc) snprintf(st.steamapps_dir, sizeof(st.steamapps_dir), "%s", argv[++i]);
        else if (strcmp(argv[i], "--storage-script") == 0 && i + 1 < argc) snprintf(st.storage_script, sizeof(st.storage_script), "%s", argv[++i]);
        else if (strcmp(argv[i], "--session-script") == 0 && i + 1 < argc) snprintf(st.session_script, sizeof(st.session_script), "%s", argv[++i]);
        else if (strcmp(argv[i], "--sock") == 0 && i + 1 < argc) snprintf(st.sock_path, sizeof(st.sock_path), "%s", argv[++i]);
        else if (strcmp(argv[i], "--parent") == 0 && i + 1 < argc) snprintf(st.parent_hex, sizeof(st.parent_hex), "%s", argv[++i]);
        else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [--park-confirmed] [--fullscreen] [--parent 0xWIN] [--steamapps DIR] [--storage-script SH] [--session-script SH] [--sock PATH] [--debug] [--idle]\n", argv[0]);
            return 0;
        }
    }

    if (recovering) {
        st.fullscreen = 0;
        st.park_confirmed = 0;
    }
    io_host = &st;
    signal(SIGALRM, on_nested_timeout);
    XSetErrorHandler(ignore_x_err);
    XSetIOErrorHandler(on_x_io_error);

    st.dpy = XOpenDisplay(NULL);
    if (!st.dpy) {
        fprintf(stderr, "gameplay-host: cannot open DISPLAY\n");
        return 1;
    }
    int shape_event, shape_error, shape_major, shape_minor;
    st.debug_supported = XShapeQueryExtension(st.dpy, &shape_event, &shape_error) &&
                         XShapeQueryVersion(st.dpy, &shape_major, &shape_minor) &&
                         (shape_major > 1 || (shape_major == 1 && shape_minor >= 1));
    if (st.debug && !st.debug_supported) st.debug = 0;
    st.root = DefaultRootWindow(st.dpy);
    st.parent_win = st.parent_hex[0] ? (Window)strtoul(st.parent_hex, NULL, 0) : st.root;
    if (st.fullscreen && !st.park_confirmed) {
        fprintf(stderr, "gameplay-host: --fullscreen denied without --park-confirmed; falling back to side panel\n");
        st.fullscreen = 0;
    }
    st.width = st.fullscreen ? GPT_FULL_WIDTH : GPT_SIDE_WIDTH;
    st.height = st.fullscreen ? GPT_FULL_PANEL_HEIGHT : GPT_SIDE_HEIGHT;

    st.win = XCreateSimpleWindow(st.dpy, st.parent_win, 0, 0,
                                 (unsigned int)st.width, (unsigned int)st.height,
                                 0, 0, 0x0F172A);
    XStoreName(st.dpy, st.win, GPT_VIEW_WINDOW_NAME);
    XClassHint ch;
    ch.res_name = (char *)GPT_VIEW_WINDOW_NAME;
    ch.res_class = (char *)GPT_VIEW_WINDOW_NAME;
    XSetClassHint(st.dpy, st.win, &ch);
    XSelectInput(st.dpy, st.win, ExposureMask | ButtonPressMask | ButtonReleaseMask | StructureNotifyMask);
    st.gc = XCreateGC(st.dpy, st.win, 0, NULL);
    XFontStruct *font = XLoadQueryFont(st.dpy, "9x15bold");
    if (!font) font = XLoadQueryFont(st.dpy, "9x15");
    if (!font) font = XLoadQueryFont(st.dpy, "fixed");
    if (font) XSetFont(st.dpy, st.gc, font->fid);
    Atom touch_atom = XInternAtom(st.dpy, GPT_TOUCH_ATOM, False);
    st.mode_atom = XInternAtom(st.dpy, GPT_MODE_ATOM, False);
    st.state_atom = XInternAtom(st.dpy, GPT_STATE_ATOM, False);
    // QtCar outlives this host and only publishes when geometry changes. Removing
    // its matching side-panel state makes the first expand race changeParent().
    // Never inherit a previous host's fullscreen state as permission to expand.
    int initial_w = 0, initial_h = 0, initial_mode = 0;
    if (!st.fullscreen && read_state_prop(&st, &initial_w, &initial_h, &initial_mode) &&
        !initial_mode && initial_w == st.width && initial_h == st.height) {
        st.qtcar_managed = 1;
    } else {
        XDeleteProperty(st.dpy, st.root, st.state_atom);
    }
    XSetSelectionOwner(st.dpy, touch_atom, st.win, CurrentTime);
    XSelectInput(st.dpy, st.root, PropertyChangeMask);
    write_mode_prop(&st, st.fullscreen);
    XMapRaised(st.dpy, st.win);

    st.listen_fd = setup_socket(st.sock_path);
    pid_t sleep_watch = -1;
    long long next_watch = 0;
    refresh_library(&st);
    if (manual_start || (start_idle && !recovering)) {
        st.session_closed = 1;
        snprintf(st.status_msg, sizeof(st.status_msg), "%s", manual_start ?
                 "Steam display stopped again - tap Steam to retry" : "Tap Steam to start a game session");
    } else if (!g_stop) {
        start_session(&st);
    }
    render(&st);

    int xfd = ConnectionNumber(st.dpy);
    while (!g_stop) {
        struct pollfd pfds[2];
        pfds[0].fd = xfd;
        pfds[0].events = POLLIN;
        pfds[1].fd = st.listen_fd;
        pfds[1].events = st.listen_fd >= 0 ? POLLIN : 0;
        poll(pfds, st.listen_fd >= 0 ? 2 : 1, 250);

        while (XPending(st.dpy)) {
            XEvent ev;
            XNextEvent(st.dpy, &ev);
            if (ev.type == Expose) {
                if (ev.xexpose.count == 0) render(&st);
            } else if (ev.type == PropertyNotify && ev.xproperty.window == st.root) {
                if (ev.xproperty.atom == st.state_atom) {
                    sync_from_qtcar_state(&st);
                } else if (ev.xproperty.atom == st.mode_atom) {
                    int ok = 0;
                    int prop_mode = read_mode_prop(&st, &ok);
                    if (ok && prop_mode != st.last_mode_prop && prop_mode != st.fullscreen && !st.qtcar_managed) {
                        fprintf(stderr, "gameplay-host: synced mode=%d from root\n", prop_mode);
                        fflush(stderr);
                        apply_mode_internal(&st, prop_mode, 0);
                    }
                }
            } else if (ev.type == ButtonPress) {
                // Ignore synthetic XSendEvent mouse clicks emitted by QtCar ExternalInteractiveView
                // (whose offscreen Y offset would overwrite accurate _GAMEPLAY_TOUCH_V1 coordinates).
                if (!ev.xbutton.send_event) {
                    handle_click(&st, ev.xbutton.x, ev.xbutton.y);
                }
            } else if (ev.type == ClientMessage && ev.xclient.message_type == touch_atom) {
                long phase = ev.xclient.data.l[0] & 0xff;
                int tx = (int)ev.xclient.data.l[1];
                int ty = (int)ev.xclient.data.l[2];
                if (st.touch_log_count < 24) {
                    ++st.touch_log_count;
                    fprintf(stderr, "gameplay-host: touch phase=%ld x=%d y=%d\n", phase, tx, ty);
                    fflush(stderr);
                }
                if (phase == GPT_TOUCH_DOWN) {
                    if (ty < content_top(&st) || st.tab_library || (tx < 72 && ty < GPT_TOOLBAR_HEIGHT))
                        handle_click(&st, tx, ty);
                    else forward_mouse_to_gs(&st, GPT_TOUCH_DOWN, tx, ty);
                } else if (phase == GPT_TOUCH_MOVE || phase == GPT_TOUCH_UP || phase == GPT_TOUCH_CANCEL) {
                    if (st.touch_down || (ty >= content_top(&st) && !st.tab_library))
                        forward_mouse_to_gs(&st, phase, tx, ty);
                }
            }
        }
        if (st.listen_fd >= 0 && (pfds[1].revents & POLLIN)) {
            int cfd = accept(st.listen_fd, NULL, NULL);
            if (cfd >= 0) {
                handle_ipc(&st, cfd);
                close(cfd);
            }
        }
        maybe_embed_gamescope(&st);
        Window previous_game = st.game_window;
        maybe_focus_steam_main(&st);
        if (st.game_window != previous_game) {
            if (previous_game && !st.game_window) st.dxvk_since = time(NULL);
            st.verify_after = st.fullscreen && st.game_window ? monotonic_ms() + 4000 : 0;
            st.perf_next_ms = 0;
            render(&st);
        }
        if (!g_stop && sleep_watch <= 0 && st.game_window && monotonic_ms() >= next_watch) {
            next_watch = monotonic_ms() + 10000;
            if (is_itt_window(st.gs_dpy, st.game_window)) sleep_watch = start_sleep_watch(&st);
        }
        if (!g_stop) update_perf_hud(&st);
        if (!g_stop && st.display_ready_deadline && monotonic_ms() >= st.display_ready_deadline &&
            (!st.gs_win || (!st.tab_library && st.fn_xtst_motion && !st.gs_dpy))) {
            fprintf(stderr, "gameplay-host: nested display did not become ready\n");
            terminate_session(&st);
            return GPT_NESTED_X_LOST;
        }
        sync_from_qtcar_state(&st);
        if (!g_stop) advance_full_play(&st);
        // Reap exited background children without breaking waitpid() in delete/stop paths.
        pid_t reaped;
        while ((reaped = waitpid(-1, NULL, WNOHANG)) > 0) {
            if (reaped == sleep_watch) sleep_watch = -1;
            if (reaped == st.session_pid) {
                st.session_pid = -1;
                g_session_pid = 0;
                st.display_ready_deadline = 0;
                st.gs_win = None;
                st.game_window = None;
            }
        }
    }

    write_mode_prop(&st, 0);
    stop_session(&st);
    if (font) XFreeFont(st.dpy, font);
    if (st.listen_fd >= 0) {
        close(st.listen_fd);
        unlink(st.sock_path);
    }
    XFreeGC(st.dpy, st.gc);
    XDestroyWindow(st.dpy, st.win);
    XCloseDisplay(st.dpy);
    io_host = NULL;
    return 0;
}

int main(int argc, char **argv) {
    struct sigaction sa = {0};
    sa.sa_handler = on_sig;
    sigemptyset(&sa.sa_mask);
    sigaction(SIGINT, &sa, NULL);
    sigaction(SIGTERM, &sa, NULL);

    int recovering = 0;
    int manual_start = 0;
    int64_t last_restart = 0;
    pid_t owner = getpid();
    while (!g_stop) {
        pid_t child = fork();
        if (child < 0) { perror("gameplay-host: fork"); return 1; }
        if (child == 0) {
            // The supervisor retains the public PID for the gamepad watcher.
            prctl(PR_SET_NAME, "gpt-host-x11", 0, 0, 0);
            if (prctl(PR_SET_PDEATHSIG, SIGTERM) < 0 || getppid() != owner) _exit(1);
            return run_worker(argc, argv, recovering, manual_start);
        }
        g_worker_pid = child;
        int status = 0;
        pid_t reaped;
        do {
            if (g_stop) kill(child, SIGTERM);
            reaped = waitpid(child, &status, 0);
        } while (reaped < 0 && errno == EINTR);
        g_worker_pid = 0;
        if (g_stop) return 0;
        if (reaped < 0 || !WIFEXITED(status)) return 1;
        int code = WEXITSTATUS(status);
        if (code != GPT_NESTED_X_LOST) return code;

        int64_t now = monotonic_ms();
        manual_start = last_restart && now - last_restart < 60000;
        last_restart = now;
        recovering = 1;
        fprintf(stderr, "gameplay-host: %s after nested Xwayland loss\n",
                manual_start ? "showing manual Steam retry" : "restarting Steam in side panel");
        // Let gamescope release the nested socket. Do not relaunch a game or
        // carry a previous parking confirmation into the recovered worker.
        if (!manual_start) sleep(1);
    }
    return 0;
}
