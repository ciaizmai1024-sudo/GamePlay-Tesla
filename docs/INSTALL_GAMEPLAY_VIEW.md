# `GamePlayView` 构建、安装、使用与卸载指南

> **重要前提**：本文档所有车机部署步骤均**需要你已对自有车机具备合法 `root` 权限**。本仓库**不提供任何获取 `root` 的方法**。请先阅读 [DISCLAIMER.md](../DISCLAIMER.md)。

## 1. 架构概览

```text
车机应用栏 [GamePlay 图标]  (tmpfs: /usr/tesla/UI/apps/GamePlayView/)
        │
        ▼
libGamePlayView.so  (Build-ID 校验 -> ExternalInteractiveView, 保留原厂顶栏/底栏)
        │  默认侧屏 1180×1020  |  P 档驻车门控全屏 1920×1200  |  关闭回到 QtCar
        ▼
gameplay-host  (独立 X11 + Unix Socket 宿主机, 顶部 48px 触控工具栏)
   ├── [全屏 / 侧屏]   切换 1180×1020 侧屏 ↔ 1920×1200 FSR 1.0 全屏（需 P 档确认）
   ├── [Steam]        默认打开 Windows x64 Steam 登录/库界面（统一 gamescope :1 会话）
   ├── [Library]      解析 appmanifest_*.acf 列出已装游戏、剩余空间、启动、二次确认删除
   └── [Close]        优雅退出 gamescope + Steam + 游戏 + wineserver，保留凭证与已下载游戏
        │
        ▼
持久化磁盘 (ext4 loopback 镜像: /opt/games/usr/gameplay-games.img -> /mnt/gameplay-games)
   └── 绕过 /opt/games/usr 的 noexec 限制，提供 exec 权限，不碰 /mnt/usb 行车记录仪
```

## 2. 编译（在 Linux x86_64 电脑上进行）

### 2.1 仅编译宿主机与测试（无需 Qt4 头文件）

```sh
sudo apt-get install -y cmake g++ pkg-config libx11-dev
cmake -S . -B build/host -DCMAKE_BUILD_TYPE=Release \
  -DGPT_BUILD_LAUNCHER=ON -DGPT_BUILD_GAMEVIEW=OFF -DBUILD_TESTING=ON
cmake --build build/host -j
ctest --test-dir build/host --output-on-failure
```

### 2.2 完整编译（含 `libGamePlayView.so` 与宿主托管资源）

你需要自行准备与车机固件 Qt 版本一致的 **Qt 4.8.7 Linux 头文件**（本仓库不提供 Qt 头文件）：

```sh
export QT4_INCLUDE=/path/to/qt4/include   # 需包含 QtCore/QObject 与 QtCore/qglobal.h
cmake -S . -B build/release -DCMAKE_BUILD_TYPE=Release \
  -DGPT_BUILD_LAUNCHER=ON -DGPT_BUILD_GAMEVIEW=ON -DBUILD_TESTING=ON
cmake --build build/release -j
cmake --install build/release --prefix dist/gameplay-tesla
```

如果目标固件不是 `2026.26.200.11`，请先在你的构建目录中替换 [qtcar.buildids](../cmake/gameview/qtcar.buildids)、[qtcar.layout](../cmake/gameview/qtcar.layout) 与 [qtcar.appbox](../cmake/gameview/qtcar.appbox) 中的互操作参数。`libGamePlayView.so` 加载时会强制校验 GNU Build ID，不匹配则拒绝初始化以保护原厂界面。

## 3. 准备持久化游戏硬盘（推荐）

实车 `/opt/games/usr` 是加密 TLC 持久化分区（空闲约 `154.9 GB`），但原厂挂载参数带 `noexec,nosymfollow`。通过稀疏 ext4 镜像文件可获得完整 `exec` 权限，且**不改动 `/opt/games/usr/*.ssq` 或 `/mnt/usb` 行车记录仪 U 盘**（稀疏镜像仅按实际下载大小占用磁盘空间）。

```sh
# 在车机以 root 执行（创建 64GB 稀疏镜像并挂载到 /mnt/gameplay-games）：
sudo sh /mnt/steam/steam_verify/bin/gameplay-storage.sh init-disk 64
sudo sh /mnt/steam/steam_verify/bin/gameplay-storage.sh mount
sudo sh /mnt/steam/steam_verify/bin/gameplay-storage.sh status
```

> 若想复用现有 `/mnt/steam` 空间，也可通过环境变量 `GPT_STEAM_LIBRARY=/mnt/steam/steam_verify/steam` 指定库路径。

## 4. 安装与宿主托管

