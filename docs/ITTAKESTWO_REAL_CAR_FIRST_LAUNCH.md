# 《双人成行》（AppID `1426210`）实车首次启动测试报告（2026-12-26）

> **隐私与合规确认**：本报告不包含任何 VIN、序列号、Steam 账号名、SteamID、JWT、密码、令牌、Cookie、VPS 域名或个人截图。实车 Steam 登录凭证保留在 `/mnt/steam/steam_verify/steam/`。未修改原厂内核、rootfs、启动链、系统服务或车辆控制组件；未开启全局 Tailscale `--exit-node`。

---

## 一、运行环境与部署方案

- **车辆平台**：国产 Tesla Model Y（AMD Ryzen Embedded V1807F / Radeon Vega 1，`RADV RAVEN`，Mesa `25.0.7`，Vulkan `1.4.305`，`15.4 GiB` RAM，停放熄屏态 `display_state:0`、`drive_rail:0`）
- **底座**：`Wine 11.0 amd64 WoW64` + `DXVK v3.2.1` + 官方 Windows x64 Steam（`1797911173`）
- **U 盘 `noexec` 零侵入解决方案**：
  - 原盘 `TESLADRIVE`（`/dev/sda1`）保持车机自动挂载参数 `noexec,nosymfollow` 不变，不影响 `TeslaCam`。
  - 在 `/mnt/steam`（ext4 `exec`，剩余 `21.4G`）建立轻量可执行镜像 `/mnt/steam/itt_exec/SteamLibrary`，仅复制 `Engine/`、`Support/`、`Nuts/Binaries/`、`Nuts/Registry/` 与 `steam_appid.txt`（共 **`148.8 MB`**），将 `Nuts/Content` 与 `Nuts/Script`（`~45 GB`）软链至 `/mnt/usb/SteamLibrary/steamapps/common/ItTakesTwo/Nuts/`。
- **网络与依赖**：
  - **纯 `eth0.2` 直连**完成 Steam 登录（`RecvMsgClientLogOnResponse() : 'OK'`，耗时 ~45–70s，**未开启全局 `--exit-node`**）。
  - 前置共享组件 `AppID 228980`（depots `228988`, `228990`, `126 MB`）由 Steam 正常安装至 `Fully Installed`（`No Error`）。
  - Steam 成功识别 `libraryfolders.vdf` 第 2 个库（`AppID 1426210`, `48,306,095,150` 字节），并自动同步云存档 `SaveData.Nuts` / `Settings.Nuts`。

---

## 二、启动排障过程（Boot #1 → Boot #7）

| 轮次 | 配置变更 | 结果 / 根因 |
| --- | --- | --- |
| **Boot #1** | 禁用 `winealsa.drv`/`winepulse.drv` 防噪音 | **DXVK `3.2.1` + `RADV RAVEN 25.0.7` 初始化成功**（`10.43 GiB DEVICE_LOCAL`、`D3D_FEATURE_LEVEL_11_0`、Swapchain 创建成功）；因无音频驱动导致 `XAudio2_9.dll` 空指针崩溃（`c0000005`） |
| **Boot #2–#4** | 初版 `alsa_null.conf` / `alsa_null2.conf` / `-nosound` | `alsa_null.conf` 缺 `alsa.conf` 导致 `Invalid CTL hw:0/1/2`；`alsa_null2.conf` 存在 `@args` 语法错误；`ItTakesTwo` 仍触发 `XAudio2_9.dll` 崩溃 |
| **Boot #5** | 修正 `alsa_null3.conf`（保留 `/usr/share/alsa/alsa.conf` 枚举，仅将 `default`/`plughw` 覆写为 `type null`） | 零 `ALSA lib` 报错；因先前 `timeout 10` 触发 `wineserver` 除零崩溃，新实例弹出 `SteamAPI_Init() failed; create pipe failed` |
| **Boot #6** | 清理并重启 Steam（`LogOn OK` 后同 `wineserver` 启动） | 完整加载 `PhysX3_x64`、`APEX_Legacy_x64`、`APEX_Clothing_x64`、`NvCloth_x64`、`steam_api64`、`steamclient64`、`gameoverlayrenderer64`、`dxgi`/`d3d11`/`d3d9`（DXVK），最终退出于 `winedmo.dll` / `mfmp4srcsnk.dll` / `winegstreamer.dll`（加载宿主机 `libgstreamer-1.0.so.0.2605.0` 播放片头视频） |
| **Boot #7** | **`WINEDLLOVERRIDES` 增加 `winegstreamer=d;winedmo=d;mfmp4srcsnk=d`** + `alsa_null3.conf` | **`PASS` — 成功进入中文标题画面「按任意按钮继续」，`DXVK_HUD` 实测 `25.3 FPS`（`853×640`）** |
| **Boot #8** | **`960×540`**（`sg.ResolutionQuality=75`、低阴影/抗锯齿/植被）+ **`1180×1020` 纯黑背景遮罩** + **双虚拟 Xbox 360 手柄（`/dev/uinput` `045e:028e`）** + `+xinput,+process` | **`PASS` — 原生识别 2 个 XInput 手柄（`xi_00` ×2），`+process` 验证 `PE32_COUNT=0`** |
| **Boot #9** | 同上 + 轻量 Vulkan ICD 包装层 `libsnap_icd.so`（`VkImage` 抓帧 + 每 2s `avg_fps`/`min_fps`/`p95_ms` 记录） | **`PASS` — 双人成功进入 3D 分屏关卡「枕头堡垒」并双向跑跳/旋转双视角，稳锁 **`59.9–60.0 FPS`**（`GPU 77%–93%`、`28–30°C`）** |

