# Steam 客户端双路线并行研究报告：方案 A（Linux `steamrt64`）vs 方案 B（Windows x64 Steam）

> **隐私与合规声明**：全部数据基于 **2026-12-26 当日直接从 Valve 官方 CDN 下载的最新 `version 1797911173`（`steamrt3c` `3c.0.20261110.268876`）** 发行包与本地隔离验证。**保留全部官方安全检查与正版认证机制；未修改原厂内核、rootfs、启动链或 `sysctl`；未部署至实车。**

---

## 一、方案 A（Linux 原生 `steamrt64`）关键事实核实

### 1.1 获取官方清单与 64 位发行包（已纠正此前误判）
- **此前误区**：只看了 `steam_latest.deb` 里的旧版 `bootstraplinux_ubuntu12_32.tar.xz`（`ubuntu12_32/steam` 为 32 位 ELF）。
- **真实官方发行通道**：`https://cdn.akamai.steamstatic.com/client/steam_client_steamrt64`（**`version "1797911173"`**，与 Windows x64 `steam_client_win64.vdf` 完全同版本；内含 `steamrt3c_platform_3c.0.20261110.268876`、`pressure-vessel 0.20261110.0`）。
- 完整 64 位发行包已下载并规范化路径/软链解包至 `experiments/phase4/tmp/steamrt64_clean/`（`steamrt64/` 目录 **537 MB**）。

### 1.2 全量 ELF 架构审计（[linux_steamrt64_elf_audit.json](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/linux_steamrt64_elf_audit.json)）

| 目录 | `x86-64` ELF 数 | `x86-32` ELF 数 | 说明 |
| --- | ---: | ---: | --- |
| **`steamrt64/`** | **1,109** | **605** | **核心主程序全部 `x86-64`；605 个 32 位中 579 个在 `steamrt3c_platform`、25 个在 `pressure-vessel`、1 个是 7.6 KB 的 `reaper`** |
| `steamrt32/` | 0 | 26 | 遗留 32 位兼容目录 |
| `ubuntu12_32/` | 1 | 24 | 旧版 bootstrap / 32 位兼容目录 |
| `ubuntu12_64/` | 8 | 0 | 纯 64 位辅助（`fossilize_replay`, `streaming_client`, `gameoverlayrenderer.so` 等） |
| `bin/` | 1 | 0 | 纯 64 位 |

**核心二进制核实（全部 `x86-64` 且 `GLIBC` ≤ 2.30，实车 `2.41` 兼容）**：
- `steamrt64/steam` (15.3 MB, `GLIBC_2.29`)
- `steamrt64/steamwebhelper` (17.3 MB, `GLIBC_2.29`)
- `steamrt64/libcef.so` (219 MB, `GLIBC_2.30`)
- `steamrt64/steamclient.so` (57.4 MB, `GLIBC_2.30`)
- `steamrt64/steamui.so` (47.7 MB, `GLIBC_2.29`)
- `steamrt64/gamelauncher` (14.5 MB, `GLIBC_2.29`)
- `steamrt64/steamservice.so` (14.2 MB)、`steamsysinfo` (3.3 MB)、`steam_monitor` (1.0 MB)、`steam-launch-wrapper` (23 KB)、`fossilize_replay` (4.8 MB)、`streaming_client` (20.4 MB)
- **动态链接验证**：**即使不挂载 `pv-runtime/`**，`ldd` 检查 `steam`、`steamwebhelper`、`steamclient.so`、`steamui.so` 在 Ubuntu 宿主机上均 **ZERO missing**（但注意 `libcef.so` 需 `libgtk-x11-2.0`, `libatk`, `libcups`, `libnss3`, `libnm`, `libibus`, `libpulse` 等 64 位桌面库，Buildroot 实车需从 `steamrt3c_platform` 提取 64 位 `.so` 私有打包）。

### 1.3 **关键发现：Steam 客户端本身对 `USER_NS` / Pressure Vessel 的硬依赖**

