# Manic Miners (UE4.22, Win64, D3D11) — 本地隔离验证报告

> **声明**：本报告全部结果来自 **Ubuntu 本地隔离环境**（`wine-11.0-amd64-wow64` + `DXVK v2.7.1 / v3.2.1` + `Xvfb 1280×720`）。**尚未部署到实车**；未经明确授权不触碰实车、不修改原厂系统或车辆控制组件。

---

## 一、为什么选择 Manic Miners 作为《双人成行》前置验证样本

| 维度 | 实测结果 | 与筛选要求对照 |
| --- | --- | --- |
| 游戏名称 | **Manic Miners (`2022-05-08`)**（Baraklava） | 免费、公开直链（Internet Archive），无需 Steam/第三方启动器 |
| 下载体积 / 解压体积 | **627.5 MB** (`.zip`) / **1.694 GiB** | ✅ 落在 **100 MB ～ 1 GB** 下载区间 |
| 引擎版本 | **`++UE4+Release-4.22-CL-7053642`** | UE4 + **PhysX3 / APEX / NvCloth**（高度贴近《双人成行》UE4+PhysX） |
| 主程序架构 | `ManicMiners-Win64-Shipping.exe` (49.6 MB, **`x86-64`**) | ✅ 纯 64 位 PE |
| DLL 架构 | **17 / 17 个 DLL 全部 `x86-64`**（**0 个 32 位 DLL**） | ✅ 无需 32 位 Linux 库，也不需要 WoW64 |
| 唯一 32 位文件 | `Engine/Extras/Redist/en-us/UE4PrereqSetup_x64.exe`（WiX 安装引导器） | ✅ 运行游戏**完全不需要执行它** |
| 图形接口 | `d3d11.dll`, `dxgi.dll`, `d3d9.dll`（强制 `-d3d11`） | ✅ DirectX 11 → DXVK |
| 音频 / 手柄导入 | `XINPUT1_3.dll`, `X3DAudio1_7.dll`, `XAPOFX1_5.dll`, `DSOUND.dll`, `WINMM.dll` | ✅ 含完整 XInput + 3D 音频 API（注：RTS 为主，载具视角可测手柄） |
| Steam / DRM | **无** `steam_api64.dll`，无启动器 | ✅ 独立运行 |

完整 PE 审计数据：[pe_audit.json](file:///home/wubin/github/GamePlay-Tesla/experiments/games/manicminers/pe_audit.json)

---

## 二、本地隔离环境验证结果（Wine 11.0 + DXVK）

测试脚本：[run-ue4-dxvk-local.sh](file:///home/wubin/github/GamePlay-Tesla/scripts/run-ue4-dxvk-local.sh)  
（关键修复：无头 `wineboot -u` 需加 `mscoree,mshtml=` 避免 Mono/Gecko 弹窗挂起。）

| 测试配置 | Vulkan 后端 | D3D11 设备创建 | 关键日志结论 |
| --- | --- | :---: | --- |
| `wine-11.0-amd64-wow64` + **`DXVK v2.7.1`** | `NVIDIA RTX 3080`（当时仅余 **23 MiB** 显存） | `FAIL`（宿主机显存被占） | `Heap 0: 12.0 GiB, Budget: 23 MiB` → 无法分配 Vulkan 设备；非 Wine/DXVK 故障 |
| `wine-11.0-amd64-wow64` + **`DXVK v2.7.1`** | `llvmpipe 25.2.8`（62.60 GiB） | **`PASS`** | 成功加载 `dxgi/d3d9/d3d11`（`native`）、`XINPUT1_3`、`X3DAudio1_7`、`DSOUND`、`VCRUNTIME140`、`MSVCP140`、`GFSDK_Aftermath_Lib.x64.dll`；创建 **`D3D_FEATURE_LEVEL_11_0`**（最高 `11_1`）；启用 **`VK_EXT_graphics_pipeline_library`**、sampler heap (128 kB)、resource heap (8192 kB) |
| `wine-11.0-amd64-wow64` + **`DXVK v3.2.1`** | `llvmpipe 25.2.8`（62.60 GiB） | **`PASS`** | 自动启用 `Binding model: Descriptor buffer` + `Graphics pipeline libraries supported`；成功创建 `1280x720` swapchain（`VK_FORMAT_B8G8R8A8_UNORM`, 4 缓冲）与缓存文件 `582448ffd8a6a1bb.dxvk.bin`（20 编译线程） |

> **说明**：因为宿主机 `RTX 3080` 显存当时仅余 23 MiB，本地隔离测试使用 `llvmpipe` 验证了完整的 **UE4.22 + Wine 11.0 + DXVK** 启动与 D3D11/GPL 初始化链路；**真实的帧率、Shader 编译耗时、显存占用与 30 分钟稳定性测试将在实车 RADV RAVEN（10.43 GiB 共享显存池，9.80 GiB Budget）上完成**。

---

## 三、新版 Wine 11.0 WoW64 vs `IA32_EMULATION=n` 独立结论

详见 [WINE11_WOW64_IA32_VERIFICATION.md](file:///home/wubin/github/GamePlay-Tesla/docs/WINE11_WOW64_IA32_VERIFICATION.md)：
- **`CONFIG_IA32_EMULATION=n` 本身并不等同于新版 Wine WoW64 必然无法运行 32 位 PE**（我们的 LDT 补丁版已在真实 `Linux 5.4.302` VM 上通过全部 Win32/多线程/VEH/跨架构测试）。
- **实车真正阻断原生 WoW64 的原因是 `CONFIG_MODIFY_LDT_SYSCALL=n` (`ENOSYS 38`) + Zen 1 `%fs=0`/`MSR_FS_BASE` SIGSEGV**。
- **Manic Miners 主程序与全部 17 个 DLL 均为纯 `x86-64` PE**，完全绕开 WoW64 限制。

---

## 四、申请停车状态实车部署授权

本地隔离验证已完成。若你确认车辆处于**安全停车状态**并授权部署，我将按以下方案执行（零改动原厂系统/启动链/车控组件，全部复用 `allplay-tesla` 隔离策略）：

1. **挂载隔离**：
   - 将游戏数据（`ManicMiners/Content` 等大文件）放 `/opt/games/usr/manicminers/`（`noexec` 兼容，剩余 161.6G）；
   - 将可执行文件与 Wine/DXVK 放 `/mnt/steam/manicminers/` 或 `/tmp/manicminers/`（`exec` 挂载，剩余 27.5G / 7.6G）。
2. **运行身份**：非特权 `tesla` 用户（通过 `run_as_tesla` 保留 `video/audio/input/pipewire` 附加组）。
3. **测试矩阵**：实车 `Wine 10.0` + `DXVK v2.7.1` 与 `DXVK v3.2.1` 对比（1280×720 与 1920×1200），完整采集 14 项指标：UE4 初始化日志、Shader 编译、显存/RSS 占用、平均/最低 FPS、CPU/GPU 占用与温度、音频、手柄状态及 **30 分钟稳定性测试（`soak_test_30min`）**。
