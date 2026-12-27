# 《双人成行》实车 `gamescope` AMD FSR 1.0 全屏实测报告

> 测试日期：2026-12-26 / 2026-12-27（安全停放、熄屏远程验证，`park_confirmed=1` 前提）
> 实车平台：2022 国产 Tesla Model Y（AMD Ryzen Embedded V1807F / `RADV RAVEN` / Mesa `25.0.7` / `1920×1200` `16:10` / `15.4 GiB` RAM / `Linux 5.4.302-INFOZ`）
> 目标软件：正版《双人成行》（*It Takes Two*, `AppID 1426210`）+ Windows x64 Steam + Wine 11.0 + DXVK 3.2.1 + 预装 `/usr/bin/gamescope`
> 前置文档：[ITTAKESTWO_ABC_OPTIMIZATION_REPORT.md](ITTAKESTWO_ABC_OPTIMIZATION_REPORT.md)、[ITTAKESTWO_REAL_CAR_FIRST_LAUNCH.md](ITTAKESTWO_REAL_CAR_FIRST_LAUNCH.md)

## 1. 结论摘要

1. **成功绕过原厂 `HDMI-A-0 disconnected` 分辨率钳制**：使用车机预装 `/usr/bin/gamescope` + `/usr/bin/Xwayland`（`RADV RAVEN` 加速）向游戏暴露精确连接的虚拟显示器（`gamescope connected WxH+0+0`），在 `:0.0` 输出真实 `1920×1080`（`16:9`）或 **`1920×1200`（`16:10` 零黑边）** 全屏 AMD FSR 1.0 放大窗口。
2. **定位并根治 `gamescope` 下 `BadWindow (X_UnmapWindow)` 与 `VK_SUBOPTIMAL_KHR`**：原因为 `steam.exe` / `explorer.exe` 运行在 `:0.0` 而 `ItTakesTwo.exe` 运行在 `gamescope :1`，二者共享同一 `wineserver`，导致进入分屏关卡前跨显示请求 `XUnmapWindow(display_1, 0x1200003)`（该窗口归属 `:0.0` 的 `explorer.exe`）触发 `BadWindow` 退出，并引发 `35–36` 次 `VK_SUBOPTIMAL_KHR` 与 `261–7,324` 次 `lock_display_devices` 报错。改为 **Steam Deck 式统一会话**（将 `steam.exe`、`explorer.exe`、`ItTakesTwo.exe` 全部运行在同一个 `gamescope :1` 内，叠加 `--force-composition` 与 `MESA_VK_WSI_PRESENT_MODE=fifo`）后，4 档分辨率实测均达到：
   - `SUBOPTIMAL_TOTAL = 0`
   - `LOCK_DISP_TOTAL = 0`
   - 零 `BadWindow`、零崩溃、`STEAM_READY = 1`（香港 WebSocket CM `<1s` 登录 OK）
3. **原生 `16:10` 零黑边全屏已达满帧 60 FPS**：
   - **默认推荐 `960×600 → 1920×1200`（`16:10` 零黑边，精确 `2.00×` FSR，`sharp=6`）**：双人 3D 分屏空闲 `60.0 FPS`、双人操控稳态 **`59.9–60.5 FPS`**（均值 `60.1`，`p95 17.74–21.25 ms`），DXVK HUD `GPU 79%`（sysfs `88%`），`27.0°C`，无黑边、无拉伸、无裁切。
   - **高画质备选 `1024×640 → 1920×1200`（`16:10` 零黑边，`1.88×` FSR，较 `540p` 像素量 `+26.4%`）**：双人 3D 分屏双人操控稳态 **`59.9–60.1 FPS`**（均值 `60.0`，`p95 17.85–20.11 ms`），DXVK HUD `GPU 83%`（sysfs `93%`），`28.0°C`。
4. **物理屏幕实看边界（诚实标注）**：测试期间车机熄屏（`display_state:0`、`backlight=0`），`QtCar` 将 `gamescope` 全屏窗口停放在 `Y=-1080` / `Y=-1200`；以下截图均由 `libsnap_icd.so` 抓取自**FSR 放大前**的游戏内部交换链。**亮屏 P 档物理全屏显示、触控/遮罩层级及 `QtCar` 抢焦点行为均为 `NOT_TESTED`**，待人在车旁亮屏验证。

## 2. 故障根因排查记录