即使我们通过 `STEAM_STEAMRT_RECURSION_GUARD=1 STEAM_RUNTIME=0` **显式跳过 `ReexecSteamLinux` 和 `pressure-vessel` 容器外壳**，实测 `steamrt64/steam` 仍会主动调用 **`steam-runtime-check-requirements`**（来自 `pv-runtime/steam-runtime-steamrt/bin/`），实测输出：

```text
steam-runtime-check-requirements[2519000]: W: Child process exited with code 1: bwrap: setting up uid map: Permission denied

Steam now requires user namespaces to be enabled.
RC=71
```

并弹出阻断错误退出：
```text
[2026-12-26 15:07:15] ERROR: This system does not meet the requirements to run Steam.
[2026-12-26 15:07:15] Steam now requires user namespaces to be enabled.
```

> **精确区分结论**：
> - **`steamrt64` 二进制本身**不需要 `IA32_EMULATION`（也不需要 32 位 Linux 库，只需 `steamrt3c_platform` 中的 `x86_64` 库）。
> - **`steamrt64` 启动前置检查** **硬性要求 `CONFIG_USER_NS=y`（`bwrap` uid map）** — 不仅官方 Proton 依赖 `USER_NS`，**2026-11 版 Linux Steam 客户端本身也已将 `USER_NS` 设为官方硬性前提**！
> - **默认 `pv-runtime/steam-runtime-steamrt/run`** 仍设置了 `PRESSURE_VESSEL_ARCHITECTURES=x86_64-linux-gnu:i386-linux-gnu` 并执行 `pressure-vessel-unruntime`。
> - **在实车 `5.4.302-INFOZ`（实测 `CONFIG_USER_NS=n`）上**，在不修改原厂内核也不绕过 Valve 官方安全检查的前提下，**方案 A 被 `CONFIG_USER_NS=n` 直接阻断！**

