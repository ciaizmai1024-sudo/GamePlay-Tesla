#define _GNU_SOURCE
#include <ctype.h>
#include <dirent.h>
#include <dlfcn.h>
#include <errno.h>
#include <fcntl.h>
#include <gnu/libc-version.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/statvfs.h>
#include <sys/syscall.h>
#include <sys/types.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#include "../common/json_writer.h"

#define DIAG_VERSION "0.1.0"

/* -------------------------------------------------------------------------- */
/* Helpers (strictly read-only)                                               */
/* -------------------------------------------------------------------------- */

static bool read_file_first_line(const char *path, char *buf, size_t cap) {
    FILE *fp = fopen(path, "r");
    if (!fp) return false;
    bool ok = fgets(buf, (int)cap, fp) != NULL;
    fclose(fp);
    if (!ok) return false;
    size_t len = strlen(buf);
    while (len > 0 && (buf[len - 1] == '\n' || buf[len - 1] == '\r')) buf[--len] = '\0';
    return true;
}

static bool run_cmd_capture(const char *cmd, char *buf, size_t cap) {
    FILE *fp = popen(cmd, "r");
    if (!fp) return false;
    size_t n = fread(buf, 1, cap - 1, fp);
    buf[n] = '\0';
    int rc = pclose(fp);
    while (n > 0 && (buf[n - 1] == '\n' || buf[n - 1] == '\r' || buf[n - 1] == ' ')) buf[--n] = '\0';
    return rc == 0 || n > 0;
}

static bool path_exists(const char *p) {
    struct stat st;
    return stat(p, &st) == 0;
}

static bool find_in_path(const char *name, char *out, size_t cap) {
    const char *path_env = getenv("PATH");
    if (!path_env) path_env = "/usr/local/bin:/usr/bin:/bin";
    char copy[4096];
    snprintf(copy, sizeof(copy), "%s", path_env);
    char *save = NULL;
    for (char *tok = strtok_r(copy, ":", &save); tok; tok = strtok_r(NULL, ":", &save)) {
        snprintf(out, cap, "%s/%s", tok, name);
        if (access(out, X_OK) == 0) return true;
    }
    out[0] = '\0';
    return false;
}

static void trim_ws(char *s) {
    size_t len = strlen(s);
    while (len > 0 && isspace((unsigned char)s[len - 1])) s[--len] = '\0';
    char *p = s;
    while (*p && isspace((unsigned char)*p)) p++;
    if (p != s) memmove(s, p, strlen(p) + 1);
}

/* -------------------------------------------------------------------------- */
/* 1. CPU                                                                     */
/* -------------------------------------------------------------------------- */

