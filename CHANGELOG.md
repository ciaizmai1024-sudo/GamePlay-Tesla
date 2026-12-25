# CHANGELOG

## 2026-12-25 - 实车 Phase 1/2/3 验证
- 在国产 Model Y 2022 (`Linux infoz 5.4.302-INFOZ`) 上完成只读诊断与隔离基准测试（全程临时目录 `/tmp/gameplay-tesla-verify`，结束后已清理，未触碰 `/tmp/allplay-tesla`）。
- **Phase 1**：核实 `AMD Ryzen Embedded V1807F`、`AMD Radeon Vega 1 Graphics (RADV RAVEN / Mesa 25.0.7 / Vulkan 1.4.305)`、10.43 GiB DEVICE_LOCAL 堆、15.41 GiB RAM、Wine 10.0 纯 64 位 ELF 封装、ALSA+PipeWire、GStreamer 1.26.5、SDL2 2.32.10、`libunwind.so.8`。
- **Phase 3 关键阻塞确认**：实测确认实车同时禁用 `CONFIG_IA32_EMULATION` 与 `CONFIG_MODIFY_LDT_SYSCALL` (`ENOSYS 38`)，且 AMD Zen 1 硅片 `%fs=0` + `MSR_FS_BASE` 触发 SIGSEGV，原生 Win32 PE 方案在原厂内核下被阻断。
- **Phase 2**：实车通过原生 Vulkan（540p 688 FPS / 720p 524 FPS / 1080p 204 FPS）以及 Wine 10.0 + DXVK v2.7.1 & v3.2.1 共 40/40 项 D3D11 离屏测试（`d3d11_stress` 720p 145.1 / 139.2 FPS，1080p 68.3 / 71.0 FPS；DXVK v3.2.1 自动回退 `Descriptor buffer` 且可用内存高约 100–120 MiB）。
- 新增 [docs/REAL_CAR_VERIFICATION_REPORT.md](docs/REAL_CAR_VERIFICATION_REPORT.md)。

## 2026-12-25 - Phase 3（本地 Wine 11 + Linux 5.4.302 验证）
- 完成 5 处 LDT/无 `int $0x80` 补丁及 QEMU Linux 5.4.302 验证。

## 2026-12-25 - Phase 2（本地开发与交叉编译）
- 下载校验 DXVK v2.7.1/v3.2.1，交叉编译 D3D11 测试套件与原生 Vulkan `vk_bench`。

## 2026-12-25 - Phase 1（只读诊断工具）
- 实现独立 x86_64 只读诊断工具 `gameplay-diag`。

## 2026-12-25 - Phase 0（调研与源码取证）
- 完成 `allplay-tesla` 分析与四份核心调研文档。
