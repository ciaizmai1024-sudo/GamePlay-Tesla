<p align="center">
  <img src="assets/gameplay.png" width="112" alt="GamePlay-Tesla 原创图标">
</p>

<h1 align="center">GamePlay-Tesla</h1>

<p align="center">面向 AMD 车机的独立纯 64 位本地游戏运行平台（Wine 11.0 WoW64 + DXVK 3.2.1 + gamescope FSR 1.0）· <strong>v0.5.3</strong></p>

<p align="center">
  <a href="#功能特性">功能</a> ·
  <a href="#实车基准结果">实测数据</a> ·
  <a href="#安装与使用">安装</a> ·
  <a href="#版权与法律声明">版权与合规</a> ·
  <a href="CHANGELOG.md">更新日志</a> ·
  <a href="docs/INSTALL_GAMEPLAY_VIEW.md">详细安装指南</a>
</p>

---

> [!IMPORTANT]
> - **需要 Root 权限**：部署 `GamePlayView` 应用栏插件及挂载持久化游戏镜像需要你对自有车机**已具备合法 `root` 权限**。**本项目不提供、不指导任何获取 `root`、越狱或漏洞利用的方法**。
> - **独立非官方项目**：本项目与 Tesla, Inc.、Valve Corporation、Hazelight Studios 或 EA 无任何隶属或授权关系。**不包含**任何 OTA 屏蔽、地理围栏解除、固件破解、Qt 头文件、Steam 客户端、商业 DLL 或游戏本体。
> - **仅限安全驻车（P 档）使用**：严禁在行驶中使用游戏画面或开启全屏模式。完整法律声明见 [DISCLAIMER.md](DISCLAIMER.md)。

## 项目简介

**GamePlay-Tesla** 在国产 Tesla Model Y（2022 AMD，Ryzen Embedded V1807F / `RADV RAVEN` / Mesa `25.0.7` / `1920×1200` `16:10` / `Linux 5.4.302-INFOZ`，`IA32_EMULATION=n`、`USER_NS=n`）上构建**纯 64 位、零 `rootfs` 改动、无串流/云游戏**的本地游戏运行底座，并提供仿照 `allplay-tesla` 设计的独立应用栏入口 **GamePlayView**。

## 功能特性

- **独立应用栏入口（`GamePlayView`）**：基于 `tmpfs`（`/usr/tesla/UI/apps/GamePlayView/`）注册，独立于 `AllPlayView`，不修改原厂 `rootfs`、不设开机自启；加载前校验宿主 GNU Build ID。
- **侧屏 / 全屏 / 关闭**：
  - 点击图标**默认以 `1180×1020` 侧屏打开**（保留原厂顶栏与底栏）；
  - 驻车 P 档确认后可切换 **`1920×1200` 无黑边沉浸全屏**（支持双指捏合退出手势及 `gamescope` FSR 1.0 缩放）；
  - 一键 **`Close`** 优雅退出游戏/会话并保留登录凭证与已下载游戏。
- **独立游戏音频通道**：通过 [scripts/gameplay-audio.sh](scripts/gameplay-audio.sh) 申请车机原生 `ROLE_GAME` 路由（`SINK_CABIN`），游戏启动时自动接管、退出后自动释放，不依赖 CarPlay 或其他媒体播放。
- **Steam 透明界面与好友邀请**：默认启用 `gameoverlayrenderer64` 与好友界面，工具栏提供 **`Overlay`** 按钮（`Shift + Tab`），透明界面打开时触屏自动切换为鼠标点击。
- **蓝牙手柄自动重连辅助**：提供 [scripts/gameplay-gamepad.sh](scripts/gameplay-gamepad.sh)（需在已授权蓝牙管理会话运行），针对已配对、受信任的 GameSir-Nova Lite 在搜到后主动连接或补连 HID 输入服务，不影响手机蓝牙。
- **默认打开 Steam 登录/游戏库界面**：在统一的 **`gamescope :1`** 会话内托管 Windows x64 `steam.exe`、`explorer.exe` 和启动的游戏，从根源消除跨显示 `BadWindow (0x1200003)`、`VK_SUBOPTIMAL_KHR` 和 `lock_display_devices` 报错；预置 CommonRedist 注册表键值避免 32 位安装器阻塞。
- **持久化内部游戏盘与可用空间显示**：支持利用加密 TLC 分区稀疏 ext4 镜像（实车已扩容至 `150 GiB`，不碰 `/mnt/usb` 行车记录仪）供 Steam 直接下载、更新与删除游戏；工具栏实时显示 `Free: X / Y`，内置 `gameplay-storage.sh` 与图形化 **Library** 页支持多库扫描及启动；直接删除已暂时停用，备份存档后请使用 Steam 官方卸载。稀疏镜像的逻辑剩余空间不等同于底层实际剩余空间。
- **纯 64 位运行时**：自研 Wine 11.0 WoW64 LDT 补丁绕过 `CONFIG_IA32_EMULATION=n`，运行正版《双人成行》实测 `PE32_COUNT = 0`，实车迁移至内部磁盘后 `/mnt/usb` 句柄引用为 `0`。