| 阶段 | 配置 | `VK_SUBOPTIMAL_KHR` | `lock_display_devices` | 结果 |
| --- | --- | ---: | ---: | --- |
| 基线（Plan B 无 gamescope） | `:0.0` 直出 | `0` | `7,324` | 稳定 60 FPS，但分辨率被钳制在 `960×540` |
| `gs540` | Steam 在 `:0.0`，游戏在 `gamescope :1 -f` | `36` | `261` | 约 40s（`char_select → load_1`）报 `BadWindow (X_UnmapWindow) 0x1200003` 退出 |
| `gs540b` | 同上，`-b` 无边框 | `7` | 未计 | 32s 后卡死（`ItTakesTwo.exe 102% CPU / GPU 0%`） |
| `test1`（无 `libsnap_icd.so`） | 同上，纯 RADV 对照 | `35` | 未计 | 证明 `VK_SUBOPTIMAL_KHR` 与快照层无关 |
| 扫参 `h1 / h2 / h3` | `--force-composition` / `fifo` / 叠加 | `3 / 6 / 1` | 未计 | 叠加显著压制 `SUBOPTIMAL`（35→1），但跨显示 `BadWindow` 仍复现 |
| `gs540f` | 跨显示 + `--force-composition` + `fifo` | `36`（总） | 未计 | `INNER_EXIT=1` 早于 `gamescope` 1ms；抓到 `0x1200003` 实为 `:0.0` 的 `explorer.exe` 窗口 |
| **统一 `gamescope` 会话** | **Steam + `explorer.exe` + 游戏全在 `:1` + `--force-composition` + `fifo`** | **`0`** | **`0`** | **4 档全部零错误跑通双人 3D 分屏满帧 60 FPS** |

关键日志证据（`DISPLAY=:0.0 xwininfo -root -tree` vs `DISPLAY=:1`）：
- `:1` 上游戏窗口为 `0x600003`（子窗口 `0x400049`），`steamcompmgr` 为 `0x200001`，**不存在 `0x1200003`**；
- `:0.0` 上 `0x1200003`、`0x1200004..0x1200011` 全部归属 `explorer.exe`，同时向 `wineserver` 缓存了 `1024×768`（`dc_rect (0,0)-(1024,768)`）。

## 3. 四档 `gamescope` AMD FSR 1.0 全屏性能对比

测试场景统一为双人分屏枕头堡（`Pillow Fort`），复用 Plan B 的 `Engine.ini` 画质优化、`DXVK_FRAME_RATE=60`、`MESA_SHADER_CACHE_MAX_SIZE=2G`、`gameoverlayrenderer64=d`、`alsa_null3.conf` 静音后端与 `virt_xbox_dual` 双虚拟 Xbox 360 手柄。

| 方案（`sharp=6`） | 内部分辨率 → 输出 | 屏幕比例 / 黑边 | FSR 倍率 | 标题 FPS（稳态） | 邮箱菜单快照 FPS | 分屏空闲 FPS（`p95`） | 分屏双人操控 FPS 稳态（均值 / `p95`） | DXVK / sysfs GPU | 温度 | `ItTakesTwo` PSS / USS | `gamescope` / `Xwayland` PSS | `MemAvailable` | 日志 |
| --- | --- | --- | --- | --- | ---: | --- | --- | --- | ---: | --- | --- | ---: | --- |
| `gs540_unified` | `960×540 → 1920×1080` | `16:9` / 上下 60px | `2.00×` | `45.2–47.8`（均值 `46.8`） | `~46.4` | `60.0–60.1`（`17.74–18.12 ms`） | `59.9–60.1`（`60.0` / `17.86–22.62 ms`） | `75%` / `86%` | `27.0°C` | `1,223 / 1,217 MB` | `6 / 27 MB` | `5,121 MB` | [fsr_gs540_16x9_fps.log](../experiments/games/ittakestwo/fsr_gs540_16x9_fps.log) |
| `gs576_16x9` | `1024×576 → 1920×1080` | `16:9` / 上下 60px | `1.88×` | `42.0–44.5`（均值 `43.4`） | `~43.6` | `60.0`（`17.74–17.99 ms`） | `59.6–60.4`（`60.0` / `17.85–22.08 ms`） | `81%` / `94%` | `27.0°C` | `1,248 / 1,242 MB` | `8 / 27 MB` | `5,334 MB` | [fsr_gs576_16x9_fps.log](../experiments/games/ittakestwo/fsr_gs576_16x9_fps.log) |
| **`gs600_16x10`（默认推荐）** | **`960×600 → 1920×1200`** | **`16:10` / 零黑边** | **`2.00×`** | `42.7–44.3`（均值 `43.7`） | **`44.1`** | **`60.0`**（`17.46–18.11 ms`） | **`59.9–60.5`**（**`60.1`** / `17.74–21.25 ms`） | **`79%` / `88%`** | **`27.0°C`** | `1,264 / 1,257 MB` | `8 / 29 MB` | `5,299 MB` | [fsr_gs600_16x10_fps.log](../experiments/games/ittakestwo/fsr_gs600_16x10_fps.log) |
| **`gs640_16x10`（高画质）** | **`1024×640 → 1920×1200`** | **`16:10` / 零黑边** | **`1.88×`** | `34.9–41.0`（均值 `37.9`） | **`41.0`** | `60.0`*（`17.36–17.86 ms`） | **`59.9–60.1`**（**`60.0`** / `17.85–20.11 ms`） | **`83%` / `93%`** | **`28.0°C`** | `1,260 / 1,254 MB` | `8 / 29 MB` | `5,270 MB` | [fsr_gs640_16x10_fps.log](../experiments/games/ittakestwo/fsr_gs640_16x10_fps.log) |

