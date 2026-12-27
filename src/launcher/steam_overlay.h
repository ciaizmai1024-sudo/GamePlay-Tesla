#pragma once
#include <stdio.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

// The D3D overlay is drawn inside the game, so X input focus alone cannot
// distinguish it. Steam rotates this renderer log for each game launch.
typedef struct {
    ino_t inode;
    off_t offset;
    int visible;
} gpt_overlay_t;

static inline int gpt_overlay_visible(gpt_overlay_t *state, const char *path) {
    FILE *fp = fopen(path, "r");
    if (!fp) return 0;
    struct stat st;
    if (fstat(fileno(fp), &st) || !S_ISREG(st.st_mode)) {
        fclose(fp);
        return 0;
    }
    if (state->inode != st.st_ino || state->offset > st.st_size) {
        state->inode = st.st_ino;
        state->offset = 0;
        state->visible = 0;
    }
    if (fseeko(fp, state->offset, SEEK_SET) == 0) {
        char line[1024];
        while (fgets(line, sizeof(line), fp)) {
            if (!strchr(line, '\n') && feof(fp)) break; // wait for the rest of this record
            if (strstr(line, " - Showing overlay and saving cursor")) state->visible = 1;
            if (strstr(line, " - Hiding overlay and restoring cursor")) state->visible = 0;
            state->offset = ftello(fp);
        }
    }
    fclose(fp);
    return state->visible;
}
