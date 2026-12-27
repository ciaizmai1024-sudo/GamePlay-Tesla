# 《双人成行》（AppID `1426210`）U 盘下载与静态审计报告（真车预检）

> **隐私与合规确认**：本报告与 JSON 审计文件**不包含任何 Steam 账号名、SteamID、JWT、密码、令牌、Cookie、VIN 或个人截图**。本机（`experiments/phase4/tmp/win64_steam_clean/`）与车机（`/mnt/steam/steam_verify/steam/`）的 Steam 登录凭证均按要求**完整保留在原位**，未打包或提交至仓库。

---

## 一、下载与校验结果（`PASS`）

- **目标游戏**：`It Takes Two`（Steam AppID **`1426210`**，Depot **`1426211`**，BuildID **`26237470`**）
- **下载节点**：**中国 - 南京（`CellID 200`）**
  - `st.dl.eccdnx.com`（江苏电信）
  - `dl.steam.clngaa.com`（江苏移动）
  - `xz.pphimalayanrt.com`（江苏无锡/电信）
- **下载耗时与速率**：总计 **`1 小时 21 分钟`**，稳态速率 **`~70–93 Mbps`（`9–11.5 MB/s`）**
- **完整性校验**：
  - `StateFlags = "4"`（`Fully Installed`），`UpdateResult = "0"`（`No Error`）
  - `BytesDownloaded = 47,549,798,464 / 47,549,798,464`（`47.55 GB`）
  - `SizeOnDisk = 48,306,095,150`（**`44.99 GiB` / `48.31 GB`**，`6,504` 文件全部 commit 完成）
  - `downloading/` 目录已清空；前置组件 `AppID 228980`（Steamworks Common Redistributables）已 `Fully Installed`
- **U 盘状态（`TESLADRIVE`，`/dev/sdb1`，`116G exFAT`）**：
  - 仅清理了滚动录像 `TeslaCam/RecentClips/*.mp4`（释放 `22G`）
  - 完整保留：`SavedClips`（`8.2G`）、`SentryClips`（`12G`）、`backup-2026-12-22`（`34G`）、`nvme0n1-2026.26.200.11.img.gz`（`7.3G`）、`allplay-debug`、`audit_out`
  - 下载后：`106G Used / 9.5G Avail`（`92%`）
  - 目录结构：
    ```text
    /SteamLibrary/
    ├── libraryfolder.vdf
    └── steamapps/
        ├── appmanifest_1426210.acf
        └── common/ItTakesTwo/
            ├── steam_appid.txt        (1426210)
            ├── Engine/                (23M)
            ├── Support/               (3.9M, 仅 Help/协议 HTML/RTF)
            └── Nuts/                  (46G, UE4.26 Win64 主体 + Paks)
    ```
  - 刷盘状态：本机 Steam 已优雅 `-shutdown` 退出，已执行 `sync` 并安全卸载（可随时拔盘插车机）。

---

## 二、静态 PE32/PE64 与依赖审计（**重大利好：`18/18` 纯 64 位，无第三方启动器！**）

