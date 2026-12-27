// Minimal runtime loader helper (requires root / CAP_SYS_PTRACE).
// Temporarily invokes dlopen(lib_path, RTLD_NOW|RTLD_GLOBAL) and an entry symbol
// in a target process to register the tmpfs GamePlayView app icon, then detaches cleanly.
// Usage: gameplay_ptrace_call PID LIBC_DLOPEN_OFF LIB_PATH SYMBOL_OFF
#define _GNU_SOURCE
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ptrace.h>
#include <sys/types.h>
#include <sys/user.h>
#include <sys/wait.h>
#include <unistd.h>

static void die(const char *msg) {
    perror(msg);
    exit(1);
}

static unsigned long find_lib_base(pid_t pid, const char *needle) {
    char path[64];
    snprintf(path, sizeof(path), "/proc/%d/maps", pid);
    FILE *fp = fopen(path, "r");
    if (!fp) die("fopen maps");
    char line[1024];
    unsigned long base = 0;
    while (fgets(line, sizeof(line), fp)) {
        unsigned long s = 0, e = 0, off = 0;
        char perms[8], dev[32], name[512];
        if (sscanf(line, "%lx-%lx %7s %lx %31s %*s %511[^\n]", &s, &e, perms, &off, dev, name) >= 6) {
            if (strstr(name, needle) && off == 0) {
                base = s;
                break;
            }
        }
    }
    fclose(fp);
    return base;
}

static void mem_write(pid_t tid, unsigned long addr, const void *buf, size_t len) {
    const unsigned char *p = (const unsigned char *)buf;
    while (len > 0) {
        unsigned long a = addr & ~7UL;
        size_t off = addr - a;
        errno = 0;
        long w = ptrace(PTRACE_PEEKDATA, tid, (void *)a, 0);
        if (w == -1 && errno) die("PTRACE_PEEKDATA");
        size_t n = 8 - off;
        if (n > len) n = len;
        memcpy(((unsigned char *)&w) + off, p, n);
        if (ptrace(PTRACE_POKEDATA, tid, (void *)a, (void *)w) < 0) die("PTRACE_POKEDATA");
        addr += n;
        p += n;
        len -= n;
    }
}

static void wait_sigtrap(pid_t tid) {
    int st = 0;
    for (;;) {
        if (waitpid(tid, &st, __WALL) < 0) die("waitpid");
        if (!WIFSTOPPED(st)) {
            fprintf(stderr, "gameplay_ptrace_call: unexpected child status 0x%x\n", st);
            exit(1);
        }
        int sig = WSTOPSIG(st);
        if (sig == SIGTRAP) return;
        if (sig == SIGSEGV || sig == SIGBUS || sig == SIGILL) {
            fprintf(stderr, "gameplay_ptrace_call: fatal signal %d, detaching\n", sig);
            ptrace(PTRACE_DETACH, tid, 0, 0);
            exit(1);
        }
        if (ptrace(PTRACE_CONT, tid, 0, sig == SIGSTOP ? 0 : sig) < 0) die("PTRACE_CONT");
    }
}

static unsigned long remote_call(pid_t tid, const struct user_regs_struct *save,
                                 unsigned long fn, unsigned long a1, unsigned long a2,
                                 unsigned long scratch) {
    errno = 0;
    long orig_word = ptrace(PTRACE_PEEKTEXT, tid, (void *)save->rip, 0);
    if (orig_word == -1 && errno) die("PTRACE_PEEKTEXT");
    long bp_word = (orig_word & ~0xffL) | 0xccL;
    unsigned long ret = save->rip;
    mem_write(tid, scratch, &ret, sizeof(ret));

    struct user_regs_struct r = *save;
    r.rip = fn;
    r.rdi = a1;
    r.rsi = a2;
    r.rdx = 0;
    r.rsp = scratch;
    r.rax = 0;
    r.orig_rax = (unsigned long long)-1;

    if (ptrace(PTRACE_POKETEXT, tid, (void *)save->rip, (void *)bp_word) < 0) die("POKETEXT bp");
    if (ptrace(PTRACE_SETREGS, tid, 0, &r) < 0) die("SETREGS");
    if (ptrace(PTRACE_CONT, tid, 0, 0) < 0) die("CONT");
    wait_sigtrap(tid);

    struct user_regs_struct out;
    if (ptrace(PTRACE_GETREGS, tid, 0, &out) < 0) die("GETREGS");
    if (ptrace(PTRACE_POKETEXT, tid, (void *)save->rip, (void *)orig_word) < 0) die("POKETEXT restore");
    return (unsigned long)out.rax;
}

