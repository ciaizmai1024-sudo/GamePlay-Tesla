#!/usr/bin/env bash
# Patch Wine 11.0 dlls/ntdll/unix/signal_x86_64.c to eliminate IA-32 int $0x80
# syscalls for WoW64 on Linux kernels built with CONFIG_IA32_EMULATION=n.
#
# Changes (5 surgical sites):
#   1. alloc_fs_sel(): return 0 (do not invoke int $0x80 SYS_set_thread_area)
#      -> forces Wine's existing per-thread LDT FS32 fallback (thread_data->fs).
#   2. modify_ldt(): invoke native 64-bit syscall(__NR_modify_ldt, 0x11, ldt, sizeof(*ldt))
#      instead of IA-32 int $0x80 (SYS_modify_ldt = 0x7b).
#   3. init_syscall_frame(): save pthread_teb via ARCH_GET_FS whenever thread_data->fs != 0
#      (previously gated on fs32_sel != 0).
#   4. init_handler(): restore pthread_teb whenever cpu_data->fs != 0.
#   5. leave_handler(): restore per-thread LDT fs selector whenever fs_sel != 0.
#
# Requires CONFIG_MODIFY_LDT_SYSCALL=y in the host Linux kernel.
set -euo pipefail
TARGET="${1:?Usage: apply-wow64-ldt-patch.sh <path/to/signal_x86_64.c>}"
python3 - "$TARGET" <<'PY'
import sys, re

path = sys.argv[1]
src = open(path, "r").read()

# 1. Disable int $0x80 alloc_fs_sel -> return 0 (forces built-in LDT fallback)
pat_alloc = re.compile(
    r'extern int alloc_fs_sel\( int sel, void \*base \);\s*__ASM_GLOBAL_FUNC\( alloc_fs_sel,.*?\"ret\" \);',
    re.DOTALL
)
new_alloc = (
    'static inline int alloc_fs_sel( int sel, void *base )\n'
    '{\n'
    '    (void)sel;\n'
    '    (void)base;\n'
    '    return 0; /* GamePlay-Tesla: avoid int $0x80 (SYS_set_thread_area); use LDT */\n'
    '}'
)
src, n1 = pat_alloc.subn(new_alloc, src, count=1)
assert n1 == 1, f"Failed to patch alloc_fs_sel (matched {n1})"

# 2. Replace int $0x80 modify_ldt wrapper with native 64-bit syscall(__NR_modify_ldt)
pat_ldt = re.compile(
    r'extern int modify_ldt\( struct modify_ldt_s \*ldt \);\s*__ASM_GLOBAL_FUNC\( modify_ldt,.*?\"ret\" \);',
    re.DOTALL
)
new_ldt = (
    'static inline int modify_ldt( struct modify_ldt_s *ldt )\n'
    '{\n'
    '    return syscall( __NR_modify_ldt, 0x11, ldt, sizeof(*ldt) ); '
    '/* GamePlay-Tesla: native 64-bit modify_ldt (no int $0x80) */\n'
    '}'
)
src, n2 = pat_ldt.subn(new_ldt, src, count=1)
assert n2 == 1, f"Failed to patch modify_ldt (matched {n2})"

# 3. init_syscall_frame(): save pthread_teb when thread_data->fs is allocated (LDT mode)
old_init = (
    '    if (fs32_sel)\n'
    '    {\n'
    '        arch_prctl( ARCH_GET_FS, &thread_data->pthread_teb );\n'
    '        alloc_fs_sel( fs32_sel >> 3, get_wow_teb( teb ));\n'
    '    }'
)
new_init = (
    '    if (thread_data->fs)\n'
    '    {\n'
    '        arch_prctl( ARCH_GET_FS, &thread_data->pthread_teb );\n'
    '        if (fs32_sel) alloc_fs_sel( fs32_sel >> 3, get_wow_teb( teb ));\n'
    '    }'
)
assert src.count(old_init) == 1, "Failed to match init_syscall_frame fs32_sel block"
src = src.replace(old_init, new_init, 1)

# 4. init_handler(): restore pthread_teb using per-thread cpu_data->fs
old_ih = (
    '    if (fs32_sel)\n'
    '    {\n'
    '        struct ntdll_thread_data *thread_data = (struct ntdll_thread_data *)&get_current_teb()->GdiTebBatch;\n'
    '        arch_prctl( ARCH_SET_FS, ((struct amd64_thread_data *)thread_data->cpu_data)->pthread_teb );\n'
    '    }'
)
new_ih = (
    '    {\n'
    '        struct ntdll_thread_data *thread_data = (struct ntdll_thread_data *)&get_current_teb()->GdiTebBatch;\n'
    '        struct amd64_thread_data *cpu_data = (struct amd64_thread_data *)thread_data->cpu_data;\n'
    '        if (cpu_data->fs && cpu_data->pthread_teb)\n'
    '            arch_prctl( ARCH_SET_FS, cpu_data->pthread_teb );\n'
    '    }'
)
assert src.count(old_ih) == 1, "Failed to match init_handler fs32_sel block"
src = src.replace(old_ih, new_ih, 1)

# 5. leave_handler(): restore per-thread LDT fs selector
old_lh = (
    '    if (fs32_sel &&\n'
    '        !is_inside_signal_stack( (void *)RSP_sig(sigcontext )) &&\n'
    '        !is_inside_syscall( RSP_sig(sigcontext) ))\n'
    '        __asm__ volatile( "movw %0,%%fs" :: "r" (fs32_sel) );'
)
new_lh = (
    '    {\n'
    '        struct ntdll_thread_data *thread_data = (struct ntdll_thread_data *)&get_current_teb()->GdiTebBatch;\n'
    '        USHORT fs_sel = fs32_sel ? fs32_sel : (USHORT)((struct amd64_thread_data *)thread_data->cpu_data)->fs;\n'
    '        if (fs_sel &&\n'
    '            !is_inside_signal_stack( (void *)RSP_sig(sigcontext )) &&\n'
    '            !is_inside_syscall( RSP_sig(sigcontext) ))\n'
    '            __asm__ volatile( "movw %0,%%fs" :: "r" (fs_sel) );\n'
    '    }'
)
assert src.count(old_lh) == 1, "Failed to match leave_handler fs32_sel block"
src = src.replace(old_lh, new_lh, 1)

open(path, "w").write(src)
print(f"Patched {path} cleanly (5 sites: alloc_fs_sel, modify_ldt, init_syscall_frame, init_handler, leave_handler)")
PY
