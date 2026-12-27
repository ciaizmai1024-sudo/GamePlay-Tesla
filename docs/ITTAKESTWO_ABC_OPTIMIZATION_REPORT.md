# 《双人成行》实车 A/B/C 画质与帧率优化对比报告（2026-12-26）

> **隐私与合规确认**：本报告与日志不包含任何 VIN、序列号、账号名、SteamID、JWT、密码或个人截图。所有测试均在停放熄屏态通过 `libsnap_icd.so` 离屏抓取与计时完成，未修改原厂内核、rootfs、启动链或车辆控制组件；测试结束后已还原 `SaveData.Nuts.orig_bak` 并关闭全部测试进程（保留 Steam 登录凭证）。

---

## 一、共同优化项（相对首轮 `960×540 @ 75%` 基线）

- **UE4.26 `Engine.ini` `[SystemSettings]`**：
  ```ini
  r.MotionBlurQuality=0
  r.DepthOfFieldQuality=0
  r.AmbientOcclusionLevels=0
  r.VolumetricFog=0
  r.SSR.Quality=0
  r.RefractionQuality=0
  r.LensFlareQuality=0
  r.BloomQuality=1
  r.Tonemapper.Sharpen=0.5
  r.DefaultFeature.AntiAliasing=1
  r.PostProcessAAQuality=2
  r.Streaming.PoolSize=1536
  ```
- **运行环境**：`DXVK_FRAME_RATE=60`、`MESA_SHADER_CACHE_MAX_SIZE=2G`、`gameoverlayrenderer64=d`（禁用 Steam Overlay Hook）。
- **备注**：上游 `Wine 11.0` 二进制不含 `WINEESYNC` 支持字符串，因此 `WINEESYNC=1` 未生效（实际使用标准 `wineserver` 同步，`CPU 15.1%–16.4%`）。

---

## 二、A / B / C 实测对比结果（同一「枕头堡垒」关卡 + 同一双角色跑跳/反向转视角脚本）

