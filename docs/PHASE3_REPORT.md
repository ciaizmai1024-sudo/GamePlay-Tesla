# Phase 3 报告：独立 Wine 11 运行环境与 `CONFIG_IA32_EMULATION=n` 实测结论

> **声明**：本报告结论基于**本地编译的真实 Linux 5.4.302 内核 + QEMU 虚拟机**实测，以及 Ubuntu 宿主机 Linux 6.8 对照测试。**尚未在实车 Tesla 5.4.302-INFOZ 硬件上验证**（实车项仍为 `NOT_TESTED`）。

---

## 一、核心实验结论（决定项目成败的关键问题 #1）

> **问题**：`CONFIG_IA32_EMULATION=n`、`CONFIG_USER_NS=n`、无 32 位 Linux 用户空间库（无 `/lib32` / `/lib/ld-linux.so.2`）的 Linux 5.4.302 系统中，Wine 11 新版 WoW64 究竟能否运行 Win32 PE？

| 被测 Wine 11.0 变体 | 内核环境 | `int $0x80` 探测 | Win64 PE | Win32 PE | 32→64 启动 | 64→32 启动 | 结论 |
| --- | --- | --- | --- | --- | --- | --- | --- |
| 传统 `wine-11.0-amd64`（依赖 `i386-unix`） | Ubuntu 6.8 (`IA32_EMULATION=y`, 无 `/lib/ld-linux.so.2`) | — | `FAIL` | `FAIL` | `FAIL` | `FAIL` | 报错 `/lib/ld-linux.so.2: could not open` |
| 上游原版 `wine-11.0-amd64-wow64` | Ubuntu 6.8 (`IA32_EMULATION=y`) | — | `PASS` | `PASS` (`CS=0x23`, `FS=0x63` GDT) | `PASS` | `PASS` | 对照基线全部通过 |
| **上游原版 `wine-11.0-amd64-wow64`** | **Linux 5.4.302 (`IA32_EMULATION=n`, `USER_NS=n`, `MODIFY_LDT_SYSCALL=y`)** | **`crashed` (SIGSEGV 11)** | **`PASS`** (RC=0) | **`FAIL`** (`ShellExecuteEx failed`, RC=1) | **`FAIL`** (RC=1) | `NOT_TESTED` | **直接证实：上游原版 WoW64 在 `IA32_EMULATION=n` 下无法运行 Win32 PE** |
| **GamePlay-Tesla LDT 补丁版 `wine-11.0-amd64-wow64`** | **Linux 5.4.302 (`IA32_EMULATION=n`, `USER_NS=n`, `MODIFY_LDT_SYSCALL=y`)** | **`crashed` (SIGSEGV 11)** | **`PASS`** (RC=0) | **`PASS`** (`CS=0x23`, `FS=0x107` **LDT**) | **`PASS`** (RC=0) | **`PASS`** (RC=0) | **重大突破：5 处源码修改即可完全绕过 `IA32_EMULATION=n` 运行 Win32 PE** |

---

## 二、根因分析与补丁实现

1. **上游阻塞点定位**（`wine-11.0/dlls/ntdll/unix/signal_x86_64.c` 及预编译 `ntdll.so` 反汇编交叉验证）：
   - `0x3d76a`：`alloc_fs_sel()` 执行 `mov $0xf3,%eax; int $0x80`（`SYS_set_thread_area`）。
   - `0x3d7ac`：`modify_ldt()` 执行 `mov $0x7b,%eax; int $0x80`（`SYS_modify_ldt`）。
   - 经全量 `dlls/ntdll/unix/` 与 `dlls/wow64*/` 检索，x86_64 路径中仅存在这两处 `int $0x80`。
2. **Linux 5.4.302 内核允许 LDT 方案的原因**：
   - `GDT_ENTRY_DEFAULT_USER32_CS` (`__USER32_CS = 0x23`) 受 `CONFIG_X86_64` 而非 `CONFIG_IA32_EMULATION` 控制，始终存在于 GDT 中。
   - 64 位原生系统调用 `__NR_modify_ldt` (154) 仅受 `CONFIG_MODIFY_LDT_SYSCALL` 控制（默认 `y`），不受 `CONFIG_IA32_EMULATION` 控制。
3. **补丁文件**：`runtime/wine/wine-11.0-wow64-ldt-no-int80.patch`（4.9 KB，118 行 unified diff，5 处外科手术式修改）：
   - `alloc_fs_sel()` 直接返回 `0`，强制启用 Wine 内置的每线程 LDT FS32 回退分支（`ldt_alloc_entry(ldt_make_fs32_entry(wow_teb))`）。
   - `modify_ldt()` 改为原生 64 位 `syscall(__NR_modify_ldt, 0x11, ldt, sizeof(*ldt))`。
   - `init_syscall_frame()`：将 `if (fs32_sel)` 改为 `if (thread_data->fs)`，确保在 LDT 模式下保存 `pthread_teb`（否则 glibc TLS 在首个系统调用返回后损坏）。
   - `init_handler()`：按每线程 `cpu_data->fs && cpu_data->pthread_teb` 恢复 `pthread_teb`。
   - `leave_handler()`：按每线程 `cpu_data->fs` 恢复 32 位 LDT `%fs` 选择子。
