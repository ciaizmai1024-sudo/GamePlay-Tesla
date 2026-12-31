# CHANGELOG

## v0.5.5 (2026-12-31)

### 全屏、弹窗与启动修复
- **全屏 ↔ 侧屏切换去撕裂**：抽取 `calc_gs_geometry()` 与 `request_gs_mode()`，切换视口前先下发 `GAMESCOPE_XWAYLAND_MODE_CONTROL` / FSR 并等待嵌套显示尺寸就绪、同步调整目标窗口尺寸，再按匹配比例执行 1px 抖动与 `XSync`。
- **Steam 弹窗触控与关闭**：
  - `map_to_gs()` 新增 `find_top_steam_popup()`，针对被 `gamescope` 等比放大的 secondary Steam 弹窗（如 `ShowLaunchOption`）按原生窗口几何映射点击，并用 `touch_target_win` 保持弹窗置顶，避免抬手时被主 `"Steam"` 窗口盖住。
  - `Close Chat` 移除硬编码标题限制，改为从顶层向下扫描可见 `steamwebhelper.exe` 弹窗（排除 `"Steam"` 与系统/错误窗口）。
- **CommonRedist 兼容性**：`scripts/gameplay-session.sh` 补充预置 `vcredist 2022` `14.52.37025.0`（`x64`/`x86` 及 `Wow6432Node`），避免新下载游戏在纯 64 位内核下卡死于 `RunningInstallScript`（实车已验证《情感反诈模拟器》）。
- **会话清理与文档**：`stop_session()` 重置 `touch_target_win`；补充记录车机 `chpst -u tesla` / `sudo -u tesla` 丢弃附加组导致 PipeWire/手柄不可用的注意事项，以及该版 `gamescope` 运行中上调画质档位可能保留旧缩放比例的已知限制。

### 既有 v0.5.5 开发项
- 《双人成行》新增 Library → Full 启动入口，确认全屏及嵌套显示尺寸后传递 UE4 分辨率参数。新增 Native 原生档，不请求 FSR。
- HUD 和 `quality status` 分开报告目标、Gamescope、DXVK 交换链、视口和 FSR 反馈。分辨率不匹配时提示，不自动重启游戏。
- 新增 `gameplay_park.h` / `gameplay-ui-recover.sh` 及其离线单元测试。

## v0.5.4 (2026-12-29)

### 会话与存档
- 《双人成行》运行时，亮屏转为持续关屏约 15 秒且通过退出检查后，尝试备份存档并请求正常退出；不强杀、不阻止休眠，云同步仍取决于 Steam 和车机供电。
- 新增 `--idle` 等待页、`Close Chat` 聊天窗口关闭入口，减少游戏自行恢复窗口尺寸时的反复调整。
- QtCar 中的 GamePlay 视图未加载或已掉线时，释放独立游戏音频通道，避免只听到游戏声。

### 车机画质与性能面板
- 沉浸全屏新增流畅、均衡、清晰三个渲染分辨率档位，默认均衡搭配 FSR 1.0；侧栏保持原分辨率。
- 车机全屏等待 QtCar 的驻车确认和视口回执；未收到确认时保留侧栏。未包含隐藏原厂状态栏和 Dock 的实验修改。
- 顶栏 `HUD` 可开启右上角诊断面板：Gamescope 合成 FPS、渲染分辨率、系统 RAM、显存/GTT、CPU/GPU 占用和温度。

## v0.5.3 (2026-12-28)
- 车机 App 图标换成透明背景的冰蓝手柄，保留 `180×180` RGBA PNG，并加入可编辑的 SVG 源稿。

## v0.5.2 (2026-12-28)

### 车机白屏恢复
- 嵌套 Xwayland 断开时，只回收 GamePlay 自己的游戏会话，自动恢复 Steam 侧栏，不重开游戏、不沿用驻车确认；短时间内再次断开时提示点 Steam 手动重试。
- 清理断线会话中残留的 gamescope 子进程，为失去响应的 X11 握手加超时；启动游戏时使用已确认的嵌套显示，不再猜测 `:1`。
- 增加双 Xvfb 回归，覆盖掉线重启、握手超时、残留子进程、重复掉线降级和主动关闭不重启。

