#define _GNU_SOURCE
#include <grp.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

/*
 * run_as_tesla — Drop privileges to uid/gid 1111 (tesla) while preserving
 * supplementary groups required for GPU, audio, PipeWire, and gamepads.
 * (Car BusyBox `sudo -u tesla` strips supplementary groups.)
 */
int main(int argc, char **argv) {
    if (argc < 2) {
        fprintf(stderr, "usage: %s <cmd> [args...]\n", argv[0]);
        return 2;
    }
    gid_t groups[] = {1111, 28, 29, 106, 1021}; /* tesla, video, audio, input, pipewire */
    if (setgroups(5, groups) != 0) { perror("setgroups"); return 1; }
    if (setgid(1111) != 0) { perror("setgid"); return 1; }
    if (setuid(1111) != 0) { perror("setuid"); return 1; }
    execvp(argv[1], &argv[1]);
    perror("execvp");
    return 127;
}
