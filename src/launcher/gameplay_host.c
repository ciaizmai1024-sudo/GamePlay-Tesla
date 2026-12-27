// GamePlay-Tesla native X11 host & control daemon (GPL-3.0).
// - Opens in side-panel (1180x1020) by default and launches Steam login UI via gamescope :1.
// - Top 48px touch toolbar: [Full/Side] [Steam] [Library] [Close] + free disk display.
// - Library tab lists installed Steam games (appmanifest_*.acf), supports 2-tap safe delete.
// - Fullscreen expansion requires parked safety gate (--park-confirmed or IPC "park 1").
#define _GNU_SOURCE
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/statvfs.h>
#include <sys/types.h>
#include <sys/un.h>
#include <sys/wait.h>
#include <unistd.h>

#include "../gameview/gameplay_protocol.h"
#include "steam_acf.h"

static volatile sig_atomic_t g_stop = 0;
static void on_sig(int sig) { (void)sig; g_stop = 1; }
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
    int steam_focused_once;
    Window gs_win;
    Display *gs_dpy;
    int (*fn_xtst_motion)(Display *, int, int, int, unsigned long);
    int (*fn_xtst_button)(Display *, unsigned int, int, unsigned long);
    pid_t session_pid;
    Display *dpy;
    Window root;
    Window win;
    Window parent_win;
    GC gc;
    int listen_fd;
    int touch_down;
} host_state_t;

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
    st->pending_delete_idx = -1;
}