使用干净的安装目录。驻车、退出 Steam 并确认同步后，在已有可写 GamePlay 运行目录的环境执行：

```sh
./dist/gameplay-tesla/scripts/gameplay-install.sh
/mnt/steam/steam_verify/bin/gameplay-ui-recover.sh --status
```

安装器只更新 `/mnt/steam/steam_verify/bin` 并把视图包放在 `apps/GamePlayView`，不写原厂目录、不重启 QtCar、不设开机自启。**安装不等于注册**。只有具备受支持注册能力的平台应用管理器才能接收视图包、加载视图并将图标加入 Dock。本仓库没有经过验证的 Tesla 注册接口。

- `--status` 只读检查。`view=not-loaded` 表示原厂应用目录存在资源但视图未加载，`package-missing` 表示资源不齐，`unknown` 表示不可验证。`dock=unverified` 表示不能从库加载情况推断图标状态。
- `--once` 由已授权的宿主在前台激活时以普通 `tesla` 会话用户调用；`--watch` 是可选的本次会话观察器，二者互斥。仅在已加载、前台、有效 P 挡、零车速、存储可用且没有其他会话时打开等待页，不启动 Steam。每次访问或主界面更换后最多尝试一次。观察器随系统停止后不会自行驻留或自启。

## 5. 使用说明

### 5.1 默认侧屏启动与 Steam 登录

- 点车机应用栏中的 **GamePlay** 图标，默认以 **`1180×1020` 侧屏** 打开，保留顶部状态栏与底部应用栏。
- 默认标签页为 **Steam**，在统一的 `gamescope :1` 会话内直接显示 **Windows x64 Steam 登录界面**（支持手机扫码或账号密码登录，登录凭据保存在持久化目录中）。

### 5.2 下载游戏到持久化硬盘

在 Steam 客户端内：`设置 → 存储空间 → 添加驱动器`，选择挂载的持久化库目录（如 `Z:\mnt\gameplay-games`），后续点击安装的游戏都会直接下载到该持久化 ext4 镜像，重启不丢失。

### 5.3 侧屏 / 全屏 / 关闭

- **侧屏 ↔ 全屏**：点顶部工具栏 `[ Fullscreen ]`。车机版等待 QtCar 确认驻车及视口，独立 X11 模式仍需 `--park-confirmed`。车机必须确认有效 P 挡；无法确认时保留侧栏。
- **命令行直接体验已验证的全屏 FSR 会话**：
  ```sh
  # 默认 16:10 零黑边 960x600 -> 1920x1200 (2.00x FSR)
  /mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed
  # 高画质档 1024x640 -> 1920x1200
  /mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed --preset 640p
  # 启用车机官方 PipeWire 游戏音频节点 (/usr/share/alsa-tesla/alsa.game.conf)
  /mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed --audio-game
  ```
- **退出或重开游戏**：先退回侧栏，点右上角 `[ Close ]` 正常关闭当前游戏；它不会关闭 Steam。等云存档同步后，从库里点 `[ Play ]` 重开。`[ Hide ]` 只隐藏窗口，不等于退出。
- **重启整个 GamePlay 会话**：先正常退出游戏并等待云存档同步。切到原厂页面后，在车机终端执行 `printf 'close\n' | socat - UNIX-CONNECT:/tmp/gameplay-tesla.sock`，等待会话退出。驻车后按原启动方式重启宿主；可追加 `--idle` 先打开等待页，再点 Steam。

#### 离车自动退出（《双人成行》）

- 宿主识别游戏窗口后启动同用户的 `gameplay-sleep-watch.sh`。先看到屏幕开启或附件模式，再连续约 15 秒读到 `CD_displayState=0`，并检查动力电路关闭、驻车制动施加、无相反的挡位或运动读数，才会请求关闭该游戏。仅锁屏、从关屏状态启动、切应用都不会触发。此判断仅用于退出，不授权全屏。
- 请求前尝试将当前 `SaveData.Nuts` 复制并校验到 `home/.gameplay-backup/SaveData.Nuts`（保留一份）。备份失败会记录日志，仍尝试正常退出。保留 Steam 用于云同步；不会强杀进程，也不阻止车辆休眠。关屏不是系统休眠通知，游戏可能等待确认或被系统提前冻结，重要进度请手动退出并确认同步。
- 只在看到游戏时启动观察脚本，游戏或宿主退出后脚本结束。日志中 `game_close_requested` 仅表示已发出关闭请求，不代表游戏已退出或云同步完成。

### 5.4 管理与删除已安装游戏

