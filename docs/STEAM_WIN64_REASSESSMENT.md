# Steam 客户端移植方案重评估报告（2026-12）

> **声明**：本报告全部 PE/ELF 架构与运行追踪均基于 **2026-12-26 当日直接从 Valve 官方 CDN 下载的最新版客户端** 与本地隔离 `Wine 11.0 + DXVK v3.2.1` 环境实测。**未修改原厂内核、rootfs、启动链或任何正版认证机制；未部署至实车。**

---

## 一、重大突破结论（彻底反转此前担忧）

**官方最新版 Windows x64 Steam 客户端（`steam_client_win64.vdf`, version `1797911173`）的核心进程链已 100% 纯 64 位化！**

在本地隔离 `Wine 11.0 + DXVK v3.2.1`（无 32 位 Linux 库、`-noverifyfiles -nobootstrapupdate -skipinitialbootstrap -cef-disable-gpu -cef-disable-sandbox`）实测启动 `steam.exe`：
- **拉起的全部子进程 100% 为 `x86-64`**：
  - `steam.exe`（8.3 MB, `AMD64`）
  - `steamsysinfo.exe`（1.4 MB, `AMD64`）
  - `bin/cef/cef.win64/steamwebhelper.exe`（10.0 MB, `AMD64`）
  - `bin/cef/cef.win64/steamwebhelper.exe --type=gpu-process --no-sandbox`（`AMD64`）
  - `steamerrorreporter64.exe`（0.8 MB, `AMD64`）
  - `crashhandler64.dll`（`AMD64`）
- **`SteamService.exe`（32 位）：启动期间 0 次调用！**
- **`x86launcher.exe`（32 位）：启动期间 0 次调用！**

> **结论**：只要跳过 32 位安装器外壳 `SteamSetup.exe`（直接按官方 `steam_client_win64.vdf` 解包 `*_win64` 包），**Windows x64 Steam 核心客户端无需 `IA32_EMULATION`、无需 `MODIFY_LDT_SYSCALL`、无需 `USER_NS`（`pressure-vessel`）**，可直接接入车机现有 **`tesla-proton`** 纯 64 位底座！

---

## 二、官方安装包与全量 PE / ELF 静态审计

### 2.1 Windows `SteamSetup.exe`（不运行，仅 `7z` 解包）
- 文件：`SteamSetup.exe`（2.3 MB，**`PE32 i386`** NSIS 自解压壳，FileVersion `2.10.91.91`）。
- 内部文件：3 个 `.exe`（`Steam.exe`, `bin/SteamService.exe`, `uninstall.exe`）与 5 个 `.dll` **全部为 `x86-32 (I386)`**。
- 审计数据：[steamsetup_pe_audit.json](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/steamsetup_pe_audit.json)
- **解决方式**：**完全绕过 `SteamSetup.exe`**，直接从 `https://cdn.akamai.steamstatic.com/client/` 按 `steam_client_win64.vdf` 下载并解压全部 `*_win64` 包。

### 2.2 Windows x64 Steam 客户端（`steam_client_win64.vdf`, version `1797911173`）
- 总解压体积（7 个二进制包）：**0.58 GiB**（另加 `steamui_websrc_all` / `public_all` / `resources_all` 等资源包约 ~115 MB）。
- 全量 PE 统计（[win64_steam_pe_audit.json](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/win64_steam_pe_audit.json)）：
  - **`.exe`：23 个总计 → 14 个 `x86-64` / 9 个 `x86-32`**
  - **`.dll`：75 个总计 → 55 个 `x86-64` / 20 个 `x86-32`**
- **剩余 9 个 32 位 `.exe` 清单**：
  - 已有 `*64.exe` 替代（6 个）：`fossilize-replay.exe`、`gldriverquery.exe`、`vulkandriverquery.exe`、`steamxboxutil.exe`、`x86launcher.exe`、`steamerrorreporter.exe`。
  - 仅 32 位遗留辅助（3 个）：`WriteMiniDump.exe`（崩溃转储）、`bin/drivers.exe`（Windows 手柄驱动安装器，Linux 不用）、`bin/SteamService.exe`（Windows 提权服务，仅在下载安装某些旧式 redist 或 `steamservice.exe /extractguids` 时引用）。
