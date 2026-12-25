# 技术路线图（Phase 0）

## 阶段划分与当前状态

```text
Phase 0 (调研与源码取证) ──▶ Phase 1 (只读诊断工具) ──▶ Phase 2 (DXVK 基准开发与验证)
                                                               │
                                                               ▼
Phase 7 (1920×1200 游戏中心 UI) ◀── Phase 6 (双手柄) ◀── Phase 5 (双人成行实机) ◀── Phase 4 (Steam 客户端) ◀── Phase 3 (Wine 11 + WoW64 本地内核验证)
```

| 阶段 | 核心交付物 | 本轮授权 | 退出门禁 |
| --- | --- | --- | --- |
| **Phase 0** | `FEASIBILITY.md`, `COMPATIBILITY_MATRIX.md`, `TECHNICAL_ROADMAP.md`, `KNOWN_ISSUES.md` | **已授权** | 所有关键结论具备源码或官方来源证据 |
| **Phase 1** | `gameplay-diag`（x86_64 只读 JSON 诊断工具 + 打包脚本） | **已授权（本地）** | 本地运行生成合法 JSON；实车上车前保持 `NOT_TESTED` |
| **Phase 2** | Win64 Hello/D3D11×4 测试程序 + 原生 Vulkan 对照 + DXVK v2.7.1/v3.2.1 + 实车测试脚本 | **已授权（本地）** | MinGW-w64 交叉编译通过、打包就绪；实车基准待授权 |
| **Phase 3** | `build-wine.sh`, `build-dxvk.sh`, `test-wine.sh`, Win32/Win64 验证集, Linux 5.4.302 VM 实验报告 | **已授权（本地）** | 在 `CONFIG_IA32_EMULATION=n` + `CONFIG_USER_NS=n` 内核上形成**实测结论** |
| **Phase 4** | 官方 Windows Steam 架构审计与分阶段验证 | 待授权 | 明确安装器/更新器/`steamwebhelper`/登录/下载/启动/离线/退出各环节架构与阻塞 |
| **Phase 5** | 《双人成行》好友通行证 (`2995920`) → 完整版 (`1426210`) | 待授权 | 实车本地双人同屏、中文、音画、存档、正常退出 |
| **Phase 6** | 双手柄输入栈（Xbox / PS4/PS5 / 国产 XInput） | 待授权 | 双手柄热插拔、P1/P2 稳定、零干扰车辆控制输入 |
| **Phase 7** | 1920×1200 游戏中心 UI + 驻车门控 | 待授权 | P 挡静止才可启动；离 P 挡或未知状态立即暂停让出屏幕 |

## 下一阶段实车最小验证顺序（需单独授权）

1. **只读摸底**：上传并运行 `gameplay-diag` → 回传 JSON，核实 `CONFIG_MODIFY_LDT_SYSCALL`、Mesa 版本、RADV Vulkan 扩展（`VK_EXT_graphics_pipeline_library` / `VK_EXT_descriptor_buffer` / `VK_EXT_descriptor_heap`）、PipeWire vs ALSA、内存带宽/频率/温度 sysfs 路径、X11/QtCar 运行状态。
2. **纯 64 位 DXVK 验证**：先用原厂 Wine 10 + 独立 `WINEPREFIX` 运行 Phase 2 的 Win64 D3D11 测试套件对比 WineD3D / DXVK v2.7.1 / DXVK v3.2.1 / 原生 Vulkan。
3. **WoW64 实车验证**（仅在 Phase 3 本地 VM 证实可行后进行）：部署独立 Wine 11（不覆盖原厂 Wine 10）运行 Win32 PE 最小验证程序。
4. **Steam 架构审计与用户登录验证**：在本地开发机先行完成官方 `SteamSetup.exe` PE 文件架构扫描后再决定上车方案。