## 实车基准结果（《双人成行》3D 双人分屏 `gamescope` FSR 1.0）

| 模式（`sharp=6`） | 内部分辨率 → 输出 | 比例 / 黑边 | 双人分屏操控 FPS 稳态 | GPU（DXVK / sysfs） | 温度 | 报告与日志 |
| --- | --- | --- | --- | --- | ---: | --- |
| `gs540_unified` | `960×540 → 1920×1080` | `16:9` / 上下 60px | `59.9–60.1`（均值 `60.0`） | `75% / 86%` | `27.0°C` | [fsr_gs540_16x9_fps.log](experiments/games/ittakestwo/fsr_gs540_16x9_fps.log) |
| `gs576_16x9` | `1024×576 → 1920×1080` | `16:9` / 上下 60px | `59.6–60.4`（均值 `60.0`） | `81% / 94%` | `27.0°C` | [fsr_gs576_16x9_fps.log](experiments/games/ittakestwo/fsr_gs576_16x9_fps.log) |
| **`gs600_16x10`（推荐）** | **`960×600 → 1920×1200`** | **`16:10` / 零黑边** | **`59.9–60.5`（均值 `60.1`）** | **`79% / 88%`** | **`27.0°C`** | [fsr_gs600_16x10_fps.log](experiments/games/ittakestwo/fsr_gs600_16x10_fps.log) |
| **`gs640_16x10`（高画质）** | **`1024×640 → 1920×1200`** | **`16:10` / 零黑边** | **`59.9–60.1`（均值 `60.0`）** | **`83% / 93%`** | **`28.0°C`** | [fsr_gs640_16x10_fps.log](experiments/games/ittakestwo/fsr_gs640_16x10_fps.log) |

> 注：以上 FSR 数据采集于停放熄屏状态（`libsnap_icd.so` 离屏抓取 FSR 前交换链），所有 4 档均实现 `SUBOPTIMAL=0`、`LOCK_DISP=0`、`STEAM_READY=1`。亮屏 P 档物理显示叠加层级、`--audio-game` 出声与长时重负载章节温升仍标注为 `NOT_TESTED`。

## 安装与使用（摘要）

完整步骤见 [docs/INSTALL_GAMEPLAY_VIEW.md](docs/INSTALL_GAMEPLAY_VIEW.md)。

```sh
# 1. 编译宿主机工具与单元测试
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release \
  -DGPT_BUILD_LAUNCHER=ON -DGPT_BUILD_GAMEVIEW=OFF -DBUILD_TESTING=ON
cmake --build build/host -j && ctest --test-dir build/host --output-on-failure

# 2. 编译 GamePlayView 插件（需自行提供与固件匹配的 Qt 4.8.7 头文件）
export QT4_INCLUDE=/path/to/qt4/include
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DGPT_BUILD_LAUNCHER=ON -DGPT_BUILD_GAMEVIEW=ON
cmake --build build/release -j && cmake --install build/release --prefix dist/gameplay-tesla

# 3. 在已具备 root 权限且安全停放（P 档）的车机上安装到 tmpfs（可选创建 64GB 稀疏游戏盘）
sudo GPT_INIT_DISK_GB=64 ./scripts/gameplay-install.sh ./dist/gameplay-tesla

# 4. 自动卸载和磁盘清除暂时停用，避免误伤共享服务或丢失存档。
# 先正常退出并备份游戏数据，使用受支持的卸载和存储管理方式。
```

## 目录结构

```text
GamePlay-Tesla/
├── LICENSE / DISCLAIMER.md / NOTICE   # GPL-3.0 许可证、法务与商标免责声明、第三方声明
├── assets/                            # app.conf、透明手柄图标 gameplay.png 及 SVG 源稿
├── cmake/gameview/                    # 纯数值互操作 Build-ID/偏移参考配置
├── src/
│   ├── diagnostics/                   # Phase 1 只读兼容性诊断工具
│   ├── gameview/                      # GamePlayView QtCar 插件、layout 策略与 tmpfs 注册器
│   └── launcher/                      # gameplay-host 原生 X11 宿主机与 safe ACF 解析器
├── scripts/
│   ├── gameplay-install.sh            # root-only tmpfs 安装与图标注册
│   ├── gameplay-uninstall.sh          # 保守退出保护（不自动卸载或清除磁盘）
│   ├── gameplay-session.sh            # 统一 gamescope :1 Steam 登录/全屏 FSR 会话
│   ├── gameplay-audio.sh              # 独立 ROLE_GAME 游戏音频通道守护
│   ├── gameplay-gamepad.sh            # 已配对手柄蓝牙/HID 自动重连辅助
│   └── gameplay-storage.sh            # 持久化 ext4 游戏镜像与只读容量报告
├── docs/                              # 全阶段验证报告与 INSTALL_GAMEPLAY_VIEW.md
├── benchmarks/ / tests/               # 基准测试与本地单元测试
└── experiments/                       # 结构化结果与脱敏帧率日志
```

