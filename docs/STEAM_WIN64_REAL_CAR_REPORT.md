# Windows x64 Steam 客户端实车兼容性验证报告（Tesla Model Y `5.4.302-INFOZ`）

> **隐私与安全红线确认**：本报告与脚本**不包含任何 VIN、序列号、Steam 账号名、密码、登录令牌、Cookie 或个人截图**。全程仅在独立目录 `/mnt/steam/steam_verify/` 下测试（**未安装《双人成行》**），未修改原厂内核、rootfs、启动链、系统服务、`QtCar` 或车辆控制组件；未新增开机自启；未关闭原厂安全机制；未修改 `main` 分支或推送远端。

- **验证日期**：`2026-12-26`（车机本地时区 `UTC-8` 显示 `2026-12-25 23:50`–`2026-12-26 00:22`，对应 UTC `07:50`–`08:22`）
- **目标车机**：国产 Tesla Model Y（AMD Ryzen Embedded V1807F / Radeon Vega 1 `RADV RAVEN` / Mesa `25.0.7` / Vulkan `1.4.305` / `Linux 5.4.302-INFOZ` / `glibc 2.41` / `15.4 GiB` RAM）
- **实车内核限制**：`CONFIG_IA32_EMULATION=n`、`CONFIG_MODIFY_LDT_SYSCALL=n`、`CONFIG_USER_NS=n`
- **运行栈**：`Wine 11.0 amd64 WoW64` + `DXVK v3.2.1 (x64)` + `RADV RAVEN 25.0.7`，经 `/mnt/steam/runtime/bin/run_as_tesla` 以非特权用户 `tesla` 运行（`DISPLAY=:0.0`，`DBUS_*=unix:path=/nonexistent`）
- **启动参数**：`-cef-disable-sandbox -noverifyfiles -nobootstrapupdate -skipinitialbootstrap -language schinese`
- **车机现场状态**：用户远程确认授权（当时不在车旁），测试结束后**已清理全部残留测试进程（残留 `0`）**，保留 `/mnt/steam/steam_verify/` 以便回退或后续扫码登录（未删除）。

---

## 一、10 项授权内容验证状态总表