原始帧率日志：
- [real_car_960x540_fps.log](file:///home/wubin/github/GamePlay-Tesla/experiments/games/ittakestwo/real_car_960x540_fps.log)（基线）
- [abc_A_fps.log](file:///home/wubin/github/GamePlay-Tesla/experiments/games/ittakestwo/abc_A_fps.log)（方案 A）
- [abc_B_fps.log](file:///home/wubin/github/GamePlay-Tesla/experiments/games/ittakestwo/abc_B_fps.log)（方案 B）
- [abc_C_fps.log](file:///home/wubin/github/GamePlay-Tesla/experiments/games/ittakestwo/abc_C_fps.log)（方案 C）

| 指标 | 基线（无 `Engine.ini` 精简） | **方案 A** | **方案 B（推荐冠军）** | **方案 C（全屏请求）** |
| --- | --- | --- | --- | --- |
| 请求分辨率 / 模式 | `960×540` 窗口 @ `75%` | `1180×664` 窗口 @ `72%` | **`960×540` 窗口 @ `100%`** | `1920×1200` 全屏 @ `50%` |
| **实际 Swapchain** | `960×540`（`IMMEDIATE`） | `853×640`（回退 `4:3`） | **`960×540`（`16:9` 点对点）** | `1024×768`（回退 `4:3`，`FIFO`） |
| **内部 3D 渲染像素** | `720×405`（`291K`） | `614×460`（`282K`） | **`960×540`（`518K`）** | `512×384`（`197K`） |
| **标题界面 FPS** | `28.8–29.5 FPS` | **`59.9–60.0 FPS`** | **`55.9–59.0 FPS`** | **`59.6–60.0 FPS`** |
| **户外 3D 主菜单 FPS** | `43.1–44.6 FPS` | **`52.7–53.4 FPS`**（`GPU 94%`） | **`47.9–50.2 FPS`**（`GPU 95%`） | `40.3–44.4 FPS`（`GPU 84%`） |
| **3D 分屏静止 FPS** | `59.9–60.0 FPS`（`p95 20.3–21.3 ms`） | **`60.0 FPS`**（`p95 17.6–17.9 ms`） | **`59.9–60.2 FPS`**（`p95 17.7–18.5 ms`） | **`60.0 FPS`**（`p95 17.3–17.7 ms`） |
| **3D 分屏跑跳+反向转视角** | `59.7–60.0 FPS`（首转 `51.6–54.8`） | **`59.9–60.2 FPS`**（`p95 18.2–20.9 ms`） | **`59.7–60.3 FPS`**（`p95 18.2–21.5 ms`） | **`59.9–60.1 FPS`**（`p95 18.2–22.1 ms`） |
| **3D 分屏稳态 GPU 占用** | `77%–93%` | `72%–82%` | **`69%–80%`（留 20%–31% 余量！）** | `83%–88%` |
| **温度 / GTT / VRAM** | `28–30°C` / `2546 MB` / `246 MB` | `26°C` / `2546 MB` / `246 MB` | **`26°C` / `2556 MB` / `246 MB`** | `28°C` / `2542 MB` / `246 MB` |
| **`ItTakesTwo.exe` PSS** | `1,335 MB` | `1,283 MB` | **`1,263 MB`** | `1,266 MB` |
| **车机 `MemAvailable`** | `5,758 MB` | `5,919 MB` | **`5,929 MB`** | `5,950 MB` |
| **主观画质评价（截图对比）** | 清晰度一般，户外背景糊 | 偏软、`4:3` 裁剪 | **完胜：毛衣织纹、发卷、靠垫纹理、中文字幕全锐利，无 DoF 糊影** | UI 锐利，但 3D 仅 `512×384` 略软且 `4:3` |

---

## 三、关键根因发现：为何方案 A 与方案 C 被回退分辨率？

- 实车 `DISPLAY=:0.0 xrandr` 输出：
  ```text
  HDMI-A-0 disconnected primary 1920x1200+0+0
  ```
- 由于 `HDMI-A-0` 处于 `disconnected` 状态，Wine `winex11.drv` 持续报 `err:system:lock_display_devices Failed to read display config.`，因此：
  - 请求非标 `1180×664`（方案 A）被回退到 **`853×640`**；
  - 请求全屏 `1920×1200`（方案 C）被回退到 **`1024×768`**；
  - 尝试 **方案 C2**（`wine explorer /desktop=itt,1920x1200` 虚拟桌面）也被 X11 侧钳制在 **`1024×768`**，且虚拟桌面内游戏无法连接到 Steam 管道（弹出 `Message` 提示框，标记为 `BLOCKED_BY_DISCONNECTED_OUTPUT`）。
- **如何在不改 rootfs / Xorg 的前提下获得更高全屏/铺满观感？**
  - 现阶段推荐直接固化 **方案 B（`960×540 @ 100%` 点对点 `16:9` + `Engine.ini` 精简 + `Sharpen=0.5` + `FXAA` + `DXVK_FRAME_RATE=60`）**，已写入车机 `GameUserSettings.ini` 与 `Engine.ini` 备用。
  - 若后续希望铺满 `1180×664` 或实现 `1920×1200` 真正全屏拉伸，建议在用户态引入 `gamescope`（或 `XPresent`/`VAAPI` 放大渲染层），将游戏的 `960×540` 输出等比无黑边放大至 `1180×664` / `1920×1080`，既保持 `60 FPS` 和 `20%–31%` GPU 余量，又无需修改原厂系统。

---

## 四、未验证项（`NOT_TESTED`）

- 户外大章节（如花园/树洞/雪景）下方案 B 的最低帧率与 GPU 余量
- 真正 `1920×1200` 全屏 Swapchain（当前受限于 `HDMI-A-0 disconnected`）
- 启用 PipeWire `games` 音频后的帧率与稳定性
- 30 分钟连续实战 `soak_test_30min`