static void collect_cpu(JsonWriter *jw) {
    jw_obj_begin_key(jw, "cpu");
    long nproc_online = sysconf(_SC_NPROCESSORS_ONLN);
    long nproc_conf = sysconf(_SC_NPROCESSORS_CONF);
    char vendor[128] = "", model[256] = "", flags[4096] = "";
    int phys_cores = 0;

    FILE *fp = fopen("/proc/cpuinfo", "r");
    if (fp) {
        char line[4096];
        while (fgets(line, sizeof(line), fp)) {
            char *colon = strchr(line, ':');
            if (!colon) continue;
            *colon = '\0';
            char *k = line, *v = colon + 1;
            trim_ws(k);
            trim_ws(v);
            if (!vendor[0] && strcmp(k, "vendor_id") == 0) snprintf(vendor, sizeof(vendor), "%s", v);
            else if (!model[0] && strcmp(k, "model name") == 0) snprintf(model, sizeof(model), "%s", v);
            else if (!flags[0] && strcmp(k, "flags") == 0) snprintf(flags, sizeof(flags), "%s", v);
            else if (!phys_cores && strcmp(k, "cpu cores") == 0) phys_cores = atoi(v);
        }
        fclose(fp);
    }

    jw_str(jw, "vendor", vendor[0] ? vendor : "unknown");
    jw_str(jw, "model", model[0] ? model : "unknown");
    jw_i64(jw, "physical_cores_reported", phys_cores);
    jw_i64(jw, "logical_online", nproc_online);
    jw_i64(jw, "logical_configured", nproc_conf);

    jw_obj_begin_key(jw, "features");
    static const char *feat_list[] = {
        "sse4_1", "sse4_2", "avx", "avx2", "fma", "f16c", "aes",
        "bmi1", "bmi2", "popcnt", "sse4a", "abm", "fxsr", "xsave", "rdtscp", NULL
    };
    char pad[4100];
    snprintf(pad, sizeof(pad), " %s ", flags);
    for (int i = 0; feat_list[i]; i++) {
        char needle[64];
        snprintf(needle, sizeof(needle), " %s ", feat_list[i]);
        jw_bool(jw, feat_list[i], strstr(pad, needle) != NULL);
    }
    jw_obj_end(jw);
    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 2. Memory                                                                  */
/* -------------------------------------------------------------------------- */

static void collect_memory(JsonWriter *jw) {
    jw_obj_begin_key(jw, "memory");
    uint64_t total = 0, mem_free = 0, avail = 0, swap_total = 0, swap_free = 0, cached = 0;
    FILE *fp = fopen("/proc/meminfo", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            unsigned long long val = 0;
            if (sscanf(line, "MemTotal: %llu kB", &val) == 1) total = val * 1024ULL;
            else if (sscanf(line, "MemFree: %llu kB", &val) == 1) mem_free = val * 1024ULL;
            else if (sscanf(line, "MemAvailable: %llu kB", &val) == 1) avail = val * 1024ULL;
            else if (sscanf(line, "SwapTotal: %llu kB", &val) == 1) swap_total = val * 1024ULL;
            else if (sscanf(line, "SwapFree: %llu kB", &val) == 1) swap_free = val * 1024ULL;
            else if (sscanf(line, "Cached: %llu kB", &val) == 1) cached = val * 1024ULL;
        }
        fclose(fp);
    }
    jw_u64(jw, "total_bytes", total);
    jw_f64(jw, "total_gib", (double)total / (1024.0 * 1024.0 * 1024.0));
    jw_u64(jw, "available_bytes", avail);
    jw_f64(jw, "available_gib", (double)avail / (1024.0 * 1024.0 * 1024.0));
    jw_u64(jw, "free_bytes", mem_free);
    jw_u64(jw, "cached_bytes", cached);
    jw_u64(jw, "swap_total_bytes", swap_total);
    jw_u64(jw, "swap_free_bytes", swap_free);
    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 3. Kernel & Config & Safe Syscall Probes                                   */
/* -------------------------------------------------------------------------- */

static void collect_kernel(JsonWriter *jw, bool probe_int80) {
    struct utsname uts;
    memset(&uts, 0, sizeof(uts));
    uname(&uts);

    jw_obj_begin_key(jw, "kernel");
    jw_str(jw, "sysname", uts.sysname);
    jw_str(jw, "release", uts.release);
    jw_str(jw, "version", uts.version);
    jw_str(jw, "machine", uts.machine);

    /* Read kernel config if readable (no privilege escalation) */
    char cfg_src[256] = "";
    char cfg_cmd[512] = "";
    char boot_cfg[256];
    snprintf(boot_cfg, sizeof(boot_cfg), "/boot/config-%s", uts.release);
    if (access("/proc/config.gz", R_OK) == 0) {
        snprintf(cfg_src, sizeof(cfg_src), "/proc/config.gz");
        snprintf(cfg_cmd, sizeof(cfg_cmd), "gzip -dc /proc/config.gz 2>/dev/null");
    } else if (access(boot_cfg, R_OK) == 0) {
        snprintf(cfg_src, sizeof(cfg_src), "%s", boot_cfg);
        snprintf(cfg_cmd, sizeof(cfg_cmd), "cat '%s' 2>/dev/null", boot_cfg);
    }
    jw_str(jw, "config_source", cfg_src[0] ? cfg_src : "unavailable");

    static const char *keys[] = {
        "CONFIG_IA32_EMULATION",
        "CONFIG_MODIFY_LDT_SYSCALL",
        "CONFIG_USER_NS",
        "CONFIG_BINFMT_MISC",
        "CONFIG_FUSE_FS",
        "CONFIG_OVERLAY_FS",
        "CONFIG_X86_16BIT",
        "CONFIG_X86_ESPFIX64",
        "CONFIG_FUTEX",
        "CONFIG_NTSYNC",
        "CONFIG_SECCOMP",
        "CONFIG_SECURITY_APPARMOR",
        NULL
    };
    const char *vals[16];
    for (int i = 0; keys[i]; i++) vals[i] = "unknown";

    if (cfg_cmd[0]) {
        FILE *fp = popen(cfg_cmd, "r");
        if (fp) {
            char line[512];
            while (fgets(line, sizeof(line), fp)) {
                size_t l = strlen(line);
                while (l > 0 && (line[l - 1] == '\n' || line[l - 1] == '\r')) line[--l] = '\0';
                for (int i = 0; keys[i]; i++) {
                    size_t kl = strlen(keys[i]);
                    if (strncmp(line, keys[i], kl) == 0 && line[kl] == '=') {
                        if (strcmp(line + kl + 1, "y") == 0) vals[i] = "y";
                        else if (strcmp(line + kl + 1, "m") == 0) vals[i] = "m";
                        else vals[i] = "other";
                    } else if (line[0] == '#' && line[1] == ' ' &&
                               strncmp(line + 2, keys[i], kl) == 0 &&
                               strcmp(line + 2 + kl, " is not set") == 0) {
                        vals[i] = "n";
                    }
                }
            }
            pclose(fp);
        }
    }

    jw_obj_begin_key(jw, "config");
    for (int i = 0; keys[i]; i++) jw_str(jw, keys[i], vals[i]);
    jw_obj_end(jw);

    /* Safe read-only runtime probes */
    jw_obj_begin_key(jw, "probes");
    errno = 0;
    long ldt_rc = syscall(SYS_modify_ldt, 0, NULL, 0);
    int ldt_err = errno;
    jw_obj_begin_key(jw, "modify_ldt_read");
    jw_i64(jw, "return_value", ldt_rc);
    jw_i64(jw, "errno", ldt_rc == -1 ? ldt_err : 0);
    jw_str(jw, "errno_name", ldt_rc == -1 ? strerror(ldt_err) : "ok");
    jw_bool(jw, "syscall_present", !(ldt_rc == -1 && ldt_err == ENOSYS));
    jw_obj_end(jw);

    jw_bool(jw, "dev_ntsync_exists", path_exists("/dev/ntsync"));
    jw_bool(jw, "dev_dri_renderD128", path_exists("/dev/dri/renderD128"));
    jw_bool(jw, "dev_dri_card0", path_exists("/dev/dri/card0"));
    jw_bool(jw, "proc_self_ns_user", path_exists("/proc/self/ns/user"));
    jw_bool(jw, "xpin_sysfs_present", path_exists("/sys/kernel/security/xpin"));

    char line_tmp[64];
    if (read_file_first_line("/proc/sys/kernel/unprivileged_userns_clone", line_tmp, sizeof(line_tmp)))
        jw_str(jw, "unprivileged_userns_clone", line_tmp);
    else
        jw_null(jw, "unprivileged_userns_clone");

    if (read_file_first_line("/proc/sys/kernel/osrelease", line_tmp, sizeof(line_tmp)))
        jw_str(jw, "osrelease", line_tmp);

    /* Optional isolated fork probe for int $0x80 (disabled by default) */
    jw_obj_begin_key(jw, "int80_compat_probe");
    if (!probe_int80) {
        jw_str(jw, "status", "skipped");
        jw_str(jw, "note", "pass --probe-int80 to run isolated child probe");
    } else {
        pid_t pid = fork();
        if (pid == 0) {
            /* SYS_getpid (0x14) via IA-32 int 0x80; exits 0 if handled */
#if defined(__x86_64__)
            long ret;
            __asm__ volatile("int $0x80" : "=a"(ret) : "a"(20) : "memory", "cc");
            _exit(ret > 0 ? 0 : 2);
#else
            _exit(3);
#endif
        } else if (pid > 0) {
            int status = 0;
            waitpid(pid, &status, 0);
            if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                jw_str(jw, "status", "supported");
            } else if (WIFSIGNALED(status)) {
                jw_str(jw, "status", "crashed");
                jw_i64(jw, "signal", WTERMSIG(status));
            } else {
                jw_str(jw, "status", "failed");
                jw_i64(jw, "exit_code", WEXITSTATUS(status));
            }
        } else {
            jw_str(jw, "status", "fork_error");
        }
    }
    jw_obj_end(jw);

    jw_obj_end(jw);
    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 4. Runtime Libraries (glibc, libstdc++, Mesa)                              */
/* -------------------------------------------------------------------------- */

static void collect_libraries(JsonWriter *jw) {
    jw_obj_begin_key(jw, "libraries");
    jw_str(jw, "glibc_version", gnu_get_libc_version());
    jw_str(jw, "glibc_release", gnu_get_libc_release());

    void *stdcxx = dlopen("libstdc++.so.6", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libstdcxx_loadable", stdcxx != NULL);
    if (stdcxx) dlclose(stdcxx);

    /* Probe highest GLIBCXX symbol version via readelf/strings if available */
    char out[256] = "";
    if (run_cmd_capture(
            "sh -c 'for p in /usr/lib/libstdc++.so.6 /usr/lib/x86_64-linux-gnu/libstdc++.so.6 /lib64/libstdc++.so.6; do "
            "if [ -f \"$p\" ]; then strings \"$p\" 2>/dev/null | grep -E \"^GLIBCXX_3\\.4\\.[0-9]+$\" | sort -V | tail -n 1; break; fi; done'",
            out, sizeof(out)) && out[0]) {
        jw_str(jw, "libstdcxx_max_glibcxx", out);
    } else {
        jw_null(jw, "libstdcxx_max_glibcxx");
    }

    static const char *dri_candidates[] = {
        "/usr/lib/dri/radeonsi_dri.so",
        "/usr/lib/x86_64-linux-gnu/dri/radeonsi_dri.so",
        "/usr/lib64/dri/radeonsi_dri.so",
        NULL
    };
    const char *found_radeonsi = NULL;
    for (int i = 0; dri_candidates[i]; i++) {
        if (path_exists(dri_candidates[i])) { found_radeonsi = dri_candidates[i]; break; }
    }
    jw_str(jw, "radeonsi_dri_path", found_radeonsi);

    static const char *radv_candidates[] = {
        "/usr/lib/libvulkan_radeon.so",
        "/usr/lib/x86_64-linux-gnu/libvulkan_radeon.so",
        "/usr/lib64/libvulkan_radeon.so",
        NULL
    };
    const char *found_radv = NULL;
    for (int i = 0; radv_candidates[i]; i++) {
        if (path_exists(radv_candidates[i])) { found_radv = radv_candidates[i]; break; }
    }
    jw_str(jw, "libvulkan_radeon_path", found_radv);

    /* ICD manifests */
    jw_arr_begin_key(jw, "vulkan_icd_files");
    DIR *d = opendir("/usr/share/vulkan/icd.d");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (e->d_name[0] == '.') continue;
            char p[512];
            snprintf(p, sizeof(p), "/usr/share/vulkan/icd.d/%s", e->d_name);
            jw_arr_str(jw, p);
        }
        closedir(d);
    }
    jw_arr_end(jw);

    /* GPU hwmon read-only discovery */
    jw_arr_begin_key(jw, "drm_cards");
    DIR *drm = opendir("/sys/class/drm");
    if (drm) {
        struct dirent *e;
        while ((e = readdir(drm))) {
            if (strncmp(e->d_name, "card", 4) != 0 || strchr(e->d_name, '-')) continue;
            char p[512], val[128];
            jw_arr_obj_begin(jw);
            jw_str(jw, "name", e->d_name);
            snprintf(p, sizeof(p), "/sys/class/drm/%s/device/vendor", e->d_name);
            jw_str(jw, "vendor_id", read_file_first_line(p, val, sizeof(val)) ? val : NULL);
            snprintf(p, sizeof(p), "/sys/class/drm/%s/device/device", e->d_name);
            jw_str(jw, "device_id", read_file_first_line(p, val, sizeof(val)) ? val : NULL);
            snprintf(p, sizeof(p), "/sys/class/drm/%s/device/mem_info_vram_total", e->d_name);
            jw_str(jw, "vram_total_bytes", read_file_first_line(p, val, sizeof(val)) ? val : NULL);
            snprintf(p, sizeof(p), "/sys/class/drm/%s/device/mem_info_gtt_total", e->d_name);
            jw_str(jw, "gtt_total_bytes", read_file_first_line(p, val, sizeof(val)) ? val : NULL);
            snprintf(p, sizeof(p), "/sys/class/drm/%s/device/gpu_busy_percent", e->d_name);
            jw_str(jw, "gpu_busy_percent", read_file_first_line(p, val, sizeof(val)) ? val : NULL);
            jw_obj_end(jw);
        }
        closedir(drm);
    }
    jw_arr_end(jw);

    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 5. X11 & OpenGL (via dlopen, minimal ABI structs)                          */
/* -------------------------------------------------------------------------- */

typedef void Display;
typedef unsigned long XID;
typedef Display *(*PFN_XOpenDisplay)(const char *);
typedef int (*PFN_XCloseDisplay)(Display *);
typedef int (*PFN_XDefaultScreen)(Display *);
typedef int (*PFN_XDisplayWidth)(Display *, int);
typedef int (*PFN_XDisplayHeight)(Display *, int);
typedef int (*PFN_XDefaultDepth)(Display *, int);

static void collect_x11_and_gl(JsonWriter *jw) {
    const char *disp_env = getenv("DISPLAY");
    jw_obj_begin_key(jw, "x11");
    jw_str(jw, "display_env", disp_env);

    void *lx11 = dlopen("libX11.so.6", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libx11_loadable", lx11 != NULL);

    void *lxr = dlopen("libXrender.so.1", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libxrender_loadable", lxr != NULL);
    if (lxr) dlclose(lxr);

    void *lxd = dlopen("libXdamage.so.1", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libxdamage_loadable", lxd != NULL);
    if (lxd) dlclose(lxd);

    Display *dpy = NULL;
    if (lx11 && disp_env && disp_env[0]) {
        PFN_XOpenDisplay pOpen = (PFN_XOpenDisplay)dlsym(lx11, "XOpenDisplay");
        PFN_XDefaultScreen pDefScr = (PFN_XDefaultScreen)dlsym(lx11, "XDefaultScreen");
        PFN_XDisplayWidth pW = (PFN_XDisplayWidth)dlsym(lx11, "XDisplayWidth");
        PFN_XDisplayHeight pH = (PFN_XDisplayHeight)dlsym(lx11, "XDisplayHeight");
        PFN_XDefaultDepth pD = (PFN_XDefaultDepth)dlsym(lx11, "XDefaultDepth");
        if (pOpen) dpy = pOpen(NULL);
        jw_bool(jw, "connected", dpy != NULL);
        if (dpy && pDefScr && pW && pH && pD) {
            int scr = pDefScr(dpy);
            jw_i64(jw, "screen_index", scr);
            jw_i64(jw, "width", pW(dpy, scr));
            jw_i64(jw, "height", pH(dpy, scr));
            jw_i64(jw, "depth", pD(dpy, scr));
        }
    } else {
        jw_bool(jw, "connected", false);
    }
    jw_obj_end(jw);

    /* OpenGL probe (isolated child process so buggy X11/GLX drivers cannot crash diag) */
    jw_obj_begin_key(jw, "opengl");
    void *lgl = dlopen("libGL.so.1", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libgl_loadable", lgl != NULL);
    if (lgl && dpy) {
        int pfds[2] = { -1, -1 };
        if (pipe(pfds) == 0) {
            pid_t pid = fork();
            if (pid == 0) {
                close(pfds[0]);
                typedef void *(*PFN_glXChooseVisual)(Display *, int, int *);
                typedef void *(*PFN_glXCreateContext)(Display *, void *, void *, int);
                typedef int (*PFN_glXMakeCurrent)(Display *, XID, void *);
                typedef void (*PFN_glXDestroyContext)(Display *, void *);
                typedef XID (*PFN_XRootWindow)(Display *, int);
                typedef XID (*PFN_XCreateSimpleWindow)(Display *, XID, int, int, unsigned int, unsigned int, unsigned int, unsigned long, unsigned long);
                typedef int (*PFN_XDestroyWindow)(Display *, XID);
                typedef const unsigned char *(*PFN_glGetString)(unsigned int);
                typedef int (*PFN_glXQueryVersion)(Display *, int *, int *);

                Display *cdpy = ((PFN_XOpenDisplay)dlsym(lx11, "XOpenDisplay"))(NULL);
                if (!cdpy) _exit(10);
                FILE *out = fdopen(pfds[1], "w");
                if (!out) _exit(11);
                PFN_glXQueryVersion qv = (PFN_glXQueryVersion)dlsym(lgl, "glXQueryVersion");
                int maj = 0, min = 0;
                if (qv && qv(cdpy, &maj, &min)) fprintf(out, "glx=%d.%d\n", maj, min);
                PFN_glXChooseVisual cv = (PFN_glXChooseVisual)dlsym(lgl, "glXChooseVisual");
                PFN_glXCreateContext cc = (PFN_glXCreateContext)dlsym(lgl, "glXCreateContext");
                PFN_glXMakeCurrent mc = (PFN_glXMakeCurrent)dlsym(lgl, "glXMakeCurrent");
                PFN_glXDestroyContext dc = (PFN_glXDestroyContext)dlsym(lgl, "glXDestroyContext");
                PFN_glGetString gs = (PFN_glGetString)dlsym(lgl, "glGetString");
                PFN_XDefaultScreen pDefScr = (PFN_XDefaultScreen)dlsym(lx11, "XDefaultScreen");
                PFN_XRootWindow pRoot = (PFN_XRootWindow)dlsym(lx11, "XRootWindow");
                PFN_XCreateSimpleWindow pWin = (PFN_XCreateSimpleWindow)dlsym(lx11, "XCreateSimpleWindow");
                PFN_XDestroyWindow pDel = (PFN_XDestroyWindow)dlsym(lx11, "XDestroyWindow");
                if (cv && cc && mc && dc && gs && pDefScr && pRoot && pWin && pDel) {
                    int attr[] = { 4 /*GLX_RGBA*/, 5 /*GLX_DOUBLEBUFFER*/, 0 };
                    int scr = pDefScr(cdpy);
                    void *vi = cv(cdpy, scr, attr);
                    if (vi) {
                        void *ctx = cc(cdpy, vi, NULL, 1);
                        XID win = pWin(cdpy, pRoot(cdpy, scr), 0, 0, 16, 16, 0, 0, 0);
                        if (ctx && win && mc(cdpy, win, ctx)) {
                            const char *v;
                            if ((v = (const char *)gs(0x1F00))) fprintf(out, "vendor=%s\n", v);
                            if ((v = (const char *)gs(0x1F01))) fprintf(out, "renderer=%s\n", v);
                            if ((v = (const char *)gs(0x1F02))) fprintf(out, "version=%s\n", v);
                            if ((v = (const char *)gs(0x8B8C))) fprintf(out, "glsl=%s\n", v);
                            mc(cdpy, 0, NULL);
                        }
                        if (ctx) dc(cdpy, ctx);
                        if (win) pDel(cdpy, win);
                    }
                }
                fclose(out);
                _exit(0);
            } else if (pid > 0) {
                close(pfds[1]);
                char pbuf[2048];
                ssize_t n = read(pfds[0], pbuf, sizeof(pbuf) - 1);
                if (n < 0) n = 0;
                pbuf[n] = '\0';
                close(pfds[0]);
                int status = 0;
                waitpid(pid, &status, 0);
                if (WIFEXITED(status) && WEXITSTATUS(status) == 0) {
                    jw_str(jw, "probe_status", "ok");
                    char *save = NULL;
                    for (char *ln = strtok_r(pbuf, "\n", &save); ln; ln = strtok_r(NULL, "\n", &save)) {
                        if (strncmp(ln, "glx=", 4) == 0) jw_str(jw, "glx_version", ln + 4);
                        else if (strncmp(ln, "vendor=", 7) == 0) jw_str(jw, "vendor", ln + 7);
                        else if (strncmp(ln, "renderer=", 9) == 0) jw_str(jw, "renderer", ln + 9);
                        else if (strncmp(ln, "version=", 8) == 0) jw_str(jw, "version", ln + 8);
                        else if (strncmp(ln, "glsl=", 5) == 0) jw_str(jw, "glsl_version", ln + 5);
                    }
                } else if (WIFSIGNALED(status)) {
                    jw_str(jw, "probe_status", "crashed");
                    jw_i64(jw, "signal", WTERMSIG(status));
                } else {
                    jw_str(jw, "probe_status", "failed");
                    jw_i64(jw, "exit_code", WEXITSTATUS(status));
                }
            } else {
                close(pfds[0]);
                close(pfds[1]);
                jw_str(jw, "probe_status", "fork_error");
            }
        } else {
            jw_str(jw, "probe_status", "pipe_error");
        }
    } else {
        jw_str(jw, "status", dpy ? "libgl_missing" : "skipped_no_x11_display");
    }
    if (lgl) dlclose(lgl);
    jw_obj_end(jw);

    if (dpy && lx11) {
        PFN_XCloseDisplay pClose = (PFN_XCloseDisplay)dlsym(lx11, "XCloseDisplay");
        if (pClose) pClose(dpy);
    }
    if (lx11) dlclose(lx11);
}

/* -------------------------------------------------------------------------- */
/* 6. Vulkan (via dlopen, self-contained Vulkan 1.x ABI structs)              */
/* -------------------------------------------------------------------------- */

typedef int32_t VkResult;
typedef uint32_t VkFlags;
typedef uint32_t VkBool32;
typedef uint64_t VkDeviceSize;
typedef void *VkInstance;
typedef void *VkPhysicalDevice;

#define VK_MAKE_VER(maj, min, pat) ((((uint32_t)(maj)) << 22) | (((uint32_t)(min)) << 12) | (uint32_t)(pat))
#define VK_VER_MAJ(v) (((uint32_t)(v)) >> 22)
#define VK_VER_MIN(v) ((((uint32_t)(v)) >> 12) & 0x3ffu)
#define VK_VER_PAT(v) ((uint32_t)(v) & 0xfffu)

typedef struct {
    int32_t sType;
    const void *pNext;
    const char *pApplicationName;
    uint32_t applicationVersion;
    const char *pEngineName;
    uint32_t engineVersion;
    uint32_t apiVersion;
} GptVkAppInfo;

typedef struct {
    int32_t sType;
    const void *pNext;
    VkFlags flags;
    const GptVkAppInfo *pApplicationInfo;
    uint32_t enabledLayerCount;
    const char *const *ppEnabledLayerNames;
    uint32_t enabledExtensionCount;
    const char *const *ppEnabledExtensionNames;
} GptVkInstCreateInfo;

typedef struct {
    uint32_t apiVersion;
    uint32_t driverVersion;
    uint32_t vendorID;
    uint32_t deviceID;
    int32_t deviceType;
    char deviceName[256];
    uint8_t pipelineCacheUUID[16];
    uint8_t limits[504];
    uint8_t sparseProperties[20];
} GptVkPhysDevProps;

typedef struct {
    int32_t sType;
    void *pNext;
    GptVkPhysDevProps properties;
} GptVkPhysDevProps2;

typedef struct {
    int32_t sType;
    void *pNext;
    int32_t driverID;
    char driverName[256];
    char driverInfo[256];
    uint8_t conformanceVersion[4];
} GptVkDriverProps;

typedef struct {
    char extensionName[256];
    uint32_t specVersion;
} GptVkExtProps;

typedef struct {
    VkFlags propertyFlags;
    uint32_t heapIndex;
} GptVkMemType;

typedef struct {
    VkDeviceSize size;
    VkFlags flags;
} GptVkMemHeap;

typedef struct {
    uint32_t memoryTypeCount;
    GptVkMemType memoryTypes[32];
    uint32_t memoryHeapCount;
    GptVkMemHeap memoryHeaps[16];
} GptVkMemProps;

typedef struct {
    int32_t sType;
    void *pNext;
    GptVkMemProps memoryProperties;
} GptVkMemProps2;

typedef struct {
    int32_t sType;
    void *pNext;
    VkDeviceSize heapBudget[16];
    VkDeviceSize heapUsage[16];
} GptVkMemBudgetProps;

typedef struct {
    VkBool32 features[55];
} GptVkPhysDevFeatures;

typedef struct {
    VkFlags queueFlags;
    uint32_t queueCount;
    uint32_t timestampValidBits;
    uint32_t minImageTransferGranularity[3];
} GptVkQueueFamilyProps;

static const char *vk_dev_type_str(int32_t t) {
    switch (t) {
        case 1: return "integrated_gpu";
        case 2: return "discrete_gpu";
        case 3: return "virtual_gpu";
        case 4: return "cpu";
        default: return "other";
    }
}

static bool has_ext(const GptVkExtProps *exts, uint32_t count, const char *name) {
    for (uint32_t i = 0; i < count; i++) {
        if (strcmp(exts[i].extensionName, name) == 0) return true;
    }
    return false;
}

static void collect_vulkan(JsonWriter *jw) {
    jw_obj_begin_key(jw, "vulkan");
    void *lvk = dlopen("libvulkan.so.1", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "loader_loadable", lvk != NULL);
    if (!lvk) {
        jw_obj_end(jw);
        return;
    }

    typedef VkResult (*PFN_vkCreateInstance)(const GptVkInstCreateInfo *, const void *, VkInstance *);
    typedef void (*PFN_vkDestroyInstance)(VkInstance, const void *);
    typedef VkResult (*PFN_vkEnumerateInstanceVersion)(uint32_t *);
    typedef VkResult (*PFN_vkEnumeratePhysicalDevices)(VkInstance, uint32_t *, VkPhysicalDevice *);
    typedef void (*PFN_vkGetPhysicalDeviceProperties)(VkPhysicalDevice, GptVkPhysDevProps *);
    typedef void (*PFN_vkGetPhysicalDeviceProperties2)(VkPhysicalDevice, GptVkPhysDevProps2 *);
    typedef void (*PFN_vkGetPhysicalDeviceFeatures)(VkPhysicalDevice, GptVkPhysDevFeatures *);
    typedef void (*PFN_vkGetPhysicalDeviceMemoryProperties)(VkPhysicalDevice, GptVkMemProps *);
    typedef void (*PFN_vkGetPhysicalDeviceMemoryProperties2)(VkPhysicalDevice, GptVkMemProps2 *);
    typedef VkResult (*PFN_vkEnumerateDeviceExtensionProperties)(VkPhysicalDevice, const char *, uint32_t *, GptVkExtProps *);
    typedef void (*PFN_vkGetPhysicalDeviceQueueFamilyProperties)(VkPhysicalDevice, uint32_t *, GptVkQueueFamilyProps *);
    typedef void *(*PFN_vkGetInstanceProcAddr)(VkInstance, const char *);

    PFN_vkGetInstanceProcAddr gipa = (PFN_vkGetInstanceProcAddr)dlsym(lvk, "vkGetInstanceProcAddr");
    PFN_vkCreateInstance pCreateInst = (PFN_vkCreateInstance)dlsym(lvk, "vkCreateInstance");
    PFN_vkEnumerateInstanceVersion pEnumVer = gipa ? (PFN_vkEnumerateInstanceVersion)gipa(NULL, "vkEnumerateInstanceVersion") : NULL;

    uint32_t inst_ver = VK_MAKE_VER(1, 0, 0);
    if (pEnumVer) pEnumVer(&inst_ver);
    char vbuf[64];
    snprintf(vbuf, sizeof(vbuf), "%u.%u.%u", VK_VER_MAJ(inst_ver), VK_VER_MIN(inst_ver), VK_VER_PAT(inst_ver));
    jw_str(jw, "instance_api_version", vbuf);

    if (!pCreateInst) {
        jw_str(jw, "error", "vkCreateInstance symbol missing");
        dlclose(lvk);
        jw_obj_end(jw);
        return;
    }

    GptVkAppInfo app = { 0 };
    app.sType = 0; /* VK_STRUCTURE_TYPE_APPLICATION_INFO */
    app.pApplicationName = "gameplay-diag";
    app.apiVersion = inst_ver >= VK_MAKE_VER(1, 1, 0) ? VK_MAKE_VER(1, 1, 0) : VK_MAKE_VER(1, 0, 0);

    GptVkInstCreateInfo ici = { 0 };
    ici.sType = 1; /* VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO */
    ici.pApplicationInfo = &app;

    VkInstance inst = NULL;
    VkResult rc = pCreateInst(&ici, NULL, &inst);
    jw_i64(jw, "create_instance_result", rc);
    if (rc != 0 || !inst) {
        dlclose(lvk);
        jw_obj_end(jw);
        return;
    }

    PFN_vkDestroyInstance pDestroyInst = (PFN_vkDestroyInstance)gipa(inst, "vkDestroyInstance");
    PFN_vkEnumeratePhysicalDevices pEnumDevs = (PFN_vkEnumeratePhysicalDevices)gipa(inst, "vkEnumeratePhysicalDevices");
    PFN_vkGetPhysicalDeviceProperties pGetProps = (PFN_vkGetPhysicalDeviceProperties)gipa(inst, "vkGetPhysicalDeviceProperties");
    PFN_vkGetPhysicalDeviceProperties2 pGetProps2 = (PFN_vkGetPhysicalDeviceProperties2)gipa(inst, "vkGetPhysicalDeviceProperties2");
    PFN_vkGetPhysicalDeviceFeatures pGetFeats = (PFN_vkGetPhysicalDeviceFeatures)gipa(inst, "vkGetPhysicalDeviceFeatures");
    PFN_vkGetPhysicalDeviceMemoryProperties pGetMem = (PFN_vkGetPhysicalDeviceMemoryProperties)gipa(inst, "vkGetPhysicalDeviceMemoryProperties");
    PFN_vkGetPhysicalDeviceMemoryProperties2 pGetMem2 = (PFN_vkGetPhysicalDeviceMemoryProperties2)gipa(inst, "vkGetPhysicalDeviceMemoryProperties2");
    PFN_vkEnumerateDeviceExtensionProperties pEnumExts = (PFN_vkEnumerateDeviceExtensionProperties)gipa(inst, "vkEnumerateDeviceExtensionProperties");
    PFN_vkGetPhysicalDeviceQueueFamilyProperties pGetQ = (PFN_vkGetPhysicalDeviceQueueFamilyProperties)gipa(inst, "vkGetPhysicalDeviceQueueFamilyProperties");

    uint32_t dev_count = 0;
    if (pEnumDevs) pEnumDevs(inst, &dev_count, NULL);
    jw_u64(jw, "physical_device_count", dev_count);

    jw_arr_begin_key(jw, "physical_devices");
    if (dev_count > 0 && pEnumDevs) {
        VkPhysicalDevice *devs = calloc(dev_count, sizeof(VkPhysicalDevice));
        if (devs && pEnumDevs(inst, &dev_count, devs) == 0) {
            for (uint32_t i = 0; i < dev_count; i++) {
                jw_arr_obj_begin(jw);

                uint32_t ext_count = 0;
                GptVkExtProps *exts = NULL;
                if (pEnumExts && pEnumExts(devs[i], NULL, &ext_count, NULL) == 0 && ext_count > 0) {
                    exts = calloc(ext_count, sizeof(GptVkExtProps));
                    if (exts) pEnumExts(devs[i], NULL, &ext_count, exts);
                }

                GptVkPhysDevProps props;
                memset(&props, 0, sizeof(props));
                GptVkDriverProps dprops;
                memset(&dprops, 0, sizeof(dprops));
                bool has_dprops = exts && has_ext(exts, ext_count, "VK_KHR_driver_properties") && pGetProps2;
                if (has_dprops) {
                    dprops.sType = 1000196000; /* VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_DRIVER_PROPERTIES */
                    GptVkPhysDevProps2 p2;
                    memset(&p2, 0, sizeof(p2));
                    p2.sType = 1000059001; /* VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2 */
                    p2.pNext = &dprops;
                    pGetProps2(devs[i], &p2);
                    props = p2.properties;
                } else if (pGetProps) {
                    pGetProps(devs[i], &props);
                }

                jw_str(jw, "name", props.deviceName);
                jw_str(jw, "device_type", vk_dev_type_str(props.deviceType));
                char idbuf[32];
                snprintf(idbuf, sizeof(idbuf), "0x%04x", props.vendorID);
                jw_str(jw, "vendor_id", idbuf);
                snprintf(idbuf, sizeof(idbuf), "0x%04x", props.deviceID);
                jw_str(jw, "device_id", idbuf);
                snprintf(vbuf, sizeof(vbuf), "%u.%u.%u", VK_VER_MAJ(props.apiVersion), VK_VER_MIN(props.apiVersion), VK_VER_PAT(props.apiVersion));
                jw_str(jw, "api_version", vbuf);
                jw_u64(jw, "driver_version_raw", props.driverVersion);
                bool is_sw = (props.deviceType == 4) || (strstr(props.deviceName, "llvmpipe") != NULL) ||
                             (strstr(props.deviceName, "SwiftShader") != NULL);
                jw_bool(jw, "is_software_renderer", is_sw);
                jw_bool(jw, "is_amd", props.vendorID == 0x1002);

                if (has_dprops) {
                    jw_obj_begin_key(jw, "driver");
                    jw_i64(jw, "driver_id", dprops.driverID);
                    jw_str(jw, "driver_name", dprops.driverName);
                    jw_str(jw, "driver_info", dprops.driverInfo);
                    char cbuf[32];
                    snprintf(cbuf, sizeof(cbuf), "%u.%u.%u.%u",
                             dprops.conformanceVersion[0], dprops.conformanceVersion[1],
                             dprops.conformanceVersion[2], dprops.conformanceVersion[3]);
                    jw_str(jw, "conformance_version", cbuf);
                    jw_obj_end(jw);
                }

                /* Key DXVK / VKD3D extensions */
                jw_u64(jw, "extension_count", ext_count);
                static const char *key_exts[] = {
                    "VK_KHR_swapchain",
                    "VK_KHR_dynamic_rendering",
                    "VK_KHR_timeline_semaphore",
                    "VK_KHR_synchronization2",
                    "VK_KHR_maintenance5",
                    "VK_KHR_pipeline_library",
                    "VK_EXT_graphics_pipeline_library",
                    "VK_EXT_descriptor_buffer",
                    "VK_EXT_descriptor_heap",
                    "VK_EXT_memory_budget",
                    "VK_EXT_robustness2",
                    "VK_EXT_transform_feedback",
                    "VK_EXT_extended_dynamic_state3",
                    "VK_EXT_custom_border_color",
                    "VK_EXT_shader_module_identifier",
                    "VK_KHR_external_memory_fd",
                    NULL
                };
                jw_obj_begin_key(jw, "key_extensions");
                for (int k = 0; key_exts[k]; k++) {
                    jw_bool(jw, key_exts[k], exts ? has_ext(exts, ext_count, key_exts[k]) : false);
                }
                jw_obj_end(jw);

                /* Key Vulkan 1.0 features (indices per VkPhysicalDeviceFeatures) */
                if (pGetFeats) {
                    GptVkPhysDevFeatures f;
                    memset(&f, 0, sizeof(f));
                    pGetFeats(devs[i], &f);
                    jw_obj_begin_key(jw, "key_features");
                    jw_bool(jw, "robustBufferAccess", f.features[0]);
                    jw_bool(jw, "fullDrawIndexUint32", f.features[1]);
                    jw_bool(jw, "imageCubeArray", f.features[2]);
                    jw_bool(jw, "independentBlend", f.features[3]);
                    jw_bool(jw, "geometryShader", f.features[4]);
                    jw_bool(jw, "tessellationShader", f.features[5]);
                    jw_bool(jw, "dualSrcBlend", f.features[7]);
                    jw_bool(jw, "multiDrawIndirect", f.features[9]);
                    jw_bool(jw, "depthClamp", f.features[11]);
                    jw_bool(jw, "multiViewport", f.features[18]);
                    jw_bool(jw, "samplerAnisotropy", f.features[19]);
                    jw_bool(jw, "textureCompressionBC", f.features[22]);
                    jw_bool(jw, "shaderFloat64", f.features[39]);
                    jw_bool(jw, "shaderInt64", f.features[40]);
                    jw_obj_end(jw);
                }

                /* Memory heaps + optional budget */
                GptVkMemProps mprops;
                memset(&mprops, 0, sizeof(mprops));
                GptVkMemBudgetProps mbudget;
                memset(&mbudget, 0, sizeof(mbudget));
                bool has_budget = exts && has_ext(exts, ext_count, "VK_EXT_memory_budget") && pGetMem2;
                if (has_budget) {
                    mbudget.sType = 1000237000; /* VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_BUDGET_PROPERTIES_EXT */
                    GptVkMemProps2 m2;
                    memset(&m2, 0, sizeof(m2));
                    m2.sType = 1000059006; /* VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_MEMORY_PROPERTIES_2 */
                    m2.pNext = &mbudget;
                    pGetMem2(devs[i], &m2);
                    mprops = m2.memoryProperties;
                } else if (pGetMem) {
                    pGetMem(devs[i], &mprops);
                }

                jw_arr_begin_key(jw, "memory_heaps");
                for (uint32_t h = 0; h < mprops.memoryHeapCount && h < 16; h++) {
                    jw_arr_obj_begin(jw);
                    jw_u64(jw, "index", h);
                    jw_u64(jw, "size_bytes", mprops.memoryHeaps[h].size);
                    jw_f64(jw, "size_mib", (double)mprops.memoryHeaps[h].size / (1024.0 * 1024.0));
                    jw_bool(jw, "device_local", (mprops.memoryHeaps[h].flags & 1u) != 0);
                    if (has_budget) {
                        jw_u64(jw, "budget_bytes", mbudget.heapBudget[h]);
                        jw_u64(jw, "usage_bytes", mbudget.heapUsage[h]);
                    }
                    jw_obj_end(jw);
                }
                jw_arr_end(jw);

                /* Queue families */
                uint32_t qcount = 0;
                if (pGetQ) pGetQ(devs[i], &qcount, NULL);
                jw_arr_begin_key(jw, "queue_families");
                if (qcount > 0 && pGetQ) {
                    GptVkQueueFamilyProps *qs = calloc(qcount, sizeof(GptVkQueueFamilyProps));
                    if (qs) {
                        pGetQ(devs[i], &qcount, qs);
                        for (uint32_t q = 0; q < qcount; q++) {
                            jw_arr_obj_begin(jw);
                            jw_u64(jw, "index", q);
                            jw_u64(jw, "count", qs[q].queueCount);
                            jw_bool(jw, "graphics", (qs[q].queueFlags & 1u) != 0);
                            jw_bool(jw, "compute", (qs[q].queueFlags & 2u) != 0);
                            jw_bool(jw, "transfer", (qs[q].queueFlags & 4u) != 0);
                            jw_obj_end(jw);
                        }
                        free(qs);
                    }
                }
                jw_arr_end(jw);

                free(exts);
                jw_obj_end(jw);
            }
        }
        free(devs);
    }
    jw_arr_end(jw);

    if (pDestroyInst) pDestroyInst(inst, NULL);
    dlclose(lvk);
    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 7. Wine Environment & DLL Completeness                                     */
/* -------------------------------------------------------------------------- */

static bool check_wine_dll(const char *root, const char *subdir, const char *name) {
    char p[512];
    snprintf(p, sizeof(p), "%s/%s/%s", root, subdir, name);
    return path_exists(p);
}

static void collect_wine(JsonWriter *jw) {
    jw_obj_begin_key(jw, "wine");
    char wine_bin[512] = "", wine64_bin[512] = "", ver[256] = "";
    bool has_wine = find_in_path("wine", wine_bin, sizeof(wine_bin));
    bool has_wine64 = find_in_path("wine64", wine64_bin, sizeof(wine64_bin));
    jw_str(jw, "wine_bin", has_wine ? wine_bin : NULL);
    jw_str(jw, "wine64_bin", has_wine64 ? wine64_bin : NULL);

    if (has_wine64) {
        char cmd[600];
        snprintf(cmd, sizeof(cmd), "'%s' --version 2>/dev/null", wine64_bin);
        run_cmd_capture(cmd, ver, sizeof(ver));
    } else if (has_wine) {
        char cmd[600];
        snprintf(cmd, sizeof(cmd), "'%s' --version 2>/dev/null", wine_bin);
        run_cmd_capture(cmd, ver, sizeof(ver));
    }
    jw_str(jw, "version", ver[0] ? ver : NULL);

    static const char *wine_roots[] = {
        "/usr/lib/wine",
        "/usr/lib/x86_64-linux-gnu/wine",
        "/usr/lib64/wine",
        "/usr/local/lib/wine",
        NULL
    };
    const char *root = NULL;
    for (int i = 0; wine_roots[i]; i++) {
        if (path_exists(wine_roots[i])) { root = wine_roots[i]; break; }
    }
    jw_str(jw, "lib_root", root);

    static const char *subdirs[] = { "x86_64-unix", "x86_64-windows", "i386-unix", "i386-windows", NULL };
    jw_obj_begin_key(jw, "arch_dirs");
    for (int i = 0; subdirs[i]; i++) {
        if (root) {
            char p[512];
            snprintf(p, sizeof(p), "%s/%s", root, subdirs[i]);
            jw_bool(jw, subdirs[i], path_exists(p));
        } else {
            jw_bool(jw, subdirs[i], false);
        }
    }
    jw_obj_end(jw);

    static const char *key_win64[] = {
        "ntdll.dll", "kernel32.dll", "winevulkan.dll", "wined3d.dll",
        "d3d11.dll", "dxgi.dll", "d3d9.dll", "winebus.sys",
        "xinput1_3.dll", "xinput1_4.dll", "winealsa.drv", "winepulse.drv",
        "winegstreamer.dll", "wow64.dll", "wow64cpu.dll", "wow64win.dll", NULL
    };
    static const char *key_unix64[] = {
        "ntdll.so", "winevulkan.so", "winealsa.so", "winepulse.so",
        "winebus.so", "winegstreamer.so", NULL
    };
    jw_obj_begin_key(jw, "dlls_x86_64_windows");
    for (int i = 0; key_win64[i]; i++)
        jw_bool(jw, key_win64[i], root ? check_wine_dll(root, "x86_64-windows", key_win64[i]) : false);
    jw_obj_end(jw);

    jw_obj_begin_key(jw, "libs_x86_64_unix");
    for (int i = 0; key_unix64[i]; i++)
        jw_bool(jw, key_unix64[i], root ? check_wine_dll(root, "x86_64-unix", key_unix64[i]) : false);
    jw_obj_end(jw);

    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 8. Audio (ALSA + PipeWire + GStreamer)                                     */
/* -------------------------------------------------------------------------- */

static void collect_audio(JsonWriter *jw) {
    jw_obj_begin_key(jw, "audio");
    void *lalsa = dlopen("libasound.so.2", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libasound_loadable", lalsa != NULL);
    if (lalsa) dlclose(lalsa);

    jw_arr_begin_key(jw, "alsa_cards");
    FILE *fp = fopen("/proc/asound/cards", "r");
    if (fp) {
        char line[256];
        while (fgets(line, sizeof(line), fp)) {
            trim_ws(line);
            if (line[0]) jw_arr_str(jw, line);
        }
        fclose(fp);
    }
    jw_arr_end(jw);

    jw_bool(jw, "pipewire_runtime_dir", path_exists("/var/run/pipewire") || path_exists("/run/pipewire"));
    char tmp[512];
    jw_bool(jw, "pw_cli_present", find_in_path("pw-cli", tmp, sizeof(tmp)));
    jw_bool(jw, "audioctl_present", find_in_path("audioctl", tmp, sizeof(tmp)));

    void *lgst = dlopen("libgstreamer-1.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libgstreamer_loadable", lgst != NULL);
    if (lgst) {
        typedef void (*PFN_gst_version)(unsigned int *, unsigned int *, unsigned int *, unsigned int *);
        PFN_gst_version gv = (PFN_gst_version)dlsym(lgst, "gst_version");
        if (gv) {
            unsigned int maj = 0, min = 0, mic = 0, nano = 0;
            gv(&maj, &min, &mic, &nano);
            char vbuf[64];
            snprintf(vbuf, sizeof(vbuf), "%u.%u.%u.%u", maj, min, mic, nano);
            jw_str(jw, "gstreamer_version", vbuf);
        }
        dlclose(lgst);
    }
    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 9. SDL2 & Gamepad Input (non-intrusive)                                    */
/* -------------------------------------------------------------------------- */

static void collect_input_sdl2(JsonWriter *jw) {
    jw_obj_begin_key(jw, "input");
    int js_count = 0, ev_count = 0;
    DIR *d = opendir("/dev/input");
    if (d) {
        struct dirent *e;
        while ((e = readdir(d))) {
            if (strncmp(e->d_name, "js", 2) == 0) js_count++;
            else if (strncmp(e->d_name, "event", 5) == 0) ev_count++;
        }
        closedir(d);
    }
    jw_i64(jw, "dev_input_js_count", js_count);
    jw_i64(jw, "dev_input_event_count", ev_count);

    void *lsdl = dlopen("libSDL2-2.0.so.0", RTLD_LAZY | RTLD_LOCAL);
    jw_bool(jw, "libsdl2_loadable", lsdl != NULL);
    if (lsdl) {
        typedef struct { uint8_t major, minor, patch; } SDLVer;
        typedef void (*PFN_SDL_GetVersion)(SDLVer *);
        typedef int (*PFN_SDL_Init)(uint32_t);
        typedef void (*PFN_SDL_Quit)(void);
        typedef int (*PFN_SDL_NumJoysticks)(void);

        PFN_SDL_GetVersion gv = (PFN_SDL_GetVersion)dlsym(lsdl, "SDL_GetVersion");
        if (gv) {
            SDLVer v = { 0, 0, 0 };
            gv(&v);
            char vbuf[32];
            snprintf(vbuf, sizeof(vbuf), "%u.%u.%u", v.major, v.minor, v.patch);
            jw_str(jw, "sdl2_version", vbuf);
        }
        PFN_SDL_Init init = (PFN_SDL_Init)dlsym(lsdl, "SDL_Init");
        PFN_SDL_NumJoysticks nj = (PFN_SDL_NumJoysticks)dlsym(lsdl, "SDL_NumJoysticks");
        PFN_SDL_Quit quit = (PFN_SDL_Quit)dlsym(lsdl, "SDL_Quit");
        if (init && nj && quit && init(0x00000200u /*SDL_INIT_JOYSTICK*/ | 0x00002000u /*SDL_INIT_GAMECONTROLLER*/) == 0) {
            jw_i64(jw, "sdl2_num_joysticks", nj());
            quit();
        } else {
            jw_null(jw, "sdl2_num_joysticks");
        }
        dlclose(lsdl);
    }
    jw_obj_end(jw);
}

/* -------------------------------------------------------------------------- */
/* 10. Storage                                                                */
/* -------------------------------------------------------------------------- */

static void collect_storage(JsonWriter *jw) {
    static const char *paths[] = {
        "/", "/tmp", "/var", "/opt/games", "/opt/games/usr", "/mnt/steam", NULL
    };
    jw_arr_begin_key(jw, "storage");
    for (int i = 0; paths[i]; i++) {
        struct statvfs st;
        jw_arr_obj_begin(jw);
        jw_str(jw, "path", paths[i]);
        if (path_exists(paths[i]) && statvfs(paths[i], &st) == 0) {
            uint64_t total = (uint64_t)st.f_blocks * (uint64_t)st.f_frsize;
            uint64_t avail = (uint64_t)st.f_bavail * (uint64_t)st.f_frsize;
            jw_bool(jw, "exists", true);
            jw_bool(jw, "read_only", (st.f_flag & ST_RDONLY) != 0);
            jw_u64(jw, "total_bytes", total);
            jw_f64(jw, "total_gib", (double)total / (1024.0 * 1024.0 * 1024.0));
            jw_u64(jw, "available_bytes", avail);
            jw_f64(jw, "available_gib", (double)avail / (1024.0 * 1024.0 * 1024.0));
        } else {
            jw_bool(jw, "exists", false);
        }
        jw_obj_end(jw);
    }
    jw_arr_end(jw);
}

/* -------------------------------------------------------------------------- */
/* Main                                                                       */
/* -------------------------------------------------------------------------- */

static void usage(const char *prog) {
    fprintf(stderr,
            "Usage: %s [--output FILE] [--probe-int80]\n"
            "  Read-only x86_64 compatibility diagnostic tool for GamePlay-Tesla.\n"
            "  Does not collect account names, tokens, VINs, or personal data.\n",
            prog);
}

int main(int argc, char **argv) {
    const char *out_path = NULL;
    bool probe_int80 = false;

    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "--output") == 0 && i + 1 < argc) {
            out_path = argv[++i];
        } else if (strcmp(argv[i], "--probe-int80") == 0) {
            probe_int80 = true;
        } else if (strcmp(argv[i], "--help") == 0 || strcmp(argv[i], "-h") == 0) {
            usage(argv[0]);
            return 0;
        } else {
            usage(argv[0]);
            return 2;
        }
    }

    FILE *fp = stdout;
    if (out_path) {
        fp = fopen(out_path, "w");
        if (!fp) {
            fprintf(stderr, "Failed to open output file %s: %s\n", out_path, strerror(errno));
            return 1;
        }
    }

    time_t now = time(NULL);
    struct tm tm_utc;
    gmtime_r(&now, &tm_utc);
    char ts[64];
    strftime(ts, sizeof(ts), "%Y-%m-%dT%H:%M:%SZ", &tm_utc);

    JsonWriter jw;
    jw_init(&jw, fp);
    jw_obj_begin(&jw);
    jw_str(&jw, "schema", "gameplay-tesla.diag.v1");
    jw_str(&jw, "tool_version", DIAG_VERSION);
    jw_str(&jw, "timestamp_utc", ts);
    jw_bool(&jw, "read_only_mode", true);
    jw_i64(&jw, "uid", (int64_t)getuid());
    jw_i64(&jw, "euid", (int64_t)geteuid());

    collect_cpu(&jw);
    collect_memory(&jw);
    collect_kernel(&jw, probe_int80);
    collect_libraries(&jw);
    collect_x11_and_gl(&jw);
    collect_vulkan(&jw);
    collect_wine(&jw);
    collect_audio(&jw);
    collect_input_sdl2(&jw);
    collect_storage(&jw);

    jw_obj_end(&jw);
    fputc('\n', fp);

    if (out_path) fclose(fp);
    return 0;
}
