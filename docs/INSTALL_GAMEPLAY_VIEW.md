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

### 2.2 完整编译（含车机 `libGamePlayView.so` 与图标注册工具）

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

## 4. 安装到车机（需 root，仅写入 `tmpfs`，不改 `rootfs`）

将 `dist/gameplay-tesla` 与 `scripts/` 传至车机临时目录后，以 `root` 执行：

```sh
# 确认车辆安全停放（P 档）后再执行：
sudo GPT_INIT_DISK_GB=64 ./scripts/gameplay-install.sh ./dist/gameplay-tesla
```

脚本会：
1. 检查 `root` 权限与 `x86_64` 架构；
2. 检查 `/usr/tesla/UI/apps` 确认为 `tmpfs`（否则立即中止，绝不写入 `rootfs`）；
3. 部署 `libGamePlayView.so`、`app.conf`、`gameplay.png` 至 `/usr/tesla/UI/apps/GamePlayView/`；
4. 部署 `gameplay-host`、`gameplay-storage.sh`、`gameplay-session.sh`、`gameplay-uninstall.sh` 至 `/mnt/steam/steam_verify/bin/`；
5. 调用 `gameplay_ptrace_call` + `gameplay_sched4.so` 在 `QtCar` 事件循环内注册 **GamePlay** 应用栏图标；
6. **不添加任何开机自启**，重启车机自动恢复原厂状态。

## 5. 使用说明

### 5.1 默认侧屏启动与 Steam 登录

- 点车机应用栏中的 **GamePlay** 图标，默认以 **`1180×1020` 侧屏** 打开，保留顶部状态栏与底部应用栏。
- 默认标签页为 **Steam**，在统一的 `gamescope :1` 会话内直接显示 **Windows x64 Steam 登录界面**（支持手机扫码或账号密码登录，登录凭据保存在持久化目录中）。

### 5.2 下载游戏到持久化硬盘

在 Steam 客户端内：`设置 → 存储空间 → 添加驱动器`，选择挂载的持久化库目录（如 `Z:\mnt\gameplay-games`），后续点击安装的游戏都会直接下载到该持久化 ext4 镜像，重启不丢失。

### 5.3 侧屏 / 全屏 / 关闭

- **侧屏 ↔ 全屏**：点顶部工具栏 `[ Fullscreen ]` 切换至 `1920×1200`（默认 `960×600 → 1920×1200` AMD FSR 1.0 零黑边，`sharp=6`）。**仅在确认驻车 P 档时允许全屏**，非 P 档或被倒车/警示覆盖时自动拒绝或退回侧屏/关闭。
- **命令行直接体验已验证的全屏 FSR 会话**：
  ```sh
  # 默认 16:10 零黑边 960x600 -> 1920x1200 (2.00x FSR)
  /mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed
  # 高画质档 1024x640 -> 1920x1200
  /mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed --preset 640p
  # 启用车机官方 PipeWire 游戏音频节点 (/usr/share/alsa-tesla/alsa.game.conf)
  /mnt/steam/steam_verify/play_itt_fullscreen_fsr.sh --park-confirmed --audio-game
  ```
- **关闭**：点工具栏右上角 `[ Close ]`（或通过 socket 发送 `close`），会优雅终止 `gamescope`、`Steam`、游戏和 `wineserver`，完整保留登录凭证与已下载游戏。

### 5.4 管理与删除已安装游戏

- **图形界面**：点工具栏 `[ Library ]`，查看已安装游戏名称、AppID、占用空间及磁盘剩余空间；点 `[ Play ]` 启动，点 `[ Delete ]` 后再次点 **`[ Confirm? ]`** 二次确认安全删除。
- **命令行**：
  ```sh
  /mnt/steam/steam_verify/bin/gameplay-storage.sh list
  /mnt/steam/steam_verify/bin/gameplay-storage.sh delete <APPID>         # 预览待删除路径
  /mnt/steam/steam_verify/bin/gameplay-storage.sh delete <APPID> --yes   # 确认删除
  ```
  内置安全校验：仅允许删除 `steamapps/common/<installdir>` 内的目录与清单，拒绝路径穿越、越界软链；默认保护 `228980`（Steamworks 运行库）。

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
