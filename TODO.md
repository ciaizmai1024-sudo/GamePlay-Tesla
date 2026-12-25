# TODO

## Phase 0：技术调研与可行性分析
- [x] 阅读参考仓库 `allplay-tesla` README、DEVELOPMENT、CMake、supervisor、plugin、restart_media 源码
- [x] 核实 Steam Windows 客户端 64 位迁移与 32 位遗留组件情况
- [x] 核实 Wine 11.0 源码（`signal_x86_64.c` / `wow64cpu/cpu.c`）中 `int $0x80`、`cs32_sel=0x23` 与 LDT 回退路径
- [x] 核实 Linux 5.4.302 源码（`segment.h` / `common.c` / `Kconfig`）中 `CONFIG_IA32_EMULATION` 实际影响范围
- [x] 核实 DXVK 最新版本（v3.2.1 / v2.7.1 / v2.6.2）及 Vega 11 RADV 兼容性
- [x] 核实《双人成行》移除 EA App 启动器与本地离线分屏条件
- [x] 输出 `FEASIBILITY.md`、`COMPATIBILITY_MATRIX.md`、`TECHNICAL_ROADMAP.md`、`KNOWN_ISSUES.md`

## Phase 1：车机兼容性诊断工具
- [x] 设计并实现独立 x86_64 只读诊断工具 `gameplay-diag`（纯 C + dlopen，最小动态依赖）
- [x] 覆盖 CPU/内存/内核配置/glibc+libstdc++/X11/Mesa/Vulkan/OpenGL/Wine/DLL/ALSA/SDL2 手柄/存储
- [x] 输出结构化 JSON 报告与可读摘要
- [x] 本地测试运行并生成样例报告
- [x] 打包为独立诊断包（`dist/` 与 `packaging/`）

## Phase 2：DXVK 图形加速验证（本地开发部分）
- [x] 编写 MinGW-w64 交叉编译测试套件（Win64 Hello / D3D11 Triangle / Texture / MultiViewport / Stress）
- [x] 编写原生 Vulkan 对照程序
- [x] 下载并校验两个 DXVK 兼容版本（v2.7.1、v3.2.1）
- [x] 编写实车基准对比脚本（WineD3D / DXVK v2.7.1 / DXVK v3.2.1 / 原生 Vulkan，5 种分辨率）
- [x] 完成本地交叉编译、打包与 `PHASE2_REPORT.md`
- [ ] 实车 GPU 基准测试（NOT_TESTED，需后续授权）

## Phase 3：独立 Wine 运行环境（本地验证）
- [x] 编写 Win32/Win64 跨架构验证程序（Win64 PE、Win32 PE、32->64、64->32、DLL、XInput、ALSA、GStreamer 等）
- [x] 编写 `scripts/build-wine.sh`、`scripts/build-dxvk.sh`、`scripts/test-wine.sh`
- [x] 构建 Linux 5.4.302 最小验证内核（`CONFIG_IA32_EMULATION=n`, `CONFIG_USER_NS=n`）
- [x] 在 QEMU 中验证原厂风格纯 64 位 Wine、未打补丁 Wine 11 WoW64、LDT 补丁版 Wine 11 WoW64
- [x] 记录完整原始日志、JSON 与 `PHASE3_REPORT.md`

## Phase 4–7（规划中，未授权执行实车部分）
- [ ] Phase 4：正版 Steam 客户端兼容性验证
- [ ] Phase 5：《双人成行》实机运行（先免费好友通行证 2995920）
- [ ] Phase 6：双手柄支持验证
- [ ] Phase 7：1920×1200 游戏中心 UI 与驻车安全门控