4. **反汇编校验**：重新编译的 `runtime/wine/build-ntdll/obj/dlls/ntdll/ntdll.so`（3.9 MB）中 `int $0x80` 指令数为 **0**。

---

## 三、Linux 5.4.302 虚拟机详细验证记录

内核配置（由虚拟机内 `/proc/config.gz` 直接核实）：
```text
# CONFIG_USER_NS is not set
CONFIG_X86_16BIT=y
CONFIG_X86_ESPFIX64=y
CONFIG_MODIFY_LDT_SYSCALL=y
# CONFIG_IA32_EMULATION is not set
# CONFIG_BINFMT_MISC is not set
# CONFIG_FUSE_FS is not set
# CONFIG_OVERLAY_FS is not set
```

LDT 补丁版 `win32_pe_test.exe` 实测 JSON 输出（`RC_B2=0`）：
```json
{
  "test": "win32_pe_test",
  "pe_arch": "i386",
  "ptr_size": 4,
  "cs_selector": "0x23",
  "fs_selector": "0x107",
  "fs_is_ldt": true,
  "teb_self_nonzero": true,
  "threads_ok": true,
  "thread_fs": ["0x10f","0x117","0x11f","0x127"],
  "veh_exception_ok": true,
  "dlls": {"kernel32": true, "user32": true, "xinput": true, "winmm": true},
  "status": "PASS"
}
```
关键验证项：
1. **32 位兼容模式代码执行**：`cs_selector = "0x23"`，`ptr_size = 4`。
2. **LDT 线程局部存储 (`FS:[0x18]`)**：主线程 `0x107`（bit 2 = 1 → LDT），4 个并发子线程分别获得独立槽位 `0x10f / 0x117 / 0x11f / 0x127`，均非零。
3. **硬件异常 → 信号投递 → VEH 恢复**：故意触发除零 (`c0000094`)，内核投递信号至 64 位 Wine `init_handler`，成功恢复 `pthread_teb`、调用 32 位 VEH 处理函数并经 `leave_handler` 恢复 `fs=0x107` 后继续执行。
4. **跨架构进程创建**：`spawn_child_32 -> win64_hello` (`RC_B3=0`)、`spawn_child_64 -> win32_pe_test` (`RC_B4=0`)。
5. **18 个 Win64 子系统 DLL**：`ntdll`, `kernel32`, `user32`, `gdi32`, `vulkan-1`, `winevulkan`, `d3d11`, `dxgi`, `d3d9`, `d3dcompiler_47`, `xinput1_4`, `xinput1_3`, `winmm`, `dsound`, `mfplat`, `winegstreamer`, `vcruntime140`, `msvcp140` 全部 `true`（`RC_B5=0`）。

---

## 四、必须如实记录的局限与待实车核实项

1. **`CONFIG_MODIFY_LDT_SYSCALL` 未知（实车关键门禁）**：此方案强依赖实车内核开启 `CONFIG_MODIFY_LDT_SYSCALL=y` 且 XPin / AppArmor / seccomp 未拦截 `modify_ldt` 系统调用。上车运行 Phase 1 `gameplay-diag` 即可第一时间给出答案。
2. **QEMU 8.2 TCG 说明**：首次以 `-cpu max` 启动时，QEMU 8.2 TCG 在用户态 `iretq` 指令上触发已知模拟缺陷（`#PF: supervisor read access in user mode`，CR4 含 SMAP 位）。使用 `-cpu max,-smap,-smep` 后完全消除；实车 AMD Zen 1 硅片硬件行为仍需实机验证。
3. **精简 initramfs 缺失图形/音频/字体库**：本次 VM 验证仅针对内核与 WoW64 核心机制，未挂载 GPU/X11/ALSA/GStreamer/FreeType，因此 `cjk_font_detected` 在 VM 中为 `false`（在宿主机对照基线中为 `true`），图形/音频/GStreamer/XInput 实际设备交互标记为 `NOT_TESTED`。
4. **补丁 `ntdll.so` 运行依赖**：从 Ubuntu 24.04 构建的 `ntdll.so` 链接了 `libunwind.so.8`（和 `liblzma.so.5`）。实车部署时需确认 Buildroot 是否包含 `libunwind.so.8`，或在 Buildroot/无 libunwind 配置（`--without-unwind`）下重新构建纯 `libc.so.6` 版本。
5. **LDT 表容量**：每进程最多 8192 个 LDT 描述符；对常规游戏与 Steam 进程完全充足，但极端多线程创建/泄漏场景需关注。
6. **直接内联 `int $0x80` 的 Win32 程序**：若个别老旧加壳/DRM Win32 二进制本身直接执行 `int $0x80`，仍会触发 SIGSEGV。

## 五、原始日志与产物

- 原始串口日志：`experiments/phase3/logs/qemu-linux-5.4.302-results.log` (43 KB)
- 结构化结论：`experiments/phase3/logs/summary.json`
- 内核配置快照：`experiments/phase3/logs/kernel-5.4.302.config.subset`
- 补丁与脚本：`runtime/wine/wine-11.0-wow64-ldt-no-int80.patch`、`runtime/wine/apply-wow64-ldt-patch.sh`
- 覆盖包产物：`dist/wine11-wow64-ldt-overlay-v0.1.0.tar.gz` (1.6 MB)