---

## 三、实测核心数据（Boot #7，稳定运行阶段 + 实车亮屏拍照核验）

### 1. 实车屏幕实拍验证（`07:24`，`AllPlayView` 内嵌画面）
- **画面状态**：**`PASS`** — 清晰显示中文标题界面 **`It Takes Two 双人成行 — 按任意按钮继续`**（`© 2021 Hazelight Studios AB`），文字、Logo 与背景色调完整正常，无花屏或乱码。
- **`DXVK_HUD` 实拍读数（标题界面，`853×640`）**：
  - **`FPS: 25.3`**
  - **`D3D11 FL11_0`**
  - **`Sysmem heap 0: 68 MB (1%), 1 MB used`**
  - **`Vidmem heap 1: 1392 MB (13%), 1180 MB used`**
  - **`GPU: 100%`**
- **已知显示瑕疵（待优化）**：
  - 游戏内部 Swapchain 仍为 `853×640`（左侧渲染、右侧在 `1180×664` 容器内留黑边），未随 `XResizeWindow` 重建至 `1180×664`。
  - 未隐藏/遮罩下层 AllPlay/CarPlay 地图画面，标题框上下露出 CarPlay 背景。
  - 锁车熄屏后 `runmode_helper` 自动清理了 `PPID=1` 的 Steam 与 `ItTakesTwo.exe` 进程（实测 `MemAvailable` 恢复 `10,448 MB`、`GPU 0%`、`temp 21.0°C`，未影响车机与原厂服务）。

### 2. 启动与图形栈
- **进程与架构**：`ItTakesTwo.exe`（PID `27050`）已持续运行 `4m 26s`+; 静态审计 `18/18` 游戏 PE 为 `x86-64 (0x8664)`；Steam 启动阶段 `+process` 日志记录 **`0` 次 PE32 调用**（注：Boot #7 未开 `+process`，运行期游戏自身 PE32 计数标记 `NOT_TESTED`）。
- **图形与着色器**：
  - 设备：`AMD Radeon Vega 1 Graphics (RADV RAVEN)`（`radv 25.0.7`）
  - 特性等级：`D3D_FEATURE_LEVEL_11_0`（硬件最高支持 `12_1`）
  - Swapchain：`VK_FORMAT_B8G8R8A8_UNORM`、`VK_PRESENT_MODE_IMMEDIATE_KHR`、`853x640`（`Image count: 4`）
  - DXVK 缓存：`8d778b581a545546.dxvk.bin`（**`1.1 MB`**，`15.2 KB .lut`，`8` 编译线程）
- **窗口嵌入**：已将游戏窗口 `0x3200003` 嵌入 `AllPlayView`（`0x800001`，`1180×664+0+178`），**`_ALLPLAY_TOUCH_V1` 所有权保持 `0x800001` 未被抢占**。

### 3. 资源占用与原厂服务影响