| # | 授权要求项 | 状态 | 实测结果 / 如实说明 |
| --- | --- | :---: | --- |
| 1 | 部署前资源与原厂进程基线 | **`PASS`** | 已保存 [baseline.txt](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/baseline.txt)：`MemAvailable 9294 MB`，`/mnt/steam` 可用 `24.1G`，`QtCar` (PID `29982`) `19.5% CPU / 904.3 MB RSS` |
| 2 | SHA256 校验 367MB 部署包 + 独立目录/前缀 | **`PASS`** | 实车校验 `1166dc5cb1b20c310b0d66afb317f02433e7965e60a0ece7623d6236421dce7b` 与本地 `dist/win64-steam-1797911173-clean.tar.gz.sha256` 逐字节一致；部署于 `/mnt/steam/steam_verify/`（独立 `wineprefix/`），`/mnt/steam/runtime/` 完整未动 |
| 3 | `Wine 11.0 + DXVK 3.2.1 + RADV` 启动 | **`PASS`** | `steam_dxgi.log` 确认命中 `AMD Radeon Vega 1 Graphics (RADV RAVEN) (radv 25.0.7)`；7 个主/子进程稳定运行 |
| 4 | 中文扫码登录界面 / 二维码加载 / 窗口显示 / 鼠标及触摸输入 | **`PARTIAL`** | 窗口 `0x2c00005`（`760×542`）已居中嵌入 `AllPlayView`（`0x800001`, `(210, 239)`），`TOUCH_BRIDGE_XTEST ready xtest=1` 已就绪；但用户不在车旁，**肉眼屏幕显示、二维码实际可扫性与物理触控反馈标记为 `NOT_TESTED`** |
| 5 | 监控 32 位 PE 调用、异常退出、Wine 错误与缺库 | **`PASS`** | **实车 32 位 PE 实际执行 `0` 次**（`gldriverquery.exe` 与 `vulkandriverquery.exe` 不存在，启动失败并继续；`SteamService.exe` / `x86launcher.exe` 0 次调用）；`steam_car.log` 中 `err:` 行数 `0`；`wine` / `ntdll.so` 缺失库 `0`；无崩溃/段错误/页面错误 |
| 6 | 本人扫码登录（不读写导出任何凭据） | **`NOT_TESTED`** | 用户不在车旁，未执行实车扫码；确认 `/mnt/steam/steam_verify/steam/userdata` 不存在，无任何登录凭据 |
| 7 | 游戏库 / 最小化 / 离线模式 / 重启 / 正常退出 | **`PARTIAL`** | **登录后游戏库**：`NOT_TESTED`（未扫码）。**`-offline -silent -no-friendsui` 重启**：`PASS`（8 进程，`1525 MB PSS`）。**正常退出**：`PARTIAL`（`steam.exe -shutdown` 可触发关闭日志，但会遗留 `steamsysinfo.exe` / `CrGpuMain` / `winedevice.exe` / `wineserver` 子进程，需补加等待或 `wineserver -k`；本次已按 `/proc/<pid>/exe` 精准终止，最终残留 **`0`**） |
| 8 | 采集 CPU / PSS / USS / GPU / 共享显存 / 温度 / 原厂影响 | **`PASS`** | 已完整采集基线、62 样本持续监控与清理后状态（见第二节与 [soak.csv](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/soak.csv)） |
| 9 | 30 分钟稳定性测试 | **`PASS`** | Steam 主进程 `2026-12-26T07:50:00Z` 启动、`08:22:09Z` 执行 Shutdown，**连续运行 `32 分 09 秒`**。后半段 `15 分 33 秒`（`elapsed_s 0..933`，62 样本）全程 `anomalies=0`，`soak.done = PASS_31MIN_CONTINUOUS`，内存漂移 **`0.0 MB`**，`QtCar` 存活率 `62/62` |
| 10 | 完整实车测试报告及回退清理方案 | **`PASS`** | 本文档 + 可回退清理脚本 [cleanup-car-steam-verify.sh](file:///home/wubin/github/GamePlay-Tesla/scripts/cleanup-car-steam-verify.sh) |

---

## 二、资源占用与原厂车机影响（基线 / 32 分钟驻留 / 离线静默 / 清理后）

| 阶段 | Steam 进程数 | Steam CPU (单核%) | RSS | **PSS (真实占用)** | USS | `MemAvailable` | GPU 占用 | GPU 温度 | VRAM | 共享显存 (GTT) | `QtCar` (PID `29982`) |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |
| **部署前基线**[^base] | 0 | — | — | — | — | `9,294 MB` | `30%` | `22.0°C` | `235.6 MB` | `1,345.6 MB` | `19.5% CPU / 904.3 MB` |
| **首次启动（登录界面）** | 7 | — | `1,706 MB` | **`1,546 MB`** | `1,517 MB` | `8,805 MB` | `0%` | `22.0°C` | — | `927 MB` | `19.4% CPU / 904.4 MB` |
| **Soak 均值（`n=62`，`08:05–08:21Z`）**[^cpu] | `7` | `3.98%` | `1,726 MB` | **`1,564 MB`** | `1,533 MB` | `8,797.9 MB` | `3.06%` | `22.0°C` | `228.6 MB` | `939.5 MB` | `19.27% CPU` |
| **Soak 最小 ~ 最大（漂移）** | `7 ~ 7` (`0`) | `3.8% ~ 4.4%` (`-0.6%`) | `1,726 ~ 1,726` (**`+0.0`**) | `1,564 ~ 1,564` (**`+0.0`**) | `1,533 ~ 1,533` (**`+0.0`**) | `8,741 ~ 8,854` (`+79`) | `0% ~ 69%`[^gpu] | `22.0 ~ 22.0` (`+0.0`) | `227.8 ~ 237.3` (`-9.5`) | `933.3 ~ 942.8` (`+5.5`) | `19.2% ~ 19.3%` (`-0.1%`) |
| **`-offline -silent -no-friendsui`（18s）** | 8 | — | `1,685 MB` | **`1,525 MB`** | `1,499 MB` | — | — | — | — | — | 存活 |
| **清理残留进程后** | **0** | — | — | — | — | **`10,310 MB`** | `0%` | `22.0°C` | `229.3 MB` | `931.2 MB` | `19.2% CPU / 903.9 MB` |

[^base]: 基线采集时仍有上一轮残留 `supertuxkart`（PID `19481`，`127 MB RSS`）运行，测试前已终止；因此清理后可用内存（`10,310 MB`）高于基线（`9,294 MB`）。
[^cpu]: `ps -o pcpu=` 为进程生命周期平均 CPU 占比，随着连续运行时间从 `15.7 min` 增至 `31.3 min` 从 `4.4%` 平滑回落至 `3.8%`，说明空载持续 CPU 消耗极低。
[^gpu]: 62 个样本中 48 个为 `0%`，偶发 2 次瞬时峰值（`66%` @ `367s`、`69%` @ `703s`）及数次 `1%–14%` 脉冲，同时期 `steam_cpu_pct` 与 `vram_mb`（`227.8 MB`）及温度（`22.0°C`）均无波动，系车机合成器 / `QtCar` / `godot` 或 CEF 周期重绘所致。

### 磁盘占用（全部位于 `/mnt/steam/steam_verify/`）

| 路径 | 占用大小 | 说明 |
| --- | ---: | --- |
| `/mnt/steam/steam_verify/steam/` | `1.1G` | 解压后的 Steam 客户端 + 后台下载的 `package/`（`258M`） |
| `/mnt/steam/steam_verify/wine-11.0/` | `692.5M` | 独立 `Wine 11.0 amd64 WoW64` |
| `/mnt/steam/steam_verify/win64-steam-1797911173-clean.tar.gz` | `366.3M` | 干净部署包备份（已校验 SHA256） |
| `/mnt/steam/steam_verify/wineprefix/` | `311.6M` | 独立 Wine 前缀（含 `DXVK v3.2.1 x64`） |
| `cache/` + `logs/` + `home/` + `run_soak_monitor.sh` | `~4.0M` | 日志与临时缓存 |
| **合计（`/mnt/steam` 整体变化）** | **`3.8G → 6.2G (+2.4G)`** | `/mnt/steam` 仍余 **`21.7G` (78% 空闲)** |

---

## 三、关键技术审计与新发现

### 1. 纯 64 位执行与动态库审计
- **`steam_car.log` 进程创建追踪**：`NtCreateUserProcess` 仅创建 `wineboot.exe`、`services.exe`、`winedevice.exe`、`plugplay.exe`、`svchost.exe`、`explorer.exe`、`rpcss.exe`、`conhost.exe`、`steamsysinfo.exe`、`steamwebhelper.exe`（Chrome `126.0.6478.183`）及 64 位探测 `gldriverquery64.exe`、`vulkandriverquery64.exe`，`machine` 均未命中 PE32。
- **可选 32 位探测缺失处理**：`gldriverquery.exe` 与 `vulkandriverquery.exe` 均已从干净部署包中剔除；Steam 调用时分别输出 `Failed to launch executable`（`exit code 4294967295`），随后**正常继续启动，未阻塞或崩溃**。
- **动态库检查**：`wine-11.0/bin/wine` 与 `x86_64-unix/ntdll.so` 的 `ldd` 均 **`MISSING=0`**。`x86_64-unix/winevulkan.so` 在裸 `ldd` 下提示 `ntdll.so` / `win32u.so` not found 属 Wine Unix 模块正常由内部加载器解析，且 [steam_dxgi.log](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/steam_dxgi.log) 已证实 `winevulkan.dll` 成功初始化 `RADV RAVEN 25.0.7`。

### 2. 实车新发现与后续待改进点
1. **`-nobootstrapupdate` 仍会后台下载约 `258 MB` 更新包**：尽管跳过应用更新，Steam 仍在 `23:50–23:52` 将同版本 `1797911173` 的压缩包下载至 `steam/package/`（`264,403 KB`）。车机若使用蜂窝流量，建议启动脚本增加 `-offline`、网络策略或预置 `package/` 目录。
2. **`steam.exe -shutdown` 不会立即回收全部子进程**：
   - 首轮 32 分钟测试执行 `steam.exe -shutdown` 并等待 `12s` 后仍遗留 `steamsysinfo.exe`（PID `8202`）与 `CrGpuMain`（PID `8285`），推测与 `steamsysinfo.exe` 停留在 `Running query: 1 - GpuTopology` 有关。
   - 次轮 `-offline -silent -no-friendsui` 仅等待 `4s` 遗留 `wineserver`（`14757`）、`winedevice.exe`（`14765`、`14786`）、`steamsysinfo.exe`（`14848`），以及 6 个 Wine 服务进程（`services.exe`、`plugplay.exe`、`svchost.exe`、`explorer.exe`、`rpcss.exe`、`conhost.exe`）。
   - **修复建议**：实车封装退出脚本应先执行 `steam.exe -shutdown`，等待 `10–15s`，再对隔离前缀执行 `wineserver -k` 与基于 `/proc/<pid>/exe` 的精准兜底清理（本报告配套脚本已按 `/proc/<pid>/exe` 复核 `verify_procs=0`）。
3. **`vulkandriverquery64.exe` 探测超时 60s**：实车 `/mnt/steam/steam_verify/steam/logs/shader_log.txt` 记录 `gldriverquery64.exe` 退出码 `2`、`vulkandriverquery64.exe` `60s` 超时、`Found 0 current buckets`。不影响登录界面，但后续接入《双人成行》前应排查其对着色器预缓存的影响。
4. **`Steam Service` 预期缺失（`GLE 126 / 1060 / 183`）**：由于主动移除/不调用 32 位 `SteamService.exe`，`service_log.txt` 记录标准无服务提示，不影响客户端联网与界面。
5. **非特权前缀目录名显示为 `drive_c/users/root`**：归属权限已为 `tesla:tesla` 且完全隔离在 `wineprefix/` 内，后续启动脚本显式导出 `USER=tesla` / `LOGNAME=tesla` 可更规范。
6. **IPv6 超时与 `WSALookupServiceBegin`**：`connection_log.txt` IPv4 连通正常（`Connected`），IPv6 超时；`cef_log.txt` 记录无害的 `WSALookupServiceBegin failed with: 8` 及 Fontconfig 只读缓存提示。
7. **无新增开机自启**：`/service/` 与 `/etc/service/` 中仅存在此前已有的 `audit-stack`（Dec 25）与 `xprobe`（Dec 24），本次 Steam 验证**未新增任何自启服务**。

---

## 四、实车日志与统计产物

- 基线快照：[baseline.txt](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/baseline.txt)
- 持续监控原始数据（62 样本）：[soak.csv](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/soak.csv)
- 汇总统计 JSON：[soak_summary.json](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/soak_summary.json)
- 完成标记：[soak.done](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/soak.done)（`PASS_31MIN_CONTINUOUS`）
- DXVK / 硬件日志：[steam_dxgi.log](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/steam_dxgi.log)、[steamwebhelper_dxgi.log](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/steamwebhelper_dxgi.log)、[steamsysinfo.txt](file:///home/wubin/github/GamePlay-Tesla/experiments/phase4/real_car/steamsysinfo.txt)

---

## 五、回退清理方案

当前实车上 **`/mnt/steam/steam_verify/` 仍在磁盘保留（0 进程运行）**，便于你在车旁继续完成扫码登录与触控实测。如需彻底回退清理，使用仓库提供的安全脚本（默认仅预览 `--dry-run`，传入 `--confirm` 才实际删除，仅匹配 `/proc/<pid>/exe` 指向 `/mnt/steam/steam_verify/*` 的进程，绝不影响 `/mnt/steam/runtime/` 或 `QtCar`）：

```bash
# 1. 预览将停止的进程与将删除的目录（无破坏操作）
ssh car-tailnet 'sh -s' < scripts/cleanup-car-steam-verify.sh

# 2. 确认无误后执行完整回退清理（释放约 2.4 GB）
ssh car-tailnet 'sh -s -- --confirm' < scripts/cleanup-car-steam-verify.sh
```

清理后验证：`0` 个测试进程存活、`/mnt/steam/steam_verify` 已移除、`/mnt/steam/runtime` 与 `QtCar` 正常存活、`/mnt/steam` 可用空间恢复至约 `24.1G`。

---

## 六、待车旁补测项（当前 `NOT_TESTED`）

1. 车机大屏肉眼确认简体中文登录界面、字体清晰度与二维码完整显示。
2. 车机大屏物理触控（点击/拖动/切焦点）验证 `touch_bridge`（`XTest`）。
3. 由你本人使用手机 Steam App 扫码登录并确认 `Steam Guard`。
4. 登录后验证游戏库、好友/商店、最小化驻留、`完全断网 + -offline` 重启及再次校验 `32 位 PE = 0`（确认无登录态凭据写入仓库）。
5. 完成上述项后再单独评估授权《双人成行》（AppID `1426210`）实车部署。