### 桌面端手柄验收
- 新增独立普通 PC 双手柄验收工具；不配对、不重连、不写入输入设备，不证明真实游戏或车辆。
- 增加双实例独立输入、断开后清空旧状态、重连后新输入、重复设备事件和替身适配器回归。

### 游戏库与帧率报告
- 游戏库解析不再静默截断路径或数字，长 UTF-8 游戏名称不截断到残缺字符；读取结果稳定排序。
- 新增离线帧率日志汇总，保留阶段切换窗口，报告样本帧数、时长、近似加权 FPS 和最差帧时间，不伪造全局分位数。
- 将统计和解析回归加入既有普通及 ASan/UBSan CI。未改变原车集成或游戏运行时。

### 安全保护与离线 CI
- 纯布局策略在驻车未确认、倒车或告警时关闭任何游戏视图；仅离线验证，未证明实车安全门控。
- 停用直接删除游戏及自动磁盘清除、全局结束进程；使用受支持的卸载和存储管理，先备份。
- 存储状态区分逻辑文件系统与底层文件系统。新增普通和 ASan/UBSan 的 GitHub Actions 离线测试。

## v0.5.1 (2026-12-27)
### 新增与改进
- **独立车机游戏音频通道**：新增 [scripts/gameplay-audio.sh](scripts/gameplay-audio.sh)，并在 [scripts/gameplay-session.sh](scripts/gameplay-session.sh) 与 [scripts/gameplay-install.sh](scripts/gameplay-install.sh) 中集成；申请并使用车机原生 `ROLE_GAME` 游戏音频路由（`SINK_CABIN`），游戏启动时自动接管、退出后自动释放，不依赖 CarPlay 或其他媒体播放。保留防爆音缓冲配置。
- **蓝牙手柄自动重连辅助**：新增 [scripts/gameplay-gamepad.sh](scripts/gameplay-gamepad.sh)（需在已授权蓝牙管理会话中运行，不向 Wine 提权）；针对已配对、受信任的 GameSir-Nova Lite，在搜到设备后主动连接或仅在缺失 HID 输入服务时补连 `00001124-0000-1000-8000-00805f9b34fb`，不断开手机蓝牙、不重启蓝牙服务。
- **Steam 透明界面（Overlay）与好友邀请恢复**：
  - [scripts/gameplay-session.sh](scripts/gameplay-session.sh) 默认不再禁用 `gameoverlayrenderer64` 和 `-no-friendsui`（仍可通过 `GPT_STEAM_OVERLAY=0` 供基准测试关闭），默认登录后打开游戏库（`steam://open/games`）。
  - 新增 [src/launcher/steam_overlay.h](src/launcher/steam_overlay.h)，基于 `gameoverlay_renderer.txt` 增量解析透明界面显示状态；打开透明界面时将触屏自动切回鼠标点击（不再合成回车），关闭后恢复游戏手势。
  - [src/launcher/gameplay_host.c](src/launcher/gameplay_host.c) 工具栏新增 **`Overlay`** 按钮，可一键发送 `Shift + Tab` 开关透明界面。
- **全屏沉浸视图与手势交互**：
  - 新增 [src/gameview/gameplay_expand.h](src/gameview/gameplay_expand.h) 与 [src/gameview/gameplay_pinch.h](src/gameview/gameplay_pinch.h)，重构 [src/gameview/gameplay_view.cpp](src/gameview/gameplay_view.cpp)、[src/gameview/gameplay_protocol.h](src/gameview/gameplay_protocol.h) 与 [src/gameview/gameplay_layout.h](src/gameview/gameplay_layout.h)，支持驻车状态下无黑边 `1920×1200` 全屏展开/恢复（含双指捏合退出手势与 `_GAMEPLAY_MODE_V1` 状态同步）。
  - [scripts/gameplay-session.sh](scripts/gameplay-session.sh) 侧屏模式移除 `-b` 以支持嵌套 `gamescope` 窗口干净地调整 Vulkan 交换链，并预置 Wine 注册表 CommonRedist `HasRunKey` 以避免 32 位安装器在纯 64 位内核上报错。