int main(int argc, char **argv) {
    if (argc < 5 || argc > 6) {
        fprintf(stderr, "Usage: %s PID LIBC_DLOPEN_OFF LIB_PATH SYMBOL_OFF [LIBC_DLERROR_OFF]\n", argv[0]);
        return 2;
    }
    pid_t pid = (pid_t)strtol(argv[1], NULL, 10);
    unsigned long dlopen_off = strtoul(argv[2], NULL, 0);
    const char *lib_path = argv[3];
    unsigned long sym_off = strtoul(argv[4], NULL, 0);
    unsigned long dlerror_off = argc > 5 ? strtoul(argv[5], NULL, 0) : 0;
    if (pid <= 1 || !lib_path[0] || strlen(lib_path) > 240) {
        fprintf(stderr, "Invalid arguments\n");
        return 2;
    }
    if (ptrace(PTRACE_ATTACH, pid, 0, 0) < 0) die("PTRACE_ATTACH");
    int st = 0;
    if (waitpid(pid, &st, __WALL) < 0) die("waitpid attach");

    struct user_regs_struct save;
    if (ptrace(PTRACE_GETREGS, pid, 0, &save) < 0) die("GETREGS save");

    unsigned long libc_base = find_lib_base(pid, "/libc.so.6");
    if (!libc_base) libc_base = find_lib_base(pid, "libc-");
    if (!libc_base) {
        fprintf(stderr, "libc base not found in pid %d\n", pid);
        ptrace(PTRACE_DETACH, pid, 0, 0);
        return 1;
    }

    unsigned long sstart = 0, send = 0;
    {
        char mp[64];
        snprintf(mp, sizeof(mp), "/proc/%d/maps", pid);
        FILE *mf = fopen(mp, "r");
        char ln[1024];
        while (mf && fgets(ln, sizeof(ln), mf)) {
            if (strstr(ln, "[stack]")) {
                sscanf(ln, "%lx-%lx", &sstart, &send);
                break;
            }
        }
        if (mf) fclose(mf);
    }

    // Reserve aligned scratch space well below the interrupted stack red zone.
    // x86_64 SysV ABI requires rsp % 16 == 8 on function entry (after call pushes return addr).
    unsigned long scratch16 = (save.rsp - 0x2000UL) & ~0xfUL;
    if (!sstart || scratch16 < sstart + 0x100UL) {
        scratch16 = (sstart + 0x100UL + 0xfUL) & ~0xfUL;
    }
    unsigned long scratch = scratch16 - 8UL;
    unsigned long str_addr = scratch + 0x408UL;
    mem_write(pid, str_addr, lib_path, strlen(lib_path) + 1);

    unsigned long handle = remote_call(pid, &save, libc_base + dlopen_off, str_addr, 0x102 /* RTLD_NOW|RTLD_GLOBAL */, scratch);
    fprintf(stderr, "gameplay_ptrace_call: dlopen(%s) = 0x%lx\n", lib_path, handle);
    int rc = 1;
    if (!handle && dlerror_off) {
        unsigned long mp = remote_call(pid, &save, libc_base + dlerror_off, 0, 0, scratch);
        if (mp) {
            char mb[512];
            size_t i = 0;
            for (; i < sizeof(mb) - 1; ++i) {
                errno = 0;
                long w = ptrace(PTRACE_PEEKDATA, pid, (void *)(mp + i), 0);
                if (w == -1 && errno) break;
                mb[i] = (char)(w & 0xff);
                if (!mb[i]) break;
            }
            mb[i] = '\0';
            fprintf(stderr, "gameplay_ptrace_call: dlerror = %s\n", mb);
        }
    } else if (handle) {
        const char *needle = strrchr(lib_path, '/');
        needle = needle ? needle + 1 : lib_path;
        unsigned long mod_base = find_lib_base(pid, needle);
        if (mod_base) {
            unsigned long res = remote_call(pid, &save, mod_base + sym_off, 0, 0, scratch);
            fprintf(stderr, "gameplay_ptrace_call: entry returned %lu\n", res);
            rc = res ? 0 : 1;
        } else {
            fprintf(stderr, "gameplay_ptrace_call: module base not found for %s\n", needle);
        }
    }

    if (ptrace(PTRACE_SETREGS, pid, 0, &save) < 0) die("SETREGS restore");
    if (ptrace(PTRACE_DETACH, pid, 0, 0) < 0) die("PTRACE_DETACH");
    return rc;
}
