#define _POSIX_C_SOURCE 200809L
#include "../src/launcher/gameplay_perf.h"

#define CHECK(x) do { if (!(x)) { fprintf(stderr, "failed: %s\n", #x); return 1; } } while (0)

int main(void) {
    int w, h;
    gpt_render_mode(GPT_QUALITY_SMOOTH, 1920, 1040, &w, &h);
    CHECK(w == 1152 && h == 624);
    gpt_render_mode(GPT_QUALITY_BALANCED, 1920, 1040, &w, &h);
    CHECK(w == 1280 && h == 694);
    gpt_render_mode(GPT_QUALITY_SHARP, 1920, 1200, &w, &h);
    CHECK(w == 1440 && h == 900);
    gpt_render_mode(GPT_QUALITY_NATIVE, 1920, 1200, &w, &h);
    CHECK(w == 1920 && h == 1200);
    gpt_render_mode(GPT_QUALITY_NATIVE, 1920, 1040, &w, &h);
    CHECK(w == 1920 && h == 1040);
    CHECK(gpt_dxvk_buffer("info:    Buffer size:     1180x972\r\ninfo:    Buffer size:     1440x900\n"
                          "info:    Buffer size:     1920x1200", &w, &h));
    CHECK(w == 1440 && h == 900);
    CHECK(!gpt_dxvk_buffer("info: Buffer size: 0x0\ninfo: Buffer size: 99999x900\n"
                           "info: Buffer size: 1280x800bad\ninfo: Buffer size: 1440x\n", &w, &h));

    gpt_cpu_sample_t prev, cur;
    CHECK(gpt_parse_cpu("cpu  20 5 20 35 10 5 5 0 3 5\n", &prev));
    CHECK(gpt_parse_cpu("cpu  60 5 30 75 20 5 5 0 9 5\n", &cur));
    CHECK(gpt_cpu_load(prev, cur) == 50);
    CHECK(gpt_cpu_load(cur, prev) == -1);
    CHECK(!gpt_parse_cpu("cpu0 20 5 20 35 10\n", &prev));
    CHECK(!gpt_parse_cpu("cpu \n", &prev));
    CHECK(gpt_stats_fps("fps=30\nfocus=steam\nfps=59.75\nfps=93") == 59.75);
    CHECK(gpt_stats_fps("fps=\nfps=abc\nfps=nan\nfps=-2\nfps=5000\n") < 0);
    CHECK(gpt_stats_fps("fps=25.5\r\nfps=33junk\n") == 25.5);
    return 0;
}