| 指标 | 实测值 |
| --- | --- |
| **`ItTakesTwo.exe` 单进程（PID `27050`）** | CPU `160%–206%` / RSS `1,374–1,390 MB` / **PSS `1,366 MB`** / **USS `1,359–1,360 MB`** |
| **Steam + `steamwebhelper` + 游戏合计（9 进程）** | CPU `214.5%` / RSS `3,353 MB` / **PSS `3,173 MB`** / **USS `3,144 MB`** |
| **车机 `MemAvailable`** | **`5,918–5,934 MB`**（总 `15,777 MB`，仍余 ~`5.8 GiB` 安全余量） |
| **GPU 占用 / 温度** | **`99%–100%`** / **`32.0–33.0°C`**（起始 `23.0°C`） |
| **VRAM / GTT 共享显存** | **`250.0 MB`** / **`2,313.2–2,319.6 MB`**（稳定无持续上涨） |
| **原厂 `QtCar`（PID `2919`）** | CPU `16.1%–17.0%` / RSS `~792 MB`（未受影响） |
| **音频与摄像头服务** | `pipewire`（`32449`）、`wireplumber`（`32512`）、`left-repeater-camera`、`right-repeater-camera` 均为 `run` |

---

## 四、双虚拟手柄 3D 双人分屏实测（Boot #8–#9，核心结论：**极流畅，稳锁 60 FPS！**）

