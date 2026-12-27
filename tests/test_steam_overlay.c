#define _POSIX_C_SOURCE 200809L
#include <stdlib.h>
#include "../src/launcher/steam_overlay.h"
#define CHECK(x) do { if (!(x)) { fprintf(stderr,"failed: %s\n", #x); return 1; } } while (0)
int main(void) {
    gpt_overlay_t state = {0};
    char path[] = "/tmp/gameplay-overlay-XXXXXX";
    int fd = mkstemp(path);
    CHECK(fd >= 0);
    FILE *fp = fdopen(fd, "w");
    CHECK(fp);
    fputs("UTC - Showing overlay and saving cursor show count: 0\r\n", fp);
    fflush(fp);
    CHECK(gpt_overlay_visible(&state, path));
    CHECK(gpt_overlay_visible(&state, path));
    fputs("UTC - Hiding overlay and rest", fp);
    fflush(fp);
    CHECK(gpt_overlay_visible(&state, path));
    fputs("oring cursor show count: 0\n", fp);
    fflush(fp);
    CHECK(!gpt_overlay_visible(&state, path));
    fputs("UTC - Showing overlay and saving cursor show count: 0\n", fp);
    fclose(fp);
    CHECK(gpt_overlay_visible(&state, path));
    CHECK(truncate(path, 0) == 0);
    CHECK(!gpt_overlay_visible(&state, path));
    unlink(path);
    CHECK(!gpt_overlay_visible(&state, path));
    return 0;
}
