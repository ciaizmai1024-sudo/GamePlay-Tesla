#pragma once
#include <ctype.h>
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

// Keep the aspect ratio of the actual fullscreen viewport (older plugins
// expose 1920x1040; newer ones can expose 1920x1200). Side panel is unchanged.
typedef enum { GPT_QUALITY_SMOOTH, GPT_QUALITY_BALANCED, GPT_QUALITY_SHARP,
               GPT_QUALITY_NATIVE, GPT_QUALITY_COUNT } gpt_quality_t;
static inline void gpt_render_mode(gpt_quality_t quality, int w, int h, int *rw, int *rh) {
    const int widths[] = {1152, 1280, 1440};
    if (quality == GPT_QUALITY_NATIVE) { *rw = w; *rh = h; return; }
    *rw = widths[quality];
    *rh = ((h * *rw + w) / (2 * w)) * 2; // even pixel height
}

// DXVK reports the presentation backbuffer, not the engine's internal scale.
// Ignore truncated lines, including the final write still in progress.
static inline int gpt_dxvk_buffer(const char *text, int *w, int *h) {
    int found = 0;
    for (const char *e; (e = strchr(text, '\n')); text = e + 1) {
        int x, y, used = 0;
        if (e - text < 20 || e - text > 100 || strncmp(text, "info:", 5)) continue;
        char line[101];
        memcpy(line, text, e - text);
        line[e - text] = 0;
        if (sscanf(line, "info: Buffer size: %5dx%5d %n", &x, &y, &used) != 2 ||
            !used || line[used] || x < 320 || y < 200 || x > 16384 || y > 16384) continue;
        *w = x; *h = y; found = 1;
    }
    return found;
}

typedef struct { uint64_t total, idle; } gpt_cpu_sample_t;
static inline int gpt_parse_cpu(const char *line, gpt_cpu_sample_t *sample) {
    unsigned long long n[8] = {0};
    if (strncmp(line, "cpu ", 4) ||
        sscanf(line + 4, "%llu %llu %llu %llu %llu %llu %llu %llu",
               n, n+1, n+2, n+3, n+4, n+5, n+6, n+7) < 4) return 0;
    sample->total = 0;
    for (int i = 0; i < 8; ++i) sample->total += n[i];
    sample->idle = n[3] + n[4];
    return 1;
}

static inline int gpt_cpu_load(gpt_cpu_sample_t prev, gpt_cpu_sample_t next) {
    if (!prev.total || next.total <= prev.total || next.idle < prev.idle) return -1;
    uint64_t elapsed = next.total - prev.total, idle = next.idle - prev.idle;
    if (idle > elapsed) return -1;
    return (int)(100.0 * (elapsed - idle) / elapsed + 0.5);
}

// Gamescope's -T file samples its composition rate, not the game's internal
// engine FPS. Read only the tail of this append-only log and ignore partial lines.
static inline double gpt_stats_fps(const char *text) {
    double fps = -1;
    for (const char *e; (e = strchr(text, '\n')); text = e + 1) {
        if (e - text < 5 || strncmp(text, "fps=", 4)) continue;
        char *end = NULL;
        double value = strtod(text + 4, &end);
        if (end == text + 4 || end > e) continue;
        while (end < e && isspace((unsigned char)*end)) ++end;
        if (end == e && isfinite(value) && value >= 0 && value <= 1000) fps = value;
    }
    return fps;
}
typedef struct {
    gpt_cpu_sample_t prev_cpu;
    char gpu_dir[256];
    char cpu_temp[256];
    char gpu_temp[256];
} gpt_perf_sources_t;

typedef struct {
    double fps;
    int cpu_pct, gpu_pct, cpu_temp, gpu_temp;
    int64_t ram_used_kib, ram_total_kib, vram_used, vram_total, gtt_used;
} gpt_perf_t;

void gpt_perf_probe(gpt_perf_sources_t *sources);
void gpt_perf_read(gpt_perf_sources_t *sources, const char *stats, gpt_perf_t *perf);
