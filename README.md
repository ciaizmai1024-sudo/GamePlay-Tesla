# GamePlay-Tesla

在国产特斯拉 Model Y（2022 AMD 车机，Ryzen Embedded V1807F / Radeon Vega 11）上构建独立的本地游戏运行平台，首要目标是在车机本地运行正版 Windows PC 版《双人成行》（It Takes Two），支持双手柄同屏合作。

> **状态声明**：本项目当前处于本地研发与验证阶段，**尚未连接或修改任何实车**。所有实车硬件/系统参数均来源于此前实车记录，在 Phase 1 诊断工具上车复核前均标记为待核实状态。

## 设计原则

- 不采用远程串流、云游戏或外接计算机方案。
- 不修改原厂内核、boot、rootfs、A/B 分区或 `allplay-tesla` 仓库。
- 使用独立目录、独立 `WINEPREFIX` 与非特权用户运行游戏。
- 复用 [allplay-tesla](https://github.com/ciaizmai1024-sudo/allplay-tesla) 的工程经验（进程监督、X11 窗口生命周期、驻车状态门控、诊断导出、PPID-1 白名单、回滚设计）。
- 所有验收结论区分 `PASS` / `FAIL` / `BLOCKED` / `NOT_TESTED`，不将本地模拟结果冒充实车结论。

## 目录结构

```text
GamePlay-Tesla/
├── README.md
├── CMakeLists.txt
├── TODO.md / PROGRESS.md / ISSUES.md / CHANGELOG.md
├── docs/               # 可行性、兼容矩阵、技术路线、各阶段报告
├── src/
│   ├── common/         # 共享工具与 JSON/系统辅助库
│   ├── diagnostics/    # Phase 1 只读车机兼容性诊断工具
│   ├── launcher/       # Phase 7 游戏中心启动器（规划）
│   ├── supervisor/     # 进程守护与驻车门控（规划）
│   ├── controllers/    # Phase 6 手柄管理（规划）
│   └── audio/          # 音频桥接（规划）
├── runtime/
│   ├── wine/           # 独立 Wine 运行时构建/打包清单
│   ├── dxvk/           # DXVK 版本与 SHA-256 清单
│   └── dependencies/   # 第三方依赖与许可证清单
├── benchmarks/
│   ├── vulkan/         # 原生 Vulkan 对照基准程序
│   ├── d3d11/          # Win64 D3D11 测试套件（Triangle/Texture/MultiViewport/Stress）
│   ├── win32/          # Win32 PE / WoW64 兼容性测试程序
│   └── win64/          # Win64 PE Hello World 与跨架构启动测试程序
├── experiments/        # 各阶段实验脚本、配置、结构化 JSON 结果与原始日志
├── scripts/            # 构建、交叉编译、打包、测试脚本
├── tests/              # 本地单元测试与集成验证脚本
├── packaging/          # 独立部署包与卸载/回滚脚本模板
└── dist/               # 构建产物（Git 忽略）
```

## 文档导航

- [FEASIBILITY.md](docs/FEASIBILITY.md) — Phase 0 可行性分析（含 Wine 11 WoW64 与 `CONFIG_IA32_EMULATION=n` 源码级证据）
- [COMPATIBILITY_MATRIX.md](docs/COMPATIBILITY_MATRIX.md) — 方案 A/B/C/D 与关键组件兼容性矩阵
- [TECHNICAL_ROADMAP.md](docs/TECHNICAL_ROADMAP.md) — 分阶段技术路线与验收标准
- [KNOWN_ISSUES.md](docs/KNOWN_ISSUES.md) — 已知问题与风险清单
- [PHASE2_REPORT.md](docs/PHASE2_REPORT.md) — Phase 2 DXVK 测试套件本地开发报告
- [PHASE3_REPORT.md](docs/PHASE3_REPORT.md) — Phase 3 Wine 11 纯 64 位与 WoW64 本地内核验证报告

## 许可证与合规声明

- 本项目自有代码采用 GPL-3.0 许可证（待需要引入 AllPlay 共享组件时保持一致）。
- 不包含任何游戏本体、商业 DLL、账号凭据、DRM 绕过逻辑。
- 所有第三方开源依赖记录在 `runtime/dependencies/MANIFEST.md`。
