# Inertia (Steam AppID 666330) — 前置验证与可行性评估

> **目标**：为《双人成行》（*It Takes Two*，UE4 / Windows x64 / D3D11）移植做前置验证。  
> **红线**：不依赖传统 32 位 Linux 运行库；先在本地隔离环境验证；未经明确授权不部署至实车；不修改原厂系统及车辆控制组件。

---

## 一、游戏基础信息核实（Steam Store API + SteamDB + ProtonDB）

| 字段 | 核实结果 | 来源 / 备注 |
| --- | --- | --- |
| 游戏名称 | **Inertia**（Loneminded 开发/发行） | `https://store.steampowered.com/app/666330/` |
| 发售日期 / 类型 | `2017-12-01` / **付费游戏**（`is_free: false`） | Steam Store API |
| 平台 | 仅 Windows（`mac: false`, `linux: false`） | Steam Store API |
| 游戏引擎 | **Unreal Engine 4** | Steam Store / SteamDB |
| 系统架构 | **Windows 64-bit**（最低与推荐均要求 64 位 OS/CPU） | 实际 `.exe`/`.dll` PE 头待获取正版游戏目录后逐文件审计 |
| 图形接口 | **DirectX 11**（`D3D11`） | Steam Store API |
| 磁盘需求 | **2 GB** 可用空间（最低与推荐一致） | 实际 Steam Depot 下载体积需登录 Steam/SteamDB 账户后核实 |
| 内存 / 显卡要求 | 最低：2 GB RAM、GTX 460 / HD 6850 (1GB)；推荐：4 GB RAM、GTX 660 / HD 7870 (2GB) | 1080p 60 FPS（低中 / 极高） |
| 手柄支持 | `Partial Controller Support` | 含 Steam 成就、创意工坊、云存档、排行榜、关卡编辑器 |
| ProtonDB 评级 | **Platinum** | Linux/Steam Deck 兼容度极高 |

> **关键待核实项**：① 实际 Steam Depot 下载体积；② 主程序及附属工具/启动器是否包含任何 32 位 PE（如 `UE4PrereqSetup_x86.exe`、32 位 `steam_api.dll` 等）；③ 是否强依赖 Steam 客户端在线 DRM（`steam_api64.dll` 回调）。

---

## 二、运行栈逐项评估（对照实车已知约束）