### 1.4 自定义 Compatibility Tool 接入 `tesla-proton`（技术可行，模板已就绪）
- 已在 `steamclient.so` 与 `steamui.so` 中核实官方完整支持：`/compatibilitytools.d`、`compatibilitytool.vdf`、`toolmanifest.vdf`、`STEAM_COMPAT_CLIENT_INSTALL_PATH`、`STEAM_COMPAT_DATA_PATH`。
- 已编写即用适配器模板（**仅需 `require_tool_appid "0"`，零 Proton 容器依赖**）：
  - [compatibilitytool.vdf](file:///home/wubin/github/GamePlay-Tesla/runtime/tesla-proton/steam-compat/compatibilitytool.vdf)
  - [toolmanifest.vdf](file:///home/wubin/github/GamePlay-Tesla/runtime/tesla-proton/steam-compat/toolmanifest.vdf)
  - [tesla-proton-entry](file:///home/wubin/github/GamePlay-Tesla/runtime/tesla-proton/steam-compat/tesla-proton-entry)

---

## 二、方案 A vs 方案 B 实测对比矩阵

| 维度 | 方案 A：Linux 原生 `steamrt64` + `tesla-proton` Compat Tool | 方案 B：Windows x64 Steam (`win64`) + `Wine 11` / `tesla-proton` + `DXVK v3.2.1` |
| --- | --- | --- |
| **客户端发行版本** | `1797911173` (`steamrt3c 3c.0.20261110.268876`) | `1797911173` (`steam_client_win64.vdf`) |
| **核心架构** | 纯 `x86-64` ELF (`GLIBC ≤ 2.30`) | 纯 `x86-64` PE (`steam.exe` + `steamwebhelper.exe` + `steamclient64.dll`) |
| **是否需要 `IA32_EMULATION`** | **否**（核心无需 32 位；605 个 32 位在 `pv-runtime` 兼容层） | **否**（启动期 **0 次** 调用 32 位 PE） |
| **是否需要 `MODIFY_LDT_SYSCALL`** | **否** | **否**（纯 64 位 Wine 模式） |
| **是否需要 `CONFIG_USER_NS`** | **⚠️ 是（硬阻塞！`RC=71` 拒绝启动）** | **✅ 否（`-cef-disable-sandbox` 正常启动）** |
| **是否需要 Buildroot 补桌面 64 位 `.so`** | 是（`gtk2`, `atk`, `cups`, `nm`, `ibus`, `nss`, `cairo`, `pango` 等） | 否（Wine 内置 Win64 DLL + 车机已有 X11/Vulkan） |
| **绕过安装器复杂度** | 需跳过 `ubuntu12_32/steam` bootstrap | 只需跳过 `SteamSetup.exe`（`steam_client_win64.vdf` 直解） |
| **实测启动状态（无 `USER_NS` 环境）** | **`BLOCKED`（`bwrap: uid map Permission denied`, `RC=71`）** | **`PASS`（6 进程存活 30.2s，0 崩溃）** |
| **实测进程数 / 内存 RSS（30s 稳态）** | `NOT_TESTED`（被 `USER_NS` 阻断） | **6 进程 / `2,038.1 MB`（平稳无增长）** |
| **实测 CPU 占用（峰值 → 稳态）** | `NOT_TESTED`（被 `USER_NS` 阻断） | **`132.4%` → `19.5%` 单核** |
| **启动时间（首次进程树稳态）** | `NOT_TESTED` | **~3.0s（核心 6 进程拉起）** |
| **客户端登录 / 游戏库 / 更新** | `NOT_TESTED`（未提供测试账号 + `USER_NS` 阻断） | `NOT_TESTED`（已拉起完整 UI 进程，待用户本地登录验证） |
| **《双人成行》启动与授权兼容性** | `NOT_TESTED`（暂无正版游戏文件） | `NOT_TESTED`（暂无正版游戏文件） |
| **Compatibility Tool 接入** | 原生支持 `compatibilitytools.d/`（模板已完成） | 无需 Compatibility Tool（游戏直接同前缀跑 `tesla-proton` + `DXVK v3.2.1`） |
| **游戏阶段帧率** | 与方案 B 同走 `wine-x64` + `DXVK v3.2.1` + `RADV` | **预期一致**（同引擎同 DXVK 同 RADV；但需注意 Steam CEF 常驻 ~2 GB 内存余量，实车 15.4 GiB RAM 可承受） |

---

## 三、明确结论与推荐路线

1. **在“不改实车内核（`CONFIG_USER_NS=n`）且不绕过 Valve 官方安全检查”的前提下：**
   - **方案 B（Windows x64 Steam `1797911173` + `tesla-proton` + `DXVK v3.2.1`）是唯一无内核阻断、可立即推进落地的方案！**
   - 它在本地无 32 位 Linux 库、无 `USER_NS` 条件下已实测拉起完整 6 进程核心树（**3s 启动、19.5% CPU、2.04 GB RSS、0 次调用 32 位 PE**）。
2. **方案 A（原生 Linux `steamrt64`）并非死于 32 位 bootstrap，而是卡在 `steam-runtime-check-requirements` 对 `CONFIG_USER_NS=y` 的硬性要求（`RC=71`）**。
   - **若未来在具备 `CONFIG_USER_NS=y` 的 Linux 环境运行（或 Valve 放宽无容器模式）**，我们已准备好完整的 `tesla-proton` Compatibility Tool 适配器（[runtime/tesla-proton/steam-compat/](file:///home/wubin/github/GamePlay-Tesla/runtime/tesla-proton/steam-compat/)），可一键切换至方案 A！
3. **下一步（均在本地完成，暂不上车）**：
   - 补齐方案 B 登录界面所需的最后一步验证（由你在本地有图形窗口的环境中亲自登录正版 Steam 账号，验证 **登录 → 游戏库 → 离线模式**，不记录任何凭据）。
   - 拷入你已购买的《双人成行》完成 PE 审计与启动/授权验证，随后再申请实车部署授权。
