# PROGRESS

> 状态定义：`PASS` / `FAIL` / `BLOCKED` / `NOT_TESTED`

| 阶段 | 任务项 | 状态 | 备注 |
| --- | --- | --- | --- |
| Phase 0 | AllPlay 架构与上游调研（四份核心文档） | PASS | 已完成 |
| Phase 1 | `gameplay-diag` 开发与本地测试 | PASS | 59 KB，仅依赖 `libc.so.6` |
| Phase 1 | **实车只读诊断（`DISPLAY=""`）** | **PASS** | 核实 V1807F、15.4 GiB RAM、Mesa 25.0.7、Vulkan 1.4.305、`MODIFY_LDT_SYSCALL=n` |
| Phase 1 | 实车只读诊断（`DISPLAY=:0.0` GLX 探测） | FAIL | 退出码 139 (`GPT-010`)，待修复 |
| Phase 2 | Win64 D3D11 + 原生 Vulkan 测试套件与打包 | PASS | 已完成 |
| Phase 2 | **实车原生 Vulkan (`vk_bench` 5 档分辨率)** | **PASS** | 540p 688 FPS / 720p 524 FPS / 1080p 204 FPS (`is_amd: true`) |
| Phase 2 | **实车 Wine 10.0 + DXVK v2.7.1（20/20 项）** | **PASS** | `d3d11_stress` 720p **145.1 FPS**，1080p **68.3 FPS** |
| Phase 2 | **实车 Wine 10.0 + DXVK v3.2.1（20/20 项）** | **PASS** | 自动回退 `Descriptor buffer`，`d3d11_stress` 720p **139.2 FPS**，1080p **71.0 FPS**，内存余量高 ~110 MB |
| Phase 2 | 实车 Wine 10.0 `WineD3D`（20 项） | FAIL | `RC=1`，stderr 被 Fontconfig 刷屏，待过滤噪音复测 |
| Phase 2 | 实车可见窗口 + 原厂 UI 响应 + 长时间散热测试 | NOT_TESTED | 需现场驻车观察 |
| Phase 3 | Wine 11 WoW64 LDT 补丁 @ 本地 VM (`MODIFY_LDT=y`) | PASS | Win32/多线程/VEH/32→64/64→32 全部通过 |
| Phase 3 | **实车原生 WoW64 (`5.4.302-INFOZ`)** | **BLOCKED** | 实车 `CONFIG_MODIFY_LDT_SYSCALL=n` (`ENOSYS 38`) + `IA32_EMULATION=n` + Zen 1 `%fs=0` SIGSEGV |
| Phase 4 | 正版 Steam 客户端 PE 架构审计与兼容性 | NOT_TESTED | 下一阶段（先在本地开发机审计） |
| Phase 5 | 《双人成行》实机运行 | NOT_TESTED | 下一阶段 |
| Phase 6 | 双手柄支持 | NOT_TESTED | 下一阶段 |
| Phase 7 | 游戏中心 UI | NOT_TESTED | 下一阶段 |
