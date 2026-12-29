#define _POSIX_C_SOURCE 200809L
#include "gameplay_perf.h"
#include <glob.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

static int64_t read_value(const char *path) {
    if (!path[0]) return -1;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    long long value;
    int ok = fscanf(f, "%lld", &value) == 1;
    fclose(f);
    return ok ? value : -1;
}

static int64_t read_device(const char *dir, const char *name) {
    char path[320];
    return dir[0] && snprintf(path, sizeof(path), "%s/%s", dir, name) < (int)sizeof(path)
               ? read_value(path) : -1;
}

static void find_temp(const char *pattern, const char *driver, char *out, size_t size) {
    glob_t paths = {0};
    if (!glob(pattern, 0, NULL, &paths)) {
        for (size_t i = 0; i < paths.gl_pathc; ++i) {
            const char *path = paths.gl_pathv[i];
            char name[80];
            FILE *f = fopen(path, "r");
            if (!f) continue;
            int ok = fscanf(f, "%79s", name) == 1;
            fclose(f);
            if (!ok || strcmp(name, driver)) continue;
            int dir_len = (int)(strrchr(path, '/') - path);
            if (snprintf(out, size, "%.*s/temp1_input", dir_len, path) < (int)size &&
                access(out, R_OK) == 0) break;
            out[0] = '\0';
        }
    }
    globfree(&paths);
}

void gpt_perf_probe(gpt_perf_sources_t *s) {
    memset(s, 0, sizeof(*s));
    glob_t paths = {0};
    if (!glob("/sys/class/drm/card[0-9]*/device/gpu_busy_percent", 0, NULL, &paths)) {
        for (size_t i = 0; i < paths.gl_pathc; ++i) {
            const char *path = paths.gl_pathv[i];
            size_t len = (size_t)(strrchr(path, '/') - path);
            if (access(path, R_OK) == 0 && len < sizeof(s->gpu_dir)) {
                memcpy(s->gpu_dir, path, len);
                s->gpu_dir[len] = '\0';
                break;
            }
        }
    }
    globfree(&paths);
    if (s->gpu_dir[0]) {
        char pattern[320];
        snprintf(pattern, sizeof(pattern), "%s/hwmon/hwmon*/name", s->gpu_dir);
        find_temp(pattern, "amdgpu", s->gpu_temp, sizeof(s->gpu_temp));
    }
    find_temp("/sys/class/hwmon/hwmon*/name", "k10temp", s->cpu_temp, sizeof(s->cpu_temp));
    if (!s->cpu_temp[0]) find_temp("/sys/class/hwmon/hwmon*/name", "coretemp", s->cpu_temp, sizeof(s->cpu_temp));
}

static double read_fps(const char *path) {
    if (!path[0]) return -1;
    struct stat st;
    time_t now = time(NULL);
    if (stat(path, &st) || !S_ISREG(st.st_mode) || st.st_size == 0 ||
        now < st.st_mtime || now - st.st_mtime > 20) return -1;
    FILE *f = fopen(path, "r");
    if (!f) return -1;
    char tail[2048];
    size_t n = 0;
    off_t start = st.st_size > (off_t)(sizeof(tail) - 1) ? st.st_size - (sizeof(tail) - 1) : 0;
    if (!fseeko(f, start, SEEK_SET)) n = fread(tail, 1, sizeof(tail) - 1, f);
    fclose(f);
    tail[n] = '\0';
    char *first = start ? strchr(tail, '\n') : NULL;
    return gpt_stats_fps(first ? first + 1 : tail);
}

void gpt_perf_read(gpt_perf_sources_t *s, const char *stats, gpt_perf_t *p) {
    p->fps = read_fps(stats);
    p->cpu_pct = -1;
    char line[256];
    FILE *f = fopen("/proc/stat", "r");
    if (f) {
        gpt_cpu_sample_t sample;
        if (fgets(line, sizeof(line), f) && gpt_parse_cpu(line, &sample)) {
            p->cpu_pct = gpt_cpu_load(s->prev_cpu, sample);
            s->prev_cpu = sample;
        }
        fclose(f);
    }
    p->ram_total_kib = p->ram_used_kib = -1;
    f = fopen("/proc/meminfo", "r");
    if (f) {
        long long total = -1, avail = -1;
        while (fgets(line, sizeof(line), f)) {
            if (sscanf(line, "MemTotal: %lld", &total) == 1) continue;
            if (sscanf(line, "MemAvailable: %lld", &avail) == 1) break;
        }
        fclose(f);
        if (total > 0 && avail >= 0 && avail <= total) {
            p->ram_total_kib = total;
            p->ram_used_kib = total - avail;
        }
    }
    int64_t gpu = read_device(s->gpu_dir, "gpu_busy_percent");
    p->gpu_pct = gpu >= 0 && gpu <= 100 ? (int)gpu : -1;
    p->vram_used = read_device(s->gpu_dir, "mem_info_vram_used");
    p->vram_total = read_device(s->gpu_dir, "mem_info_vram_total");
    p->gtt_used = read_device(s->gpu_dir, "mem_info_gtt_used");
    int64_t c = read_value(s->cpu_temp), g = read_value(s->gpu_temp);
    p->cpu_temp = c >= 0 && c < 200000 ? (int)((c + 500) / 1000) : -1;
    p->gpu_temp = g >= 0 && g < 200000 ? (int)((g + 500) / 1000) : -1;
}