- **图形界面**：点工具栏 `[ Library ]`，查看已安装游戏名称、AppID、占用空间及磁盘剩余空间；点 `[ Play ]` 启动，点 `[ Delete ]` 后再次点 **`[ Confirm? ]`** 二次确认安全删除。
- **命令行**：
  ```sh
  /mnt/steam/steam_verify/bin/gameplay-storage.sh list
  /mnt/steam/steam_verify/bin/gameplay-storage.sh delete <APPID>         # 预览待删除路径
  /mnt/steam/steam_verify/bin/gameplay-storage.sh delete <APPID> --yes   # 确认删除
  ```
  内置安全校验：仅允许删除 `steamapps/common/<installdir>` 内的目录与清单，拒绝路径穿越、越界软链；默认保护 `228980`（Steamworks 运行库）。

### 5.5 全屏画质与性能 HUD

- 侧栏顶部 `[ Full: … ]` 可循环选择全屏画质。以 `1920×1200` 视口为例：**流畅** `1152×720`、**均衡（默认）** `1280×800`、**清晰** `1440×900`、**原生** `1920×1200`。前三档请求 Gamescope FSR 1.0，原生档不请求放大。复杂关卡掉帧时先选流畅，不保证所有关卡都能达到 60 FPS。
- 驻车并登录 Steam，在侧栏选档，再点 `[ Library ]` → 《双人成行》旁的 `[ Full: 档位 ]`。先等全屏和 Gamescope 尺寸确认，再向 Steam 传递窗口和分辨率参数，超时取消。普通侧栏 `[ Play ]` 不强制全屏尺寸；从 Steam 自身启动不经过本工具的参数设置。
- `Target` 是目标尺寸，`GS` 是嵌套显示，`DXVK` 是最近的游戏交换链缓冲区（不等同于引擎内部渲染尺寸），`View` 是宿主视口。`matched` 表示 GS 与 DXVK 都匹配目标；`unverified` 表示缺少游戏数据。`mismatch` 时先正常退出游戏、等云同步，再用 `[ Full: 档位 ]` 重开。`FSR --` 表示没有反馈。终端可用 `printf 'quality status\n' | socat - UNIX-CONNECT:/tmp/gameplay-tesla.sock` 查看。
- `[ HUD ]` 在游戏右上角显示最近的 Gamescope 合成帧率（`Display FPS`，不是游戏引擎 FPS）、渲染分辨率、CPU/GPU 使用率与温度、系统内存、显存和 GTT。每秒刷新，不拦截触摸；缺失指标显示 `--`。
- 可从车机终端设置：`printf 'debug on\n' | socat - UNIX-CONNECT:/tmp/gameplay-tesla.sock`。关闭用 `debug off`；切档用 `quality smooth`、`quality balanced` 或 `quality sharp` 或 `quality native`。全屏没有工具栏，可在进入全屏前设置或用上述命令。

### 5.6 窗口与音频恢复

- 游戏中用 `[ Overlay ]` 切换 Steam 浮层；没有游戏运行时，`[ Close Chat ]` 尝试关闭当前获得焦点的好友或聊天窗口。
- GamePlay 插件还未加载或主界面掉线时，音频守护会释放 GamePlay 自己的音频通道，避免只听见声音。

## 6. 卸载与回滚

```sh
# 停止进程、清理 tmpfs 与 socket，保留持久化游戏镜像与 Steam 凭证：
sudo /mnt/steam/steam_verify/bin/gameplay-uninstall.sh

# 如需连同持久化游戏镜像一并删除（不可恢复）：
sudo /mnt/steam/steam_verify/bin/gameplay-uninstall.sh --purge-disk
```

由于 `/usr/tesla/UI/apps` 为 `tmpfs`，重启车机即可完全清除应用栏图标。

## 7. 当前验证状态（诚实边界）

| 项目 | 状态 |
| --- | --- |
| Windows x64 Steam + Wine 11.0 + DXVK 3.2.1 实车登录与游戏库 | **PASS** |
| 《双人成行》实车 `gamescope :1` 统一会话 FSR `1920×1200` 双人 60 FPS | **PASS**（熄屏离屏基准） |
| `gameplay-host` / `steam_acf` / `GamePlayLayout` 编译与单元测试 | **PASS**（见构建输出） |
| `gameplay-storage.sh` 安全删除与 `sh -n` 校验 | **PASS**（本地测试） |
| `GamePlayView` 实车应用栏图标注入与触控实看（亮屏 P 档） | **NOT_TESTED** |
| `gameplay-host` 与 `gamescope` 实车亮屏内嵌交互与 `--audio-game` 出声 | **NOT_TESTED** |
