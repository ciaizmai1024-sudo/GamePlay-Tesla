# 兼容性矩阵（Phase 0）

> 验收状态约定：`PASS` / `FAIL` / `BLOCKED` / `NOT_TESTED`。本表中实车项均尚未实测。

## 一、总体方案对比矩阵

| 维度 | 方案 A：原厂 Wine 10 + DXVK + Win Steam | 方案 B：独立 Wine 11 (WoW64) + DXVK + Win Steam | 方案 C：独立纯 64 位 Wine + DXVK（无启动器） | 方案 D：原生 Linux x86_64 游戏 |
| --- | --- | --- | --- | --- |
| 原厂组件侵入 | 零修改，仅独立 `WINEPREFIX` | 零修改，独立目录 `/opt/games/...` | 零修改，独立目录 | 零修改 |
| Win64 PE 支持 | 预期支持 (`NOT_TESTED`) | 预期支持 (`NOT_TESTED`) | 预期支持 (`NOT_TESTED`) | 不适用 |
| Win32 PE（`IA32_EMULATION=n`） | **无 WoW64，不可用** | 上游 `int $0x80` 预计 FAIL；**LDT 补丁版待 Phase 3 实测** | 不支持（纯 64 位） | 不适用 |
| `CONFIG_USER_NS=n` 影响 | 不影响 Linux USER_NS | 不影响 Linux USER_NS | 无影响 | 影响容器/Steam Runtime/CEF 沙箱 |
| 所需存储开销（运行时） | ~50–150 MB (DXVK + prefix) | ~0.5–1.5 GB (Wine 11 + DXVK + prefix) | ~0.3–1 GB | 按游戏本体 |
| 依赖 32 位 Linux 库 (`/lib32`) | 否 | 否 | 否 | 视游戏而定 |
| 适合目标：《双人成行》 | 取决于 Win Steam 是否全 64 位 | **首选完整兼容方案** | 仅适用于无外部启动器的合法 64 位版本 | 无官方原生 Linux 版 |
| 当前状态 | `NOT_TESTED` | `NOT_TESTED`（本地验证中） | `NOT_TESTED` | `NOT_TESTED` |

## 二、车机内核配置影响矩阵（待 Phase 1 实车核实）

| 内核选项 | 此前记录 | Wine 10 (64-bit) | Wine 11 WoW64 (上游) | Wine 11 WoW64 (LDT 补丁) | Win Steam | Linux Steam | DXVK |
| --- | --- | --- | --- | --- | --- | --- | --- |
| `CONFIG_IA32_EMULATION` | `not set` | 无影响 | **阻塞**（`alloc_fs_sel`/`modify_ldt` 使用 `int $0x80`） | 绕过 `int $0x80`；依赖 `MODIFY_LDT_SYSCALL` | 若含 PE32 则受影响 | **严重阻塞**（需 32 位 ELF） | 无影响（64 位） |
| `CONFIG_MODIFY_LDT_SYSCALL` | **未知**（待查） | 无影响 | 无直接改善（仍走 `int $0x80`） | **必需** | 若走 LDT 则必需 | 不适用 | 无影响 |
| `CONFIG_USER_NS` | `not set` | 无影响 | 无影响 | 无影响 | 不依赖 Linux USER_NS（CEF 用 Win 沙箱） | **阻塞**（pressure-vessel / CEF） | 无影响 |
| `CONFIG_BINFMT_MISC` | `not set` | 无影响（显式调用 wine） | 无影响 | 无影响 | 无影响 | 无影响 | 无影响 |
| `CONFIG_FUSE_FS` | `not set` | 无影响 | 无影响 | 无影响 | 无影响 | 影响 AppImage/部分 FUSE 工具 | 无影响 |
| `CONFIG_OVERLAY_FS` | `not set` | 无影响 | 无影响 | 无影响 | 无影响 | 影响部分容器运行时 | 无影响 |
| 内核版本 `5.4.302` | 已记录 | 支持（回退 wineserver/esync） | 不支持 NTSYNC (6.14+) 与 fsync (5.16+) | 同左 | 支持 | 支持 | 需实测 `amdgpu` + RADV 1.4.317 表现 |

## 三、图形与多媒体组件矩阵

| 组件 | 车机记录 / 发现 | 目标用途 | 风险点 | 状态 |
| --- | --- | --- | --- | --- |
| AMD Vega 11 (RADV) | `/dev/dri/renderD128`, Vulkan 1.4.317 | DXVK / 原生 Vulkan 渲染 | 256MB 固定显存 + 共享带宽 | `NOT_TESTED` |
| OpenGL / radeonsi | `radeonsi_dri.so` | WineD3D 对照 / 备用 | 性能低于 DXVK | `NOT_TESTED` |
| DXVK v2.7.1 | 待本地下载校验 | D3D11→Vulkan 对照 1 | 需验证 Wine 10/11 加载 | `NOT_TESTED` |
| DXVK v3.2.1 | 待本地下载校验 | D3D11→Vulkan 对照 2（低内存 `dxbc-spirv`） | `VK_EXT_descriptor_heap` 在 5.4 内核下的稳定性 | `NOT_TESTED` |
| ALSA / PipeWire | 实车记录含 ALSA；AllPlay 使用 PipeWire + `audioctl` | 游戏音频输出 | 需确认两者并存关系与非特权权限 | `NOT_TESTED` |
| GStreamer 1.26.5 | 已记录 | `winegstreamer` 过场视频解码 | 插件完整性、VA-API 可用性 | `NOT_TESTED` |
| SDL2 / WineBus / XInput | 已记录 | 双手柄输入 | 玩家编号稳定性、不得抢占方向盘设备 | `NOT_TESTED` |
| Qt 4.8.7 / X11 | 已记录，1920×1200 | Phase 7 游戏中心 UI | Build ID 严格匹配、倒车避让 | `NOT_TESTED` |

## 四、目标游戏组件矩阵：《双人成行》

| 项目 | 信息 | 状态 |
| --- | --- | --- |
| Steam AppID | `1426210`（本体）/ `2995920`（好友通行证） | 已确认 |
| 主程序 | `Nuts/Binaries/Win64/ItTakesTwo.exe`（64 位 UE4, D3D11） | 已确认 |
| EA App 依赖 | 已于 2024-05-29 移除 | 已确认 |
| 离线本地分屏 | 支持 Steam 离线模式，无需 EA 账号 | 已确认 |
| Steam Deck 认证 | Verified / ProtonDB Gold | 已确认 |
| 最低目标 | 960×540，平均 ≥ 30 FPS | `NOT_TESTED` |
| 标准目标 | 1280×720，平均 ≥ 30 FPS | `NOT_TESTED` |
| 理想目标 | 1280×720，稳定 30 FPS，1% Low ≥ 25 FPS | `NOT_TESTED` |