审计产物：[pe_audit.json](file:///home/wubin/github/GamePlay-Tesla/experiments/games/ittakestwo/pe_audit.json)

### 1. 架构汇总

| 类别 | 总数 | **x86-64 (PE64)** | x86-32 (PE32) | 结论 |
| --- | ---: | ---: | ---: | :---: |
| `.exe` | **1** | **1** (`ItTakesTwo.exe`, `127.53 MB`) | **0** | **`PASS`** |
| `.dll` | **17** | **17** | **0** | **`PASS`** |
| **合计** | **18** | **18 (100%)** | **0 (0%)** | **完全兼容纯 64 位底座** |

全部 18 个 PE 文件列表（均为 `0x8664`）：
- 主程序：`Nuts/Binaries/Win64/ItTakesTwo.exe`（`127.53 MB`）
- Steam / 手柄：`Nuts/Binaries/Win64/steam_api64.dll`（`0.28 MB`）、`Nuts/Binaries/Win64/libScePad.dll`（`0.16 MB`，PlayStation 手柄支持）
- 引擎 / 音频：`xaudio2_9redist.dll`（`0.81 MB`）、`libogg_64.dll`、`libvorbis_64.dll`、`libvorbisfile_64.dll`、`GFSDK_Aftermath_Lib.x64.dll`、`dbghelp.dll`
- 物理（PhysX3 / APEX / NvCloth）：`PhysX3_x64.dll`、`PhysX3Common_x64.dll`、`PhysX3Cooking_x64.dll`、`PxFoundation_x64.dll`、`PxPvdSDK_x64.dll`、`ApexFramework_x64.dll`、`APEX_Clothing_x64.dll`、`APEX_Legacy_x64.dll`、`NvCloth_x64.dll`

### 2. 引擎、图形、音频与反作弊/启动器检查

| 检查项 | 静态审计结果 | 对实车 Tesla Model Y 的含义 |
| --- | --- | --- |
| **引擎版本** | **`++UE4+Release-4.26-CL-0`** | 与前期实车验证的 UE4.22（Manic Miners）同架构，DXVK 兼容性高 |
| **图形 API** | 硬导入 **`d3d11.dll`**、`d3d9.dll`、`dxgi.dll`、`D3DCOMPILER_43.dll`（无 `d3d12.dll` 硬导入） | 直接走实车已验证的 **`DXVK v3.2.1 + RADV RAVEN 25.0.7`** |
| **EA App / Origin 启动器** | **`NONE`**（`EADesktop` / `OriginThinSetup` / `link2ea` / `EASteamProxy` / `EAApp` 全无；仅保留联机 gRPC 字段名 `GetAuthForOriginPc` / `OriginPersonaIdentifier`） | **重大利好！** 新版 Steam Build `26237470` 已剥离 EA App 强制启动器；本地双人分屏可直接走 **`steam_api64.dll`（`SteamAPI_Init`）** 原生启动 |
| **反作弊 / DRM** | **`EAAntiCheat: NONE`**、**`denuvo: NONE`** | 无内核级反作弊阻塞，保留官方 Steam 正版认证 |
| **手柄支持** | 硬导入 **`XINPUT1_3.dll`** + 自带 **`libScePad.dll`** | 原生支持 Xbox / PS 手柄（本地双人分屏可直接测试） |
| **音频接口** | 硬导入 `DSOUND.dll`、`WINMM.dll`、`X3DAudio1_7.dll`、`XAPOFX1_5.dll` + 自带 `xaudio2_9redist.dll` | 实车需先静音（`WINEDLLOVERRIDES` 或 PipeWire `games` sink 适配，严禁打开 `plughw:0,0` 或单独重启 `/service/pipewire`） |
| **Wine 11.0 依赖覆盖** | `ItTakesTwo.exe` 导入的全部 **18/18** 关键系统 DLL 在 Wine 11.0 + DXVK v3.2.1 `system32/` 中**全部存在**（含 `msvcp140.dll`、`vcruntime140.dll`、`d3dcompiler_43.dll`、`xinput1_3.dll`、`x3daudio1_7.dll`、`xapofx1_5.dll`、`uiautomationcore.dll`） | **0 缺失 DLL**，开箱即可直接试启动 |

---

## 三、明早实车测试已知风险与注意事项

1. **内存预算（重点监控）**：
   - 车机总内存 `15.4 GiB`；Steam 登录后稳态占 `~2.38 GB PSS`（最小化/离线静默 `~1.53 GB PSS`），原厂 `QtCar` + 车机进程约占 `~6 GB`。
   - 实际留给《双人成行》+ RADV GTT 共享显存约 **`~7–8.5 GB`**。**强烈建议先用 `-silent -no-friendsui`（或低分辨率 `1280×720` / `960×540` 低画质）启动游戏**，并实时监控 `MemAvailable`（低于 `1.5 GB` 立即停止！）。
2. **`exFAT` U 盘挂载必须带 `exec` 权限**：
   - 车机内核已加载 `exfat` 模块（无 `ntfs-3g`）。
   - 插上 `TESLADRIVE` 后先用 `blkid` 确认设备名（**切勿误动 `TeslaCam` 原盘**），挂载到独立目录 `/mnt/steam/usb_games` 时务必确认无 `noexec`（否则 Wine `mmap(PROT_EXEC)` 会失败）。
   - 若 `TESLADRIVE` 本身还插着车机行车记录仪，注意：**游戏运行期间行车记录仪写入与游戏读盘不要争抢同一块 U 盘**（停车测试无妨，且当前只剩 `9.5G` 空闲）。
3. **车机遗留状态（按你要求未收尾，明早请留意）**：
   - 车机当前可能仍挂着 Tailscale **`macmini` exit node**、**`x11vnc`**（`127.0.0.1:5900`）与卡在 `LoadStart` 的旧 `Steam` 进程；明早测完记得恢复 `tailscale set --exit-node= --exit-node-allow-lan-access=false`。
   - 车机 `runmode_helper` 会在锁车/运行级切换时回收 `PPID=1` 的未知进程（测试请保持车机唤醒并挂 **P 档**）。
4. **音频与触控保护底线**：
   - 绝不单独执行 `sv restart /service/pipewire`；收尾复核 `pipewire`、`wireplumber` 双 `run`。
   - 若临时挂接 `touch_bridge` / `touch_bridge_wine` 接管 `_ALLPLAY_TOUCH_V1`，测试结束停车时执行 `sh /tmp/allplay-tesla/restart_media.sh` 并复核 `_ALLPLAY_TOUCH_V1` 所有权回到 `0x800001`。
5. **Steam 更新包与 `vulkandriverquery64.exe`**：
   - 本机刚才重启切「中国 - 南京」时顺便把 Steam 客户端更新到了 `1797911173` 完整版；车机 Steam 若用 `-nobootstrapupdate` 启动仍可避免中途自更新崩溃。
   - 如实车 `WINEDLLOVERRIDES` 建议：`d3d11=n,b;dxgi=n,b;d3d9=n,b;mscoree,mshtml=`。

---

## 四、明早真车测试执行步骤（挂 P 档后按顺序来）

1. **插盘识别与安全挂载**（确认设备为 `TESLADRIVE` / `UUID=EF6F-4CA2`）：
   ```bash
   ssh car-tailnet 'blkid | grep -i TESLADRIVE; mkdir -p /mnt/steam/usb_games'
   # 确认是 /dev/sdX1 后挂载（带 exec，且仅对 tesla 可读写）：
   # mount -o rw,exec,uid=$(id -u tesla),gid=$(id -g tesla),dmask=0022,fmask=0022 /dev/sdX1 /mnt/steam/usb_games
   ```
2. **清理旧的卡住 Steam 进程（保留 `userdata` 与 `loginusers.vdf`！）** 并以 `-silent -no-friendsui -cef-disable-gpu -cef-disable-sandbox -noverifyfiles -nobootstrapupdate -skipinitialbootstrap -language schinese` 启动 Steam。
3. **注册 U 盘库目录**：在 `/mnt/steam/steam_verify/steam/steamapps/libraryfolders.vdf` 添加 `"1"` → `Z:\mnt\steam\usb_games\SteamLibrary`（免重复下载直接识别 `AppID 1426210`）。
4. **首测启动参数**（先验证主菜单、Shader 编译、3D 场景与内存水位）：
   - 先用 `steam://rungameid/1426210` 启动（若需降低首帧显存压力，可加 `-windowed -ResX=1280 -ResY=720`）
   - 实时监控：`WINEDEBUG=+process`（确认 32 位 PE = `0`）、`DXVK_HUD=fps,memory,gpuload`、`ItTakesTwo` + `Steam` 的 `PSS/USS/RSS`、`MemAvailable`、`GPU%`、温度、GTT、`QtCar` 状态
5. **依次验证**：主菜单 → 过场动画 → 本地双人分屏（接手柄） → 3D 场景 FPS / 温度 → 存档 → 30 分钟稳定性。
6. **收尾复核**：停游戏 & Steam（保留登录凭证）→ 复核 `verify_procs=0` → 恢复 `tailscale set --exit-node=` → 复核 `pipewire` / `wireplumber` 双 `run` 与 `_ALLPLAY_TOUCH_V1 == 0x800001`。