## 独立离线 CI

`bash tests/run_offline_ci.sh normal` 运行普通测试；`bash tests/run_offline_ci.sh sanitizers` 运行 ASan/UBSan 检查。GitHub Actions 对 push、pull_request 和手动运行执行两种矩阵。范围为纯 C/C++ 单元测试与临时目录下的存储保护测试，不构建、安装或执行车机集成、特权操作或真实车辆测试。

本次安全策略只在纯布局组件中验证：驻车状态未确认、倒车或告警时关闭两种游戏视图。它不能证明现有车机集成能获得可靠、持续的受支持安全状态；在这点得到确认前不要部署到车辆上。自动卸载和直接游戏删除暂时停用。详情见 [安全修复范围](docs/OFFLINE_SAFETY_REVIEW.md)。

### 可复查的历史性能数据

在普通电脑上执行 `python3 scripts/summarize_fps.py experiments/games/ittakestwo/fsr_*_fps.log`，可复查各阶段窗口的帧数、近似加权平均帧率及最差帧时间。分屏操控每档只有约 16 秒数据，不能代表长稳或物理屏幕实际输出；详见 [离线日志核验](docs/OFFLINE_FPS_SUMMARY.md) 。

### 普通电脑双手柄验收

新增独立、只读的桌面手柄输入检查工具，不依赖运行游戏或车辆。普通 PC 安装 Pygame 2 后，可按 [桌面双手柄验收说明](docs/DESKTOP_CONTROLLER_CHECK.md) 记录两个 OS 输入实例的独立按键、轴移动和一次人工断开/重新连接。CI 只使用替身数据，未证明实体手柄或游戏内输入。

## 核心文档索引

- [docs/INSTALL_GAMEPLAY_VIEW.md](docs/INSTALL_GAMEPLAY_VIEW.md) — `GamePlayView` 构建、安装、持久化硬盘与删除游戏指南
- [docs/ITTAKESTWO_GAMESCOPE_FSR_FULLSCREEN_REPORT.md](docs/ITTAKESTWO_GAMESCOPE_FSR_FULLSCREEN_REPORT.md) — `gamescope` FSR 1.0 全屏 60 FPS 与 `BadWindow` 根治报告
- [docs/ITTAKESTWO_ABC_OPTIMIZATION_REPORT.md](docs/ITTAKESTWO_ABC_OPTIMIZATION_REPORT.md) — A/B/C 画质与帧率优化对比
- [docs/ITTAKESTWO_REAL_CAR_FIRST_LAUNCH.md](docs/ITTAKESTWO_REAL_CAR_FIRST_LAUNCH.md) — 《双人成行》实车首次启动与双虚拟手柄验证
- [docs/STEAM_WIN64_REAL_CAR_REPORT.md](docs/STEAM_WIN64_REAL_CAR_REPORT.md) — Windows x64 Steam 实车验证报告
- [docs/CAR_AUDIO_ALLPLAY_INCIDENT_2026-12-26.md](docs/CAR_AUDIO_ALLPLAY_INCIDENT_2026-12-26.md) — 音频/转向镜头排查与防复发手册
- [docs/WINE11_WOW64_IA32_VERIFICATION.md](docs/WINE11_WOW64_IA32_VERIFICATION.md) — Wine 11.0 WoW64 纯 64 位内核验证

## 版权与法律声明

- 自有代码依据 **[GNU GPL-3.0](LICENSE)** 发布；应用栏 `tmpfs` 插件机制参考了开源项目 [allplay-tesla](https://github.com/ciaizmai1024-sudo/allplay-tesla)（GPL-3.0），并**刻意剔除**了一切 OTA 屏蔽、地理围栏修改及车辆控制拦截功能。
- 详细商标声明、Root 权限说明、反规避立场、无担保条款与第三方依赖清单见 **[DISCLAIMER.md](DISCLAIMER.md)** 与 **[NOTICE](NOTICE)**。