> 原始每 2 秒帧率与 frametime 记录：[real_car_960x540_fps.log](file:///home/wubin/github/GamePlay-Tesla/experiments/games/ittakestwo/real_car_960x540_fps.log)。注：全部抓帧均在停放熄屏态通过 `libsnap_icd.so` 直接从 `VkImage` 读取并用于本地校验，未将截图或包含账号昵称的画面提交至仓库。

### 1. 测试配置
- **分辨率与画质**（`GameUserSettings.ini`）：`960×540` 窗口（16:9）、`FullscreenMode=2`、`bUseVSync=False`、`sg.ResolutionQuality=75.0`、`sg.ShadowQuality=0`、`sg.AntiAliasingQuality=0`、`sg.FoliageQuality=0`、`sg.ViewDistanceQuality/PostProcessQuality/TextureQuality/EffectsQuality/ShadingQuality=1`。
- **双虚拟手柄**：`/dev/uinput` 创建 2 个 USB Xbox 360 手柄（`045e:028e`，`event3`/`event15`）；`winedevice.exe` 原生打开，游戏 `XInput1_3` 识别到 2 个 `xi_00` 设备并持续轮询 `index 0/1`（各 `5,244+` 次）。
- **纯 64 位实时验证**：Boot #8 开启 `WINEDEBUG=+process`，**`PE32_COUNT = 0`**。

### 2. 各场景实测帧率与表现

| 场景 | `DXVK_HUD` / `VkQueuePresent` FPS | 帧时间 / GPU | 备注 |
| --- | --- | --- | --- |
| 标题画面（`853×640` 默认） | `25.3 FPS` | `GPU 100%`, `Vidmem 1180 MB` | 首轮实车拍照数据 |
| 标题画面（`960×540`, `75%`） | `28.8–29.5 FPS` | `p95 37.8–39.1 ms`, `GPU 99%` | 标题动画渲染 |
| 户外主菜单（3D 草地/邮箱） | **`43.1–44.6 FPS`** | `min 21.4 ms`, `p95 25.9 ms`, `GPU 100%` | 全 3D PBR + 雾效 |
| 离线游玩 / 双玩家加入 | **`41.5–45.6 FPS`** | `min 19.4 ms`, `p95 24.6–26.5 ms`, `GPU 97%` | 双虚拟手柄同时加入 |
| 角色选择（科迪/小梅玩偶） | **`42.4–43.6 FPS`** | `min 21.9 ms`, `Vidmem 1436 MB`, `GPU 100%` | 选角转场峰值 `872 ms` |
| **3D 双人分屏实战（静止）** | **`59.9–60.0 FPS`** | `min 14.6 ms`, `max 22.6 ms`, `p95 20.3–21.3 ms`, **`GPU 93%`** | 枕头堡垒关卡（`USB_READ=175 MB` 加载） |
| **3D 双人分屏实战（双角色同时跑跳+反向转视角）** | **`59.7–60.0 FPS`**（首转编着色器瞬降 `51.6–54.8 FPS`） | `min 10.7 ms`, `max 21.3 ms`, `p95 19.9 ms`, **`GPU 77%–85%`** | 左右视角完全分离、无撕裂花屏 |

- **3D 分屏稳态资源占用**：
  - `ItTakesTwo.exe`（PID `27666`）：CPU `174%` / RSS `1,361 MB` / **PSS `1,335 MB`** / **USS `1,329 MB`**
  - Steam + `steamwebhelper` + 游戏合计（9 进程）：RSS `3,334 MB` / **PSS `3,149 MB`** / **USS `3,120 MB`**
  - `MemAvailable`：**`5,758–5,981 MB`**（仍余 `~5.6–5.8 GiB`）
  - 温度 / VRAM / GTT：**`28.0–30.0°C`** / **`246.3–249.9 MB`** / **`2,320.1–2,546.1 MB`**
  - `DXVK` 着色器缓存：`8d778b581a545546.dxvk.bin`（**`3.4 MB`**, `36.4 KB .lut`）
  - 原厂 `QtCar`：CPU `12.3%` / RSS `~792 MB`；`pipewire`、`wireplumber`、`left/right-repeater-camera` 均 `run`。
- **结论**：**在 `960×540`（`75%` 缩放、低阴影/抗锯齿/植被）下，《双人成行》3D 双人分屏实战完全不卡，稳锁 60 FPS 且 GPU 仍有 `15%–23%` 余量！**（若切回 `100%` 缩放或 `1180×664` 原生画质，预计会更高负载，待下次亮屏实测确认。）

### 3. 收尾与存档保护
- 实测结束后已将 `SaveData.Nuts.orig_bak` 还原至 `SaveData.Nuts`，不改变用户原有存档进度。
- 因用户不在车旁，已优雅关闭 `ItTakesTwo.exe`、`embed_with_bg`、`virt_xbox_dual` 及 Steam（保留登录凭证）：`STEAM_VERIFY_PROCS=0`、`VIRTUAL_PADS=0`、`MemAvailable 10,652 MB`、`GPU 0%`、`temp 23.0°C`、`NO_DEFAULT_52=0`。

---

## 五、已验证 vs `NOT_TESTED` 清单

| 项目 | 状态 |
| --- | --- |
| U 盘 `noexec` 零侵入镜像 + Steam 库识别（`1426210`） | **`PASS`** |
| 纯 `eth0.2` 直连登录（无 `exit-node`）+ `228980` 补全 | **`PASS`** |
| Steam Cloud 存档识别与保护还原（`SaveData.Nuts` / `Settings.Nuts`） | **`PASS`** |
| UE4.26 + DXVK `3.2.1` + RADV 初始化与着色器缓存（`3.4 MB`） | **`PASS`** |
| 双虚拟 Xbox 360 手柄（`045e:028e`）原生接入与双人加入 | **`PASS`** |
| Boot #8 开启 `+process` 实时验证 **`0` 次 32 位 PE 调用** | **`PASS`** |
| **3D 双人分屏实战双角色跑跳与反向转视角（`59.7–60.0 FPS`，`GPU 77%–85%`）** | **`PASS`** |
| 实车亮屏标题画面（`25.3 FPS`）与纯黑遮罩嵌入 `AllPlayView`（`_ALLPLAY_TOUCH_V1=0x800001`） | **`PASS`** |
| 游戏内实际音频输出（PipeWire `games` sink） | **`NOT_TESTED`**（当前为 `alsa_null3.conf` 静音） |
| 过场动画播放（当前禁用 `winegstreamer` / `winedmo`） | **`NOT_TESTED`** |
| 实体手柄延迟、车机触控操控、以及更高分辨率（`1180×664` / `100%` 缩放）帧率 | **`NOT_TESTED`** |
| 30 分钟连续实战稳定性测试（`soak_test_30min`） | **`NOT_TESTED`** |
| 离线模式直接启动游戏（本次因 `228980` 未就绪切回了在线） | **`NOT_TESTED`** |

---

## 六、下一步操作建议

1. **接实体手柄 + 第二虚拟手柄（或双实体手柄）**：你在车旁时，可直接将「实体手柄 + 1 个虚拟手柄」或「双实体手柄」配对，沿用当前 `960×540`（`75%` 缩放）配置直接玩，或尝试将 `sg.ResolutionQuality` 升至 `100` / 分辨率升至 `1180×664` 测画质上限。
2. **接入音频**：将 `alsa_null3.conf` 中的 `pcm.!default` 切换至 PipeWire `games` sink（仍保留 `plughw -> null` 防噪音），验证实车音响输出。
3. **30 分钟连续稳态**：完成 `soak_test_30min` 并补充更高负载章节（如工具箱/大场景）帧率记录。