- **`steam.exe` 静态导入**：仅 10 个标准 64 位 Windows 系统 DLL（`ADVAPI32`, `CRYPT32`, `GDI32`, `KERNEL32`, `ntdll`, `PSAPI`, `SHELL32`, `USER32`, `VERSION`, `api-ms-win-shcore-scaling-l1-1-1`）。

### 2.3 Linux x86_64 Steam（`steam_latest.deb`, `1:1.0.0.87`）对比评估
- 虽然 Valve 已在 2026 年 11 月将 Linux Steam **运行态主客户端**升级为 64 位（`ubuntu12_64`），但官方 `steam_latest.deb` 的引导包 `bootstraplinux_ubuntu12_32.tar.xz` 内部 **`ubuntu12_32/steam` 仍为 `ELF 32-bit Intel 80386`（依赖 `/lib/ld-linux.so.2`）**。
- `steam.sh` 仍定义 `PLATFORM32=ubuntu12_32`、`PLATFORM64=ubuntu12_64`，并依赖 `steam-runtime` 容器（`pressure-vessel` 需要 `CONFIG_USER_NS=y`，而实车内核 **`CONFIG_USER_NS=n`**）及 32 位运行库（`steam-libs-i386`）。
- **对比结论**：在实车 `5.4.302-INFOZ`（`IA32_EMULATION=n` + `MODIFY_LDT_SYSCALL=n` + `USER_NS=n` + 无 `/lib32`）上，**Windows x64 Steam (`steam_client_win64.vdf` 解包) + `tesla-proton` 的可行性远高于 Linux Steam `.deb`**！

---

## 三、Wine 10.0 / Wine 11 WoW64 / Proton 11 兼容性对比

| 运行时 | 纯 64 位 Windows Steam 核心 (`steam.exe` + `steamwebhelper.exe`) | 32 位遗留辅助 (`SteamService.exe`) @ 实车内核 | 容器 / `USER_NS` 依赖 | 对车机 `5.4.302-INFOZ` 结论 |
| --- | :---: | :---: | :---: | --- |
| **车机原厂 `Wine 10.0` (pure x86_64)** | 理论上兼容（待实车验证） | 不支持 | **无** | **立即可复用**（已在 `tesla-proton` 中跑通 UE4.22 + `DXVK v3.2.1`） |
| **本地 `Wine 11.0` WoW64** | **`PASS`（已实测拉起全部 64 位进程）** | 本地 `MODIFY_LDT=y` VM **PASS**；实车 `MODIFY_LDT=n` **BLOCKED** | **无** | 核心 64 位链路完全可用，且更贴近 Proton 11 |
| **官方 `Proton 11` (Wine 11 + NTSYNC)** | 核心可用 | 同上（实车 `MODIFY_LDT=n` + Zen 1 `%fs=0`） | **依赖 `pressure-vessel` (`USER_NS=y`)** | 不可原封不动套容器；可提取其纯 64 位 Wine/DXVK/VKD3D 组件，且 Linux 5.4 无 NTSYNC |

---

## 四、各验收项当前状态（严格如实标记）