static void stop_session(host_state_t *st) {
    if (st->gs_dpy) {
        XCloseDisplay(st->gs_dpy);
        st->gs_dpy = NULL;
    }
    st->gs_win = None;
    st->steam_focused_once = 0;
    if (st->session_pid > 0) {
        kill(-st->session_pid, SIGTERM);
        for (int i = 0; i < 20; ++i) {
            if (waitpid(st->session_pid, NULL, WNOHANG) > 0) {
                st->session_pid = -1;
                return;
            }
            usleep(100000);
        }
        kill(-st->session_pid, SIGKILL);
        waitpid(st->session_pid, NULL, WNOHANG);
        st->session_pid = -1;
    }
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

static void maybe_embed_gamescope(host_state_t *st) {
    if (st->session_pid <= 0 || st->gs_win != None) return;
    Window root_ret = None, parent_ret = None, *kids = NULL;
    unsigned int nkids = 0;
    if (!XQueryTree(st->dpy, st->root, &root_ret, &parent_ret, &kids, &nkids)) return;
    for (unsigned int i = 0; i < nkids; ++i) {
        if (kids[i] == st->win) continue;
        if (is_gamescope_window(st->dpy, kids[i])) {
            st->gs_win = kids[i];
            int ch = st->height - GPT_TOOLBAR_HEIGHT;
            if (ch < 64) ch = 64;
            XReparentWindow(st->dpy, st->gs_win, st->win, 0, GPT_TOOLBAR_HEIGHT);
            XMoveResizeWindow(st->dpy, st->gs_win, 0, GPT_TOOLBAR_HEIGHT,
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

static void sync_gamescope_visibility(host_state_t *st) {
    if (!st->gs_win) return;
    if (!st->tab_library && !st->session_closed) {
        int ch = st->height - GPT_TOOLBAR_HEIGHT;
        if (ch < 64) ch = 64;
        XMoveResizeWindow(st->dpy, st->gs_win, 0, GPT_TOOLBAR_HEIGHT,
                          (unsigned int)st->width, (unsigned int)ch);
        XMapRaised(st->dpy, st->gs_win);
    } else {
        XUnmapWindow(st->dpy, st->gs_win);
    }
    XFlush(st->dpy);
}

static int ensure_gs_xtest(host_state_t *st) {
    if (!st->fn_xtst_motion || !st->fn_xtst_button) {
        void *h = dlopen("libXtst.so.6", RTLD_LAZY | RTLD_LOCAL);
        if (!h) return 0;
        st->fn_xtst_motion = (int (*)(Display *, int, int, int, unsigned long))dlsym(h, "XTestFakeMotionEvent");
        st->fn_xtst_button = (int (*)(Display *, unsigned int, int, unsigned long))dlsym(h, "XTestFakeButtonEvent");
        if (!st->fn_xtst_motion || !st->fn_xtst_button) return 0;
    }
    if (!st->gs_dpy && st->gs_win != None) {
        st->gs_dpy = XOpenDisplay(":1");
    }
    return st->gs_dpy != NULL;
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

static void maybe_focus_steam_main(host_state_t *st) {
    if (!st->gs_win || st->tab_library || st->session_closed) return;
    if (!ensure_gs_xtest(st)) return;
    Display *d = st->gs_dpy;
    Window root = DefaultRootWindow(d), rr = None, pr = None, *kids = NULL;
    unsigned int nk = 0;
    if (!XQueryTree(d, root, &rr, &pr, &kids, &nk)) return;
    Window steam_win = None;
    for (unsigned int i = 0; i < nk; ++i) {
        XWindowAttributes a;
        if (!XGetWindowAttributes(d, kids[i], &a) || a.map_state != IsViewable) continue;
        char nm[256];
        get_utf8_name(d, kids[i], nm, sizeof(nm));
        if (strstr(nm, "\xe5\xa5\xbd\xe5\x8f\x8b") || strstr(nm, "Friends")) {
            XUnmapWindow(d, kids[i]);
        } else if (strcmp(nm, "Steam") == 0 && a.width >= 600) {
            steam_win = kids[i];
        }
    }
    if (kids) XFree(kids);
    if (steam_win && !st->steam_focused_once) {
        int ch = st->height - GPT_TOOLBAR_HEIGHT;
        if (ch < 64) ch = 64;
        XMoveResizeWindow(d, steam_win, 0, 0, (unsigned int)st->width, (unsigned int)ch);
        XMapRaised(d, steam_win);
        XSetInputFocus(d, steam_win, RevertToParent, CurrentTime);
        st->steam_focused_once = 1;
        fprintf(stderr, "gameplay-host: focused Steam main win=0x%lx (%dx%d)\n",
                (unsigned long)steam_win, st->width, ch);
        fflush(stderr);
    }
    XFlush(d);
}

static void forward_mouse_to_gs(host_state_t *st, long phase, int x, int y) {
    if (!st->gs_win || st->tab_library || st->session_closed) return;
    int gy = y - GPT_TOOLBAR_HEIGHT;
    if (gy < 0) return;

    // Prefer XTest directly on gamescope's isolated Xwayland (:1):
    // bypasses SDL2 XSendEvent filtering and never moves QtCar's :0.0 cursor.
    if (ensure_gs_xtest(st)) {
        st->fn_xtst_motion(st->gs_dpy, -1, x, gy, CurrentTime);
        if (phase == GPT_TOUCH_DOWN) st->fn_xtst_button(st->gs_dpy, Button1, True, CurrentTime);
        else if (phase == GPT_TOUCH_UP) st->fn_xtst_button(st->gs_dpy, Button1, False, CurrentTime);
        XFlush(st->gs_dpy);
        return;
    }

    XEvent mev;
    memset(&mev, 0, sizeof(mev));
    mev.type = MotionNotify;
    mev.xmotion.display = st->dpy;
    mev.xmotion.window = st->gs_win;
    mev.xmotion.root = st->root;
    mev.xmotion.x = x;
    mev.xmotion.y = gy;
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
        bev.xbutton.y = gy;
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
    pid_t pid = fork();
    if (pid == 0) {
        setsid();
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
    char idbuf[32], lib_root[256];
    snprintf(idbuf, sizeof(idbuf), "%llu", (unsigned long long)appid);
    derive_library_root(st->steamapps_dir, lib_root, sizeof(lib_root));
    pid_t pid = fork();
    if (pid == 0) {
        setenv("GPT_STEAM_LIBRARY", lib_root, 1);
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
    snprintf(st->status_msg, sizeof(st->status_msg), "Launched AppID %s", idbuf);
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

static void render(host_state_t *st) {
    // Background
    draw_rect(st, 0, 0, st->width, st->height, 0x0F172A, 0);
    // Top 48px toolbar
    draw_rect(st, 0, 0, st->width, GPT_TOOLBAR_HEIGHT, 0x1E293B, 0x334155);

    const char *mode_lbl = st->fullscreen ? "Side Panel" : "Fullscreen";
    draw_rect(st, 10, 6, 140, 36, st->fullscreen ? 0x0284C7 : 0x334155, 0x475569);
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

    // Right-aligned Close button
    int close_x = st->width - 106;
    draw_rect(st, close_x, 6, 96, 36, 0xB91C1C, 0xEF4444);
    draw_text(st, close_x + 26, 29, "Close", 0xFFFFFF);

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

static void apply_mode(host_state_t *st, int want_full) {
    if (want_full && !st->park_confirmed) {
        snprintf(st->status_msg, sizeof(st->status_msg), "Fullscreen blocked: vehicle not confirmed parked (P gear)");
        return;
    }
    st->fullscreen = want_full ? 1 : 0;
    st->width = st->fullscreen ? GPT_FULL_WIDTH : GPT_SIDE_WIDTH;
    st->height = st->fullscreen ? GPT_FULL_HEIGHT : GPT_SIDE_HEIGHT;
    XResizeWindow(st->dpy, st->win, (unsigned int)st->width, (unsigned int)st->height);
    if (!st->tab_library) {
        // Keep Steam alive across Side <-> Full transitions; only resize/remap gamescope.
        if (st->session_pid <= 0 || st->session_closed) start_session(st);
        else sync_gamescope_visibility(st);
        snprintf(st->status_msg, sizeof(st->status_msg),
                 st->fullscreen ? "Fullscreen Steam (1920x1200)" : "Side Panel Steam (1180x1020)");
    } else {
        snprintf(st->status_msg, sizeof(st->status_msg),
                 st->fullscreen ? "Fullscreen Library (1920x1200)" : "Side Panel Library (1180x1020)");
    }
    render(st);
}

static void handle_click(host_state_t *st, int x, int y) {
    if (y >= 6 && y <= 42) {
        if (x >= 10 && x <= 150) {
            apply_mode(st, !st->fullscreen);
            return;
        }
        if (x >= 160 && x <= 260) {
            st->tab_library = 0;
            if (st->session_closed || st->session_pid <= 0) start_session(st);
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
        if (x >= st->width - 106 && x <= st->width - 10) {
            if (st->exit_on_close) {
                g_stop = 1;
            } else {
                stop_session(st);
                st->session_closed = 1;
                st->tab_library = 0;
                snprintf(st->status_msg, sizeof(st->status_msg), "Steam closed - tap Steam to reopen");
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
            if (x >= launch_x && x <= launch_x + 96) {
                st->tab_library = 0;
                run_storage_cmd(st, "launch", st->games[i].appid);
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
    } else if (strcmp(cmd, "mode side") == 0) {
        apply_mode(st, 0);
        snprintf(resp, sizeof(resp), "OK mode=side\n");
    } else if (strcmp(cmd, "mode full") == 0) {
        apply_mode(st, 1);
        snprintf(resp, sizeof(resp), "%s\n", st->fullscreen ? "OK mode=full" : "DENIED not_parked");
    } else if (strcmp(cmd, "mode toggle") == 0) {
        apply_mode(st, !st->fullscreen);
        snprintf(resp, sizeof(resp), "OK mode=%s\n", st->fullscreen ? "full" : "side");
    } else if (strcmp(cmd, "tab steam") == 0) {
        st->tab_library = 0;
        if (st->session_closed || st->session_pid <= 0) start_session(st);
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
        if (st->fullscreen) apply_mode(st, 0);
        else {
            snprintf(st->status_msg, sizeof(st->status_msg), "Park cleared: Side Panel only");
            render(st);
        }
        snprintf(resp, sizeof(resp), "OK park=0\n");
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
    int fd = socket(AF_UNIX, SOCK_STREAM, 0);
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

int main(int argc, char **argv) {
    host_state_t st;
    memset(&st, 0, sizeof(st));
    st.width = GPT_SIDE_WIDTH;
    st.height = GPT_SIDE_HEIGHT;
    st.pending_delete_idx = -1;
    st.session_pid = -1;
    st.listen_fd = -1;
    snprintf(st.steamapps_dir, sizeof(st.steamapps_dir), "/mnt/gameplay-games/steamapps");
    snprintf(st.storage_script, sizeof(st.storage_script), "/mnt/steam/steam_verify/bin/gameplay-storage.sh");
    snprintf(st.session_script, sizeof(st.session_script), "/mnt/steam/steam_verify/bin/gameplay-session.sh");
    snprintf(st.sock_path, sizeof(st.sock_path), "%s", GPT_CONTROL_SOCK);
    snprintf(st.status_msg, sizeof(st.status_msg), "Ready (Side Panel default)");

    for (int i = 1; i < argc; ++i) {
        if (strcmp(argv[i], "--park-confirmed") == 0) st.park_confirmed = 1;
        else if (strcmp(argv[i], "--fullscreen") == 0) st.fullscreen = 1;
        else if (strcmp(argv[i], "--exit-on-close") == 0) st.exit_on_close = 1;
        else if (strcmp(argv[i], "--steamapps") == 0 && i + 1 < argc) snprintf(st.steamapps_dir, sizeof(st.steamapps_dir), "%s", argv[++i]);
        else if (strcmp(argv[i], "--storage-script") == 0 && i + 1 < argc) snprintf(st.storage_script, sizeof(st.storage_script), "%s", argv[++i]);
        else if (strcmp(argv[i], "--session-script") == 0 && i + 1 < argc) snprintf(st.session_script, sizeof(st.session_script), "%s", argv[++i]);
        else if (strcmp(argv[i], "--sock") == 0 && i + 1 < argc) snprintf(st.sock_path, sizeof(st.sock_path), "%s", argv[++i]);
        else if (strcmp(argv[i], "--parent") == 0 && i + 1 < argc) snprintf(st.parent_hex, sizeof(st.parent_hex), "%s", argv[++i]);
        else if (strcmp(argv[i], "--help") == 0) {
            printf("Usage: %s [--park-confirmed] [--fullscreen] [--parent 0xWIN] [--steamapps DIR] [--storage-script SH] [--session-script SH] [--sock PATH]\n", argv[0]);
            return 0;
        }
    }

    signal(SIGINT, on_sig);
    signal(SIGTERM, on_sig);
    XSetErrorHandler(ignore_x_err);

    st.dpy = XOpenDisplay(NULL);
    if (!st.dpy) {
        fprintf(stderr, "gameplay-host: cannot open DISPLAY\n");
        return 1;
    }
    st.root = DefaultRootWindow(st.dpy);
    st.parent_win = st.parent_hex[0] ? (Window)strtoul(st.parent_hex, NULL, 0) : st.root;
    if (st.fullscreen && !st.park_confirmed) {
        fprintf(stderr, "gameplay-host: --fullscreen denied without --park-confirmed; falling back to side panel\n");
        st.fullscreen = 0;
    }
    st.width = st.fullscreen ? GPT_FULL_WIDTH : GPT_SIDE_WIDTH;
    st.height = st.fullscreen ? GPT_FULL_HEIGHT : GPT_SIDE_HEIGHT;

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
    XSetSelectionOwner(st.dpy, touch_atom, st.win, CurrentTime);
    XMapRaised(st.dpy, st.win);

    st.listen_fd = setup_socket(st.sock_path);
    refresh_library(&st);
    start_session(&st);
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
                render(&st);
            } else if (ev.type == ButtonPress) {
                handle_click(&st, ev.xbutton.x, ev.xbutton.y);
            } else if (ev.type == ClientMessage && ev.xclient.message_type == touch_atom) {
                long phase = ev.xclient.data.l[0] & 0xff;
                int tx = (int)ev.xclient.data.l[1];
                int ty = (int)ev.xclient.data.l[2];
                if (st.touch_log_count < 20) {
                    ++st.touch_log_count;
                    fprintf(stderr, "gameplay-host: touch phase=%ld x=%d y=%d\n", phase, tx, ty);
                    fflush(stderr);
                }
                if (phase == GPT_TOUCH_DOWN) {
                    if (ty < GPT_TOOLBAR_HEIGHT || st.tab_library) handle_click(&st, tx, ty);
                    else forward_mouse_to_gs(&st, GPT_TOUCH_DOWN, tx, ty);
                } else if (phase == GPT_TOUCH_MOVE || phase == GPT_TOUCH_UP) {
                    if (ty >= GPT_TOOLBAR_HEIGHT && !st.tab_library)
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
        maybe_focus_steam_main(&st);
        // Reap exited background children without breaking waitpid() in delete/stop paths.
        pid_t reaped;
        while ((reaped = waitpid(-1, NULL, WNOHANG)) > 0) {
            if (reaped == st.session_pid) {
                st.session_pid = -1;
                st.gs_win = None;
            }
        }
    }

    stop_session(&st);
    if (font) XFreeFont(st.dpy, font);
    if (st.listen_fd >= 0) {
        close(st.listen_fd);
        unlink(st.sock_path);
    }
    XFreeGC(st.dpy, st.gc);
    XDestroyWindow(st.dpy, st.win);
    XCloseDisplay(st.dpy);
    return 0;
}
