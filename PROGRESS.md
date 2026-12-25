# PROGRESS

> 状态定义：`PASS` / `FAIL` / `BLOCKED` / `NOT_TESTED`

| 阶段 | 任务项 | 状态 | 备注 |
| --- | --- | --- | --- |
| Phase 0 | AllPlay 架构与工程经验分析 | PASS | 提炼进程监督、PPID-1 白名单、驻车门控、Build ID、PipeWire 核实点 |
| Phase 0 | 上游源码/文档调研与四份核心文档 | PASS | 已附 Linux 5.4.302 与 Wine 11.0 一手源码证据 |
| Phase 1 | `gameplay-diag` 只读诊断工具开发、测试与打包 | PASS | 59 KB，仅依赖 `libc.so.6`，`ctest` 1/1 通过 |
| Phase 1 | 实车运行与真实硬件参数复核 | NOT_TESTED | 需后续实车授权 |
| Phase 2 | Win64 D3D11 + 原生 Vulkan 测试套件开发、交叉编译与打包 | PASS | 5 个 Win64 PE32+ 程序 + `vk_bench` + DXVK v2.7.1/v3.2.1 |
| Phase 2 | 本地烟雾测试（`win64_hello` + `vk_bench` llvmpipe） | PASS | 明确标记为软件渲染烟雾测试，非 GPU 性能 |
| Phase 2 | 实车 WineD3D vs DXVK vs Vulkan 基准测试 | NOT_TESTED | 需后续实车授权 |
| Phase 3 | Wine 11 WoW64 宿主机 Linux 6.8 (`IA32_EMULATION=y`) 基线 | PASS | Win32/32→64/64→32/18 DLL/CJK 全部通过 |
| Phase 3 | Wine 11 WoW64 原版 @ Linux 5.4.302 (`IA32_EMULATION=n`, `USER_NS=n`) | FAIL | Win64 PASS；Win32 与 32→64 `ShellExecuteEx failed` |
| Phase 3 | Wine 11 WoW64 LDT 补丁版 @ Linux 5.4.302 (`IA32_EMULATION=n`, `USER_NS=n`) | PASS | Win64/Win32(`FS=0x107` LDT)/多线程/VEH/32→64/64→32/18 DLL 全部 PASS |
| Phase 3 | 图形/音频/GStreamer/XInput/CJK 设备级实测 | NOT_TESTED | VM 为无外设最小 initramfs，待实车验证 |
| Phase 4 | 正版 Steam 客户端兼容性 | NOT_TESTED | 下一阶段 |
| Phase 5 | 《双人成行》实机运行 | NOT_TESTED | 下一阶段 |
| Phase 6 | 双手柄支持 | NOT_TESTED | 下一阶段 |
| Phase 7 | 游戏中心 UI | NOT_TESTED | 下一阶段 |