- **150 GiB 内部游戏磁盘实车验证与迁移**：
  - 实车将 `/opt/games/usr/audit-steam.img`（挂载于 `/mnt/steam`）在线扩容至 `150 GiB`（稀疏 ext4，可用 `89.6G` / 总量 `147.5G`，底层 `/opt/games/usr` 剩余 `110.0G`）。
  - 将《双人成行》全部 `5,558` 个文件（`44.84 GiB`）从 U 盘完整迁移至内部磁盘，经 `rsync -rcni --delete` 零差异校验后切换为内部目录（保留 U 盘原件备份），实测运行时 `/mnt/usb` 文件句柄为 `0`。
  - Steam 重启后自动识别新容量（`libraryfolders.vdf` `totalsize=158337421312`），支持直接下载与卸载游戏；顶部工具栏实时显示 `Free: X.X GB / 147.5 GB`。[scripts/gameplay-storage.sh](scripts/gameplay-storage.sh) 与 [src/launcher/steam_acf.h](src/launcher/steam_acf.h) 支持多库扫描与安全删除。
- **测试套件扩充**：新增 `test_steam_overlay.c`、`test_gameplay_gamepad.sh`、`test_gameplay_audio.sh`，扩充 `test_gameplay_layout.cpp` 与 `test_steam_acf.c`，`ctest` 全部 `7/7` 项通过。

## 2026-12-25 - 实车 Phase 1/2/3 验证
- 在国产 Model Y 2022 (`Linux infoz 5.4.302-INFOZ`) 上完成只读诊断与隔离基准测试（全程临时目录 `/tmp/gameplay-tesla-verify`，结束后已清理，未触碰 `/tmp/allplay-tesla`）。
- **Phase 1**：核实 `AMD Ryzen Embedded V1807F`、`AMD Radeon Vega 1 Graphics (RADV RAVEN / Mesa 25.0.7 / Vulkan 1.4.305)`、10.43 GiB DEVICE_LOCAL 堆、15.41 GiB RAM、Wine 10.0 纯 64 位 ELF 封装、ALSA+PipeWire、GStreamer 1.26.5、SDL2 2.32.10、`libunwind.so.8`。
- **Phase 3 关键阻塞确认**：实测确认实车同时禁用 `CONFIG_IA32_EMULATION` 与 `CONFIG_MODIFY_LDT_SYSCALL` (`ENOSYS 38`)，且 AMD Zen 1 硅片 `%fs=0` + `MSR_FS_BASE` 触发 SIGSEGV，原生 Win32 PE 方案在原厂内核下被阻断。
- **Phase 2**：实车通过原生 Vulkan（540p 688 FPS / 720p 524 FPS / 1080p 204 FPS）以及 Wine 10.0 + DXVK v2.7.1 & v3.2.1 共 40/40 项 D3D11 离屏测试（`d3d11_stress` 720p 145.1 / 139.2 FPS，1080p 68.3 / 71.0 FPS；DXVK v3.2.1 自动回退 `Descriptor buffer` 且可用内存高约 100–120 MiB）。
- 新增 [docs/REAL_CAR_VERIFICATION_REPORT.md](docs/REAL_CAR_VERIFICATION_REPORT.md)。

## 2026-12-25 - Phase 3（本地 Wine 11 + Linux 5.4.302 验证）
- 完成 5 处 LDT/无 `int $0x80` 补丁及 QEMU Linux 5.4.302 验证。

## 2026-12-25 - Phase 2（本地开发与交叉编译）
- 下载校验 DXVK v2.7.1/v3.2.1，交叉编译 D3D11 测试套件与原生 Vulkan `vk_bench`。

## 2026-12-25 - Phase 1（只读诊断工具）
- 实现独立 x86_64 只读诊断工具 `gameplay-diag`。

## 2026-12-25 - Phase 0（调研与源码取证）
- 完成 `allplay-tesla` 分析与四份核心调研文档。