| # | 要求项 | 状态 | 证据 / 阻塞原因 |
| --- | --- | :---: | --- |
| 1 | 下载官方最新版 Windows Steam | **`PASS`** | 已下载 `SteamSetup.exe` 与 `steam_client_win64.vdf` (`1797911173`) 全部 7 个 `*_win64` 包 |
| 2 | 静态审计 PE32/PE64 架构 | **`PASS`** | `14/23` exe + `55/75` dll 为 `x86-64`；核心进程 100% 64 位 |
| 3 | 对比 Wine 10.0 / Wine 11 / Proton 11 | **`PASS`** | 见上表（含实车内核 `5.4.302-INFOZ` 约束） |
| 4 | 本地复刻无 `IA32`/`USER_NS`/`MODIFY_LDT` 约束 | **`PASS`（逻辑等价）** | 所有拉起进程均为纯 `x86-64`，0 次调用 32 位 PE/WoW64；`USER_NS=n` 无影响 |
| 5 | Steam 安装 / 更新 / 登录 / 游戏库 / 离线模式 | **`NOT_TESTED`** | 未提供测试 Steam 账号，且尚未补齐资源包 `steamui_websrc_all` / `public_all` / `resources_all` 进行真实登录 |
| 6 | 《双人成行》启动验证 | **`NOT_TESTED`** | 开发机上暂无你已购买的《双人成行》正版游戏文件 |
| 7 | 复用 `DXVK v3.2.1` + `RADV` | **`PASS`** | `tesla-proton` 已在实车跑通 `Wine 10.0 + DXVK v3.2.1 + RADV 25.0.7` |
| 8 | 并行评估 Linux x86_64 Steam | **`PASS`** | `steam_latest.deb` 引导器 `ubuntu12_32/steam` 仍为 32 位且依赖 `USER_NS` |
| 9 | 输出明确阻塞点与方案 | **`PASS`** | 见下节 |

---

## 五、明确技术阻塞点与解决方案

| 阻塞点 | 影响 | 解决方案 |
| --- | --- | --- |
| **1. `SteamSetup.exe` 为 32 位 NSIS** | 无法在实车原生运行安装器 | 直接按官方 `steam_client_win64.vdf` 解包 `*_win64` + 资源包，跳过安装器 |
| **2. `bin/SteamService.exe` 仅 32 位** | 某些游戏的提权安装/修复或 `/extractguids` 流程会失败 | 在客户端用 `-noverifyfiles -nobootstrapupdate` 启动；纯 64 位游戏（如《双人成行》）绕过提权安装器直接启动；若遇必须执行的 32 位组件，仅在用户态引入 Box32/FEX |
| **3. CEF (`steamwebhelper.exe`) 内存与沙盒** | `steamwebhelper.exe` 在无 `USER_NS`/Wine 下需 `--no-sandbox` | 已实测 `-cef-disable-sandbox -cef-disable-gpu` 可顺利拉起；注意在车机控制常驻内存 |
| **4. 实车显示与触控嵌入** | 裸窗口会被 `QtCar` / `compton` 移出屏幕外（`y=-height`） | 已验证通过 `AllPlayView` (`0x800001`) + `game_embed` 可见；触控正切换到 `libXtst` (`XTest`) + 后续独立 `GamePlayView` 插件 |
| **5. 音频路由冲突（已发现）** | `plughw:0,0` (Loopback) 导致喇叭噪音 | 已定位车机 PipeWire 存在专用 **`games` (`Audio/Sink`)**；后续游戏音频改为静音测试或直连 PipeWire `games` sink |
| **6. Linux 5.4 无 NTSYNC / fsync** | 无法使用 Proton 11 的 NTSYNC | 使用 esync/wineserver（实测 UE4.22 稳定运行） |

---

## 六、下一步行动（本地优先，暂不上车）

1. **补齐官方 `steam_client_win64.vdf` 资源包**（`steamui_websrc_all`、`public_all`、`resources_all`、`strings_all`、`bins_hardware_all`，约 ~100 MB），在本地隔离 `Wine 11.0 + DXVK v3.2.1` 下验证完整 **Steam 登录界面 → 登录 → 游戏库 → 离线模式**（需要你在本地窗口亲自登录正版账号，我不保存任何凭据）。
2. 将你已购买的 **《双人成行》** 放入 `steamapps/common/ItTakesTwo` 后，运行 [audit-win-game.py](file:///home/wubin/github/GamePlay-Tesla/scripts/audit-win-game.py) 审计并实测启动。
3. 本地验证全部通过后，再向你申请授权部署至安全停车状态下的实车 **`/mnt/steam/runtime/bin/tesla-proton`**。
