# 中控屏可见显示与触控接入方案（GamePlayView / AllPlayView）

> **状态**：规划文档（已停止后台不可见的 `SuperTuxKart` `PID 28962`，未修改 `QtCar`、`compton-compositor` 或 `allplay-tesla`）。

---

## 一、实车根因（已实测确认）

Tesla `5.4.302-INFOZ` 的 X11 合成器（`compton-compositor` + `QtCar`）会将所有**未注册为 `QtCar` 应用插件窗口**的顶层窗口自动移到屏幕上方视口外（`y = -height`）：

```text
0x400014 "QtCar":         1920x1200+0+0      ← 原厂主界面
0x800001 "AllPlayView":   1180x1020+0+-1020  ← 已注册插件窗口（点击底栏图标后由 QtCar 显示并接收触控）
0x2a00008 "SuperTuxKart": 1920x1200+0+-1200  ← 独立窗口，被移至屏幕外
0x2e00001 "OR_TEST":      400x300+0+-300     ← 即使 override_redirect=True 也被移至屏幕外
```

因此：
- 裸 `DISPLAY=:0.0` + `xdotool` / `override_redirect=True` **均无法让游戏显示在中控屏上**。
- 合法、安全、零破坏的唯一方式是：**通过已注册的 `QtCar` 插件窗口作为容器嵌入显示与转发触控**。

---

## 二、两种接入方案对比

| 维度 | 方案 A：MVP 快速验证（复用 `AllPlayView`） | 方案 B：正式方案（独立 `GamePlayView` 插件） |
| --- | --- | --- |
| **改动范围** | 不注册新插件；仅在游戏模式临时将游戏窗口嵌入 `AllPlayView` (`0x800001`) | 按 `allplay-tesla/src/plugin/` 架构新增独立 `libGamePlayView.so` + 底栏图标 |
| **是否影响 CarPlay** | 游戏运行时临时占用 `AllPlayView` 窗口，退出自动恢复 | **零影响**，CarPlay 与游戏中心彻底独立 |
| **画面尺寸** | `1180×1020`（或随 `AllPlayView` 展开面板调整） | `1180×1020` 起步，支持展开大窗口 |
| **触控转发** | 复用 `AllPlayView` 现有 `_CARPLAY_VIEW_TOUCH` / X11 事件 | 原生支持触控转鼠标 + 实体手柄直通 |
| **安全门控** | 手动驻车验证 | 复用 `allplay-tesla` 驻车状态信号（非 P 档自动暂停/退回） |
| **实施速度** | **快（最快当天可见实景）** | 中等（需 Qt4 头文件编译新插件并注册图标） |

---

## 三、技术实现要点（方案 A / B 通用）

1. **窗口嵌入**：
   - 使用小型 X11 托管器 `game_embed`：创建游戏进程 → 等待其顶层 X11 窗口（例如 `SuperTuxKart` 或 Wine `ManicMiners-Win64-Shipping.exe`）→ 调用 `XReparentWindow(d, game_win, parent_win, 0, 0)` + `XResizeWindow(d, game_win, w, h)` + `XMapRaised`。
   - 对原生支持 `SDL_WINDOWID` 的 SDL2 游戏（如 `SuperTuxKart`），可直接传入父窗口 ID，跳过 Reparent。
2. **输入路由**：
   - 触控：`parent_win` 收到的 `ButtonPress/Release/Motion` 直接由 `XSendEvent` 或 `XTest` 投递给 `game_win`。
   - 手柄：继续使用 `run_as_tesla` 保留 `input(106)` 组，直接避开 11 个虚拟 `teslakeyboard`。
3. **运行底座复用**：
   - Windows x86_64 游戏统一调用已验收的 **`/mnt/steam/runtime/bin/tesla-proton <game_id> <exe> [args...]`**。
   - 原生 Linux 游戏（`SuperTuxKart 1.5`、`OpenClonk 8.1`）各自保留独立启动脚本 + `run_as_tesla`。
4. **干净退出与回滚**：
   - 游戏退出或收到终止信号时，立即销毁子窗口、恢复 `AllPlayView` 原有状态（不留黑屏、不卡死 `QtCar`）。

---

## 四、建议落地顺序

1. **Step 1（MVP 验证，推荐先做）**：用 `SuperTuxKart 1.5`（1180×1020 窗口模式）先验证 **`game_embed` 嵌入 `AllPlayView` (`0x800001`)**，确认：
   - 点底栏 `AllPlay` 图标后中控屏真实可见 `SuperTuxKart`；
   - 手指触控可正常点击菜单；
   - 退出游戏后 `AllPlayView` / `QtCar` 完全恢复正常。
2. **Step 2**：同一套 `game_embed` 接入 **`tesla-proton`**，验证 `Manic Miners`（UE4.22）中控屏可见运行。
3. **Step 3**：在 `allplay-tesla` 风格下封装独立 **`GamePlayView`** 插件 + 简易游戏列表 UI + **P 档驻车安全门控**。

---

## 五、待你拍板

1. 先按 **Step 1（MVP 嵌入现有 `AllPlayView` 验证 `SuperTuxKart` 可见 + 触控）** 推进，还是直接开始搭建独立的 **`GamePlayView` 插件**？
2. 若选 Step 1，需要你确认当前允许我临时暂停车机上的 `carplay-view` 显示进程（测完立即恢复，不改任何持久配置）。
