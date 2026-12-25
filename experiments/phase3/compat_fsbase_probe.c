#define _GNU_SOURCE
#include <asm/prctl.h>
#include <errno.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <sys/syscall.h>
#include <sys/wait.h>
#include <unistd.h>

/*
 * Minimal read-only silicon probe for Tesla 5.4.302-INFOZ
 * (CONFIG_IA32_EMULATION=n, CONFIG_MODIFY_LDT_SYSCALL=n).
 *
 * Tests in isolated child processes:
 *   1. Can a 64-bit process execute a 32-bit instruction in CS=0x23 (compat mode)
 *      via lretq and return to CS=0x33?
 *   2. Inside CS=0x23, with %fs=0 and MSR_FS_BASE set via arch_prctl(ARCH_SET_FS, teb32),
 *      does `movl %fs:0x18, %eax` read teb32[0x18] or fault with SIGSEGV/SIGBUS?
 *   3. Same test with %fs=0x2b (ds64_sel)? (expected to read base 0 or fault)
 */

static int run_child(int test_id) {
    pid_t pid = fork();
    if (pid < 0) return -1;
    if (pid == 0) {
        /* Allocate executable page below 4 GiB */
        uint8_t *code = mmap(NULL, 4096, PROT_READ | PROT_WRITE | PROT_EXEC,
                             MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
        uint8_t *teb = mmap(NULL, 4096, PROT_READ | PROT_WRITE,
                            MAP_PRIVATE | MAP_ANONYMOUS | MAP_32BIT, -1, 0);
        if (code == MAP_FAILED || teb == MAP_FAILED) _exit(10);

        uint32_t magic = 0xCAFEBABEu;
        memcpy(teb + 0x18, &magic, 4);

        /* Offset 0x00: 32-bit compat code stub (returns to 64-bit via far retf) */
        uint8_t *p = code;
        if (test_id == 1) {
            /* mov $0x12345678, %eax; lret */
            *p++ = 0xB8; uint32_t v = 0x12345678u; memcpy(p, &v, 4); p += 4;
            *p++ = 0xCB; /* lret (pops EIP, CS from 32-bit stack) */
        } else {
            /* mov %fs:0x18, %eax; lret */
            *p++ = 0x64; /* FS prefix */
            *p++ = 0xA1; uint32_t off = 0x18u; memcpy(p, &off, 4); p += 4;
            *p++ = 0xCB; /* lret */
        }

        /* Offset 0x80: 64-bit trampoline target after compat lret */
        uint8_t *ret64 = code + 0x80;

        /* Offset 0x100: 32-bit stack frame for compat lret (return to 0x33:ret64) */
        uint32_t *stk32 = (uint32_t *)(code + 0x200);
        stk32[0] = (uint32_t)(uintptr_t)ret64;
        stk32[1] = 0x33; /* __USER_CS */

        if (test_id == 2) {
            /* Save FS base, set %fs = 0, then ARCH_SET_FS(teb) */
            unsigned long orig_fs = 0;
            syscall(SYS_arch_prctl, ARCH_GET_FS, &orig_fs);
            __asm__ volatile("movw %0, %%fs" :: "r"((uint16_t)0));
            if (syscall(SYS_arch_prctl, ARCH_SET_FS, teb) != 0) _exit(11);
            /* Execute compat stub and restore orig_fs */
            uint32_t out = 0;
            uint64_t saved_rsp = 0;
            /* Use inline asm that saves rsp in r12, switches to stk32, lretq into 0x23:code */
            /* Simpler: put a 64-bit stub at code+0x80 that restores rsp from r12 and jmp *r13 */
            uint8_t *q = ret64;
            *q++ = 0x4C; *q++ = 0x89; *q++ = 0xE4; /* mov %r12, %rsp */
            *q++ = 0x41; *q++ = 0xFF; *q++ = 0xE5; /* jmp *%r13 */
            __asm__ volatile(
                "movq %%rsp, %%r12\n\t"
                "lea 1f(%%rip), %%r13\n\t"
                "movq %1, %%rsp\n\t"
                "pushq $0x23\n\t"
                "pushq %2\n\t"
                "lretq\n\t"
                "1:\n\t"
                "movl %%eax, %0\n\t"
                : "=r"(out)
                : "r"((uint64_t)(uintptr_t)stk32), "r"((uint64_t)(uintptr_t)code)
                : "rax", "r12", "r13", "memory", "cc"
            );
            syscall(SYS_arch_prctl, ARCH_SET_FS, orig_fs);
            _exit(out == magic ? 0 : 20);
        } else if (test_id == 1) {
            uint8_t *q = ret64;
            *q++ = 0x4C; *q++ = 0x89; *q++ = 0xE4; /* mov %r12, %rsp */
            *q++ = 0x41; *q++ = 0xFF; *q++ = 0xE5; /* jmp *%r13 */
            uint32_t out = 0;
            __asm__ volatile(
                "movq %%rsp, %%r12\n\t"
                "lea 1f(%%rip), %%r13\n\t"
                "movq %1, %%rsp\n\t"
                "pushq $0x23\n\t"
                "pushq %2\n\t"
                "lretq\n\t"
                "1:\n\t"
                "movl %%eax, %0\n\t"
                : "=r"(out)
                : "r"((uint64_t)(uintptr_t)stk32), "r"((uint64_t)(uintptr_t)code)
                : "rax", "r12", "r13", "memory", "cc"
            );
            _exit(out == 0x12345678u ? 0 : 21);
        }
        _exit(99);
    }
    int status = 0;
    waitpid(pid, &status, 0);
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) return 100 + WTERMSIG(status);
    return -2;
}

int main(void) {
    int r1 = run_child(1);
    int r2 = run_child(2);
    printf("{\n");
    printf("  \"cs_0x23_compat_exec\": %d,\n", r1);
    printf("  \"compat_fs_zero_msr_fs_base\": %d,\n", r2);
    printf("  \"note\": \"0=PASS, >100=killed by signal (val-100), other=exit_code\"\n");
    printf("}\n");
    return 0;
}
