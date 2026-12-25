# CHANGELOG

## 2026-12-25 - Phase 3（本地 Wine 11 + Linux 5.4.302 验证）
- 下载并校验 Kron4ek Wine 11.0 预编译包与官方 Wine 11.0 / Linux 5.4.302 源码。
- 在 Wine 11.0 `dlls/ntdll/unix/signal_x86_64.c` 中开发并验证 5 处 LDT/无 `int $0x80` 补丁，重新编译 `ntdll.so`（0 条 `int $0x80` 指令）。
- 构建真实 Linux 5.4.302 (`CONFIG_IA32_EMULATION=n`, `CONFIG_USER_NS=n`, `CONFIG_MODIFY_LDT_SYSCALL=y`) 内核并在 QEMU 中完成 A/B 实测：原版 WoW64 的 Win32 PE 失败；LDT 补丁版 WoW64 的 Win64 / Win32（LDT `%fs=0x107`）/ 多线程 / VEH 除零恢复 / 32→64 / 64→32 / 18 个 DLL 全部 `PASS`。
- 产出 `docs/PHASE3_REPORT.md`、`experiments/phase3/logs/summary.json`、`dist/wine11-wow64-ldt-overlay-v0.1.0.tar.gz`。

## 2026-12-25 - Phase 2（本地开发与交叉编译）
- 下载并校验 DXVK v2.7.1 与 v3.2.1。
- 编写并交叉编译 Win64 Hello 与 4 个 D3D11 测试程序，以及原生 Vulkan `vk_bench`。
- 完成本地 `win64_hello.exe` (Wine 11.0 WoW64) 与 `vk_bench` (`llvmpipe` 5 档分辨率) 烟雾测试，打包 `dist/phase2-dxvk-bench-v0.1.0.tar.gz`。

## 2026-12-25 - Phase 1（只读诊断工具）
- 实现独立 x86_64 只读诊断工具 `gameplay-diag`（59 KB，仅依赖 `libc.so.6`，`dlopen` 动态探测所有图形/音频/输入栈）。
- 新增 `--probe-int80` 可选子进程探测与 `modify_ldt` 只读系统调用探测。
- 通过 `ctest` JSON schema 校验并打包 `dist/gameplay-diag-v0.1.0-x86_64.tar.gz`。

## 2026-12-25 - Phase 0（调研与源码取证）
- 完成 `allplay-tesla` 工程经验分析与上游 Linux 5.4.302 / Wine 11.0 / DXVK / Steam / 《双人成行》调研。
- 输出 `FEASIBILITY.md`、`COMPATIBILITY_MATRIX.md`、`TECHNICAL_ROADMAP.md`、`KNOWN_ISSUES.md`。

## 2026-12-25 - 初始化
- 创建独立项目 `/home/wubin/github/GamePlay-Tesla`（未修改 `allplay-tesla` 仓库）。