\* 注：`gs640_16x10` 的 `SPLIT_IDLE` 第 5 个 2s 窗口已与启动移动指令重合，出现单次 `232.42 ms` 尖峰（拉至 `52.5 FPS`）；前 4 个纯空闲窗口均为 `60.0 FPS`。
\* 注：各档显存占用均为 `VRAM ~250–251 MB`、`GTT ~2,592–2,616 MB`；`DXVK_HUD` 报告 `Vidmem heap 1` 为 `1,471–1,491 MB used`。
\* 注：Steam 登录后台（`steam.exe` + `Cr*`）合计 `PSS ~2.0–2.3 GB`，全流程系统可用内存仍剩余 `5.1–5.3 GB`。

## 4. 视觉核验结果（`16:10` 比例与画质）

已逐帧人工审阅 `gs540_unified`、`gs576_16x9`、`gs600_16x10`、`gs640_16x10` 的主菜单与双人分屏截图（FSR 放大前内部交换链）：

- **原生 `16:10` 表现**：`960×600` 与 `1024×640` 在 UE4 中均为正确原生 `16:10` 构图，无画面拉伸、无黑边、无 HUD 裁切；室外邮箱 `Goodwin` / `164`、中文菜单、双人分屏中线、紫红靠垫纽扣、排插及中文字幕 `噢不，她不让我进来。` 均锐利清晰，纵向视野反而略宽于 `16:9`。
- **`600p` vs `640p` 取舍**：`1024×640`（`655,360` 像素）较 `960×600`（`576,000` 像素）多 `+13.8%` 像素，较 `960×540` 多 `+26.4%` 像素，织物细纹与文字边缘更细腻；`960×600` 拥有精确 `2.00×` 放大比且 GPU 余量更充裕（DXVK `79%` vs `83%`、sysfs `88%` vs `93%`），适合作为默认档位防止后续重负载关卡掉帧。

## 5. 可复用启动脚本与验证状态

已部署安全门控脚本至车机（无开机自启、不修改任何原厂系统文件）：
`/mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh`

```sh
# 默认推荐：16:10 零黑边 960x600 -> 1920x1200（精确 2.00x FSR, sharp=6, 静音）
/mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed

# 高画质档：1024x640 -> 1920x1200
/mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed --preset 640p

# 启用车机官方 PipeWire 游戏音频节点（/usr/share/alsa-tesla/alsa.game.conf）
/mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed --audio-game
```

脚本内置 `--park-confirmed` 安全门（未确认驻车 P 档直接退出 code `2`），并自动把 `steam.exe`、`explorer.exe` 和 `ItTakesTwo.exe` 托管在同一 `gamescope :1` 会话内，游戏退出时自动清理 Steam 与 `wineserver`。

### PASS / NOT_TESTED 清单

| 项目 | 状态 |
| --- | --- |
| `gamescope` 绕过 `HDMI-A-0 disconnected` 分辨率钳制 | **PASS**（4 档 `1920×1080` / `1920×1200` 实测） |
| 统一 `:1` 会话消除 `BadWindow` / `VK_SUBOPTIMAL_KHR` / `lock_display_devices` | **PASS**（全部归零） |
| 3D 双人分屏 `960×600` 与 `1024×640` 满帧 60 FPS | **PASS**（`59.9–60.5 FPS`） |
| UE4 原生 `16:10` 无黑边/无拉伸/无裁切（内部交换链核验） | **PASS** |
| 存档回滚（`SaveData.Nuts.orig_bak`）与 Steam 凭证保留（`3/3`） | **PASS** |
| 物理屏幕亮屏全屏显示（`display_state:1`、`QtCar` 叠加层级、触控） | **NOT_TESTED**（需人在车旁 P 档实看） |
| FSR 放大后 `1920×1200` 最终输出画面锐度主观观感（`sharp=0..20`） | **NOT_TESTED**（熄屏无法抓取 Xorg 最终输出） |
| 真实实体手柄接入与 `--audio-game`（`alsa.game.conf`）出声验证 | **NOT_TESTED** |
| 后续重负载章节（雪球/树屋等）30 分钟长时帧率与温升 | **NOT_TESTED** |

## 6. 远程清理与车机健康基线

所有测试进程与虚拟手柄已按远程收尾规范清理并核验：
- `STEAM_VERIFY_PROCS=0`、`VIRTUAL_PADS=0`、`OTHER_GAME_PROCS=0`
- `MemAvailable=10626MB`、`GPU_BUSY=0%`、`GPU_TEMP=20.0°C`
- `DEFAULT_ROUTE_52=0`（未开启全局 Tailscale exit-node）
- 原厂服务全部 `run`：`pipewire`（`32449`）、`wireplumber`（`32512`）、`qtcar`（`2317`）、`left-repeater-camera`（`7748`）、`right-repeater-camera`（`7113`）
- `SaveData.Nuts` 已逐字节还原自 `SaveData.Nuts.orig_bak`；Steam 登录凭证 `3/3` 保留完整；默认配置设为 `960×600` + Plan B `Engine.ini`。
