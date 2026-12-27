# 方案 B（Windows x64 Steam `1797911173` + Wine 11 + DXVK v3.2.1）本地完整功能验证报告

> **红线与隐私确认**：**未触碰实车**，未修改原厂内核、rootfs、启动链及车辆控制组件；保留 Valve 官方安全检查与正版认证机制；报告与部署包**不包含任何账号名、密码、登录令牌、Cookie 或个人截图**。

---

## 一、全部 10 项要求最终验证状态

| # | 要求项 | 状态 | 实测证据 / 如实说明 |
| --- | --- | :---: | --- |
| 1 | 完整可交互登录界面 | **`PASS`** | 完整渲染简体中文登录窗口 + 真实 Steam 手机扫码二维码（`Xvfb :99` 1280×800） |
| 2 | 本人扫码登录 & Steam Guard | **`PASS`** | 用户已通过 `x11vnc (127.0.0.1:5900)` 亲自扫码完成登录与 Steam Guard |
| 3 | 游戏库 / 商店 / 客户端更新 / 正常退出 | **`PASS`（客户端更新为 `NOT_TESTED`）** | 商店与好友正常加载；用户确认**游戏库可见**；**`steam.exe -shutdown` 2 秒内干净退出全部 8 个进程（残留 0）**。注：启动加了 `-nobootstrapupdate` 跳过在线更新 |
| 4 | 离线模式重启验证 | **`PARTIAL`** | `-offline` 重启成功，底部状态栏明确显示 **「离线模式」**（注：离线态无法安装新内容符合官方预期；**完全物理断网**下重启与启动正版游戏待测） |
| 5 | 复用正版《双人成行》(`1426210`) | **`NOT_TESTED`** | 已全盘检索 `/home /mnt /media /opt`，暂未找到现有游戏文件 |
| 6 | 主菜单 / 过场 / 分屏 / 3D / 存档 | **`NOT_TESTED`** | 等待《双人成行》游戏文件到位 |
| 7 | 32 位 PE/ELF 监控 & 内核约束说明 | **`PASS`** | 全程 `WINEDEBUG=+process` + PE 头扫描：**仅启动期 2 个可选探测 `gldriverquery.exe` / `vulkandriverquery.exe` 为 PE32**；扫码登录/商店/库全程 **0 新增 32 位调用**，`SteamService.exe` 与 `x86launcher.exe` **0 次调用**。**宿主机内核为 `Linux 6.8.0-142`（`IA32_EMULATION=y`, `USER_NS=y`, `MODIFY_LDT_SYSCALL=y`），未在内核层复刻实车限制** |
| 8 | PSS / USS / RSS / CPU / GPU / FPS 等 | **`PARTIAL`** | 已采集 4 种状态全套 **PSS / USS / RSS / CPU**（见下表）；因宿主机 RTX 3080 仅余 24 MiB 显存，UI 走 `-cef-disable-gpu` 软渲染，**GPU / FPS / frametime / 共享显存标记为 `NOT_TESTED`** |
| 9 | 最小化后台驻留资源占用 | **`PASS`** | `-silent -no-friendsui` 实测比商店全开节省 **`~426 MB PSS` / `~503 MB RSS` 与 ~45% CPU** |
| 10 | 独立可回退无凭据实车部署包 | **`PASS`** | 已构建 **`dist/win64-steam-1797911173-clean.tar.gz`（367 MB）** + `.sha256`，已校验 **0 凭据 / 0 令牌 / 0 可选 32 位驱动探测 exe** |

---

## 二、全状态实测资源占用对比（`/proc/<pid>/smaps_rollup`）

| 运行状态 | 进程数 | CPU (单核%) | RSS | **PSS (真实占用)** | USS |
| --- | ---: | ---: | ---: | ---: | ---: |
| **登录二维码界面** | 6 | `9.4%` | `2,028.7 MB` | **`1,761.0 MB`** | `1,719.6 MB` |
| **登录后（商店 + 好友 + 特卖弹窗）** | 8 | `76.8%` | `3,053.0 MB` | **`2,675.3 MB`** | `2,586.2 MB` |
| **游戏库视图** | 8 | `36.4%` | `3,036.3 MB` | **`2,661.5 MB`** | `2,569.4 MB` |
| **最小化驻留（`-silent -no-friendsui`）** | **7** | **`32.0%`** | **`2,550.2 MB`** | **`2,249.1 MB`** | **`2,199.4 MB`** |
| **离线模式（`-offline`，刚启动峰值）** | 7 | `126.6%` | `2,720.5 MB` | **`2,394.4 MB`** | `2,321.3 MB` |

> **对实车 15.4 GiB 内存的评估**：最小化驻留模式仅占 **~2.25 GB PSS**，仍留有 **>10 GB** 可用内存给《双人成行》及系统 UI/RADV 共享显存堆。

---

## 三、已生成的干净可回退部署包

- 打包脚本：[pack-win64-steam-clean.sh](file:///home/wubin/github/GamePlay-Tesla/scripts/pack-win64-steam-clean.sh)
- 产物：`dist/win64-steam-1797911173-clean.tar.gz`（**367 MB**）+ `dist/win64-steam-1797911173-clean.tar.gz.sha256`
- 已执行 `tar -tzf` 校验：严格排除 `config/`、`userdata/`、`ssfn*`、`htmlcache/`、`logs/`、`dumps/`、`steamapps/`、`depotcache/`、`package/`、`appcache/` 及可选 32 位 `bin/gldriverquery.exe` / `bin/vulkandriverquery.exe`。

---

## 四、后续步骤
1. 若要继续完成《双人成行》（AppID `1426210`）本地验证，请将已购买的正版游戏目录拷入本地并告知路径，我立即完成 PE 审计、主菜单/过场/本地双人分屏/3D 场景/存档验证及完全物理断网离线启动测试。
2. 如准备先在安全停车状态下实车验证 **`dist/win64-steam-1797911173-clean.tar.gz` + `/mnt/steam/runtime/bin/tesla-proton`（真实 `RADV RAVEN` 加速）**，请明确授权。