| 组件 | 实车/本地已验证状态 | 对 Inertia (666330) 的评估 |
| --- | --- | --- |
| **纯 x86_64 Wine / WoW64** | 实车原厂为纯 64 位 Wine 10.0；本地已备 `wine-11.0-amd64` 与 `wine-11.0-amd64-wow64`。**实车内核 `5.4.302-INFOZ` 同时禁用 `IA32_EMULATION=n` 和 `MODIFY_LDT_SYSCALL=n`，且 Zen 1 `%fs=0` + `MSR_FS_BASE` 触发 SIGSEGV**（`GPT-003`）。 | **主程序若为纯 x86_64 PE（UE4 `*-Win64-Shipping.exe`），可直接用纯 64 位 Wine 运行，无需任何 32 位 Linux 库。** 但若遇到任何必须执行的 32 位 PE（如 Steam 32 位组件或 x86 安装器），在原厂内核上无法原生执行。 |
| **Vulkan Loader + Mesa RADV** | 实车已验证 `AMD Radeon Vega 1 Graphics (RADV RAVEN)`、`Mesa 25.0.7`、`Vulkan 1.4.305`、`VK_EXT_graphics_pipeline_library=true`、`VK_EXT_descriptor_buffer=true`、`VK_EXT_memory_budget=true`（10.43 GiB DEVICE_LOCAL 共享堆）。 | **PASS**（已实车验证，完全满足 UE4 + DXVK 需求）。 |
| **DXVK / D3D11** | 本地已备 `dxvk-2.7.1` 与 `dxvk-3.2.1`（均含纯 `x64/*.dll`）；实车 `Wine 10.0 + DXVK v2.7.1/v3.2.1` 已通过 **20/20** 项 D3D11 测试（`d3d11_stress` 720p ~139–145 FPS，1080p ~68–71 FPS）。 | **PASS**（建议优先对比 `dxvk-2.7.1` 与 `dxvk-3.2.1`，v3.2.1 在实车上内存余量多 ~100–120 MiB）。 |
| **Unreal Engine 4** | UE4 2017 年版典型特性：主程序 `*-Win64-Shipping.exe` 为 64 位，默认 D3D11，常附带 `Engine/Extras/Redist/en-us/UE4PrereqSetup_x64.exe`（或 `x86`）与 `vc_redist` / `d3dcompiler_43/47`。 | **需实测验证**：跳过安装器，直接以纯 64 位 Wine + `DXVK`（`d3d11=n,b;dxgi=n,b`）+ `vcrun` / `d3dcompiler_47` 启动；重点观察着色器编译卡顿、内存占用与退出清理。 |
| **X11 全屏 / 音频 / 手柄** | 实车 X11 `1920x1200@60Hz`（无 `MIT-SHM` 扩展）；音频方面 `/dev/snd` + ALSA + PipeWire 并存，此前实测 `OpenClonk` 经 `run_as_tesla`（保留 `video/audio/input/pipewire` 组）+ `plughw:0,0` 稳定出声；11 个虚拟 `teslakeyboard` 占用了 `/dev/input/js0..js10`。 | **需实测**：① X11 无 `MIT-SHM` 时的全屏表现；② Wine `winealsa.drv` / `winepulse` 与车机 PipeWire 实音输出；③ 接入实体手柄后的 XInput/SDL2 映射及避开 11 个虚拟键盘。 |
| **挂载限制（实车已知）** | `/opt/games/usr` 挂载 `noexec,nosymfollow`；`/tmp`（7.6G）与 `/mnt/steam`（27.5G）支持 `exec`。 | UE4 游戏主体（`.pak` 等大文件）可放 `/opt/games/usr`，Wine/DXVK/可执行文件需放 `/mnt/steam` 或 `/tmp`。 |

---

## 三、本地隔离环境现状

- **已就绪**：
  - `runtime/wine/prebuilt/wine-11.0-amd64`（纯 64 位 Wine 11.0）
  - `runtime/dxvk/dxvk-2.7.1/x64/`（`d3d11.dll`, `dxgi.dll`, `d3d10core.dll`, `d3d9.dll`, `d3d8.dll`）
  - `runtime/dxvk/dxvk-3.2.1/x64/`
  - PE 架构与依赖审计脚本：[audit-win-game.py](file:///home/wubin/github/GamePlay-Tesla/scripts/audit-win-game.py)
- **当前阻塞（等待游戏文件）**：
  - *Inertia*（`666330`）为付费游戏，当前开发机上尚未发现其 Windows 安装目录或 `steamcmd`。

---

## 四、下一步执行步骤（本地优先，暂不触碰实车）

1. 在你已拥有正版的 PC/Steam 环境将 **Inertia (`666330`)** 的 Windows 安装目录拷入本地隔离路径（例如 `experiments/games/inertia/tmp/game/`，已匹配 `.gitignore`，不会提交任何版权文件）。
2. 运行 [audit-win-game.py](file:///home/wubin/github/GamePlay-Tesla/scripts/audit-win-game.py) 逐文件扫描全部 `.exe`/`.dll` 的 PE 架构（区分 `x86_64` 与遗留 `x86-32`）、D3D11 / `steam_api64.dll` / `XInput` / `vcruntime` 依赖与实际磁盘体积。
3. 在本地独立 `WINEPREFIX` 下用 `wine-11.0-amd64` + `dxvk-2.7.1` / `dxvk-3.2.1` 完成首次启动、全屏、音频、手柄与稳定性验证。
4. 本地验证通过并形成完整报告后，再向你申请授权执行实车部署与测试。
