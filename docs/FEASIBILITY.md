# GamePlay-Tesla 可行性分析报告（Phase 0）

> 文档状态：基于 2026-12-25 公开资料、上游源码直接核验及 `allplay-tesla` 本地源码分析。**尚未连接实车验证**，所有实车参数标为“待 Phase 1 复核”。

---

## 一、核心结论速览

| 关键问题 | 调研结论 | 证据等级 |
| --- | --- | --- |
| **Q1. `CONFIG_IA32_EMULATION=n` 下原厂/上游 Wine WoW64 能否直接运行 Win32 PE？** | **上游 Wine 11.0 源码存在直接阻塞**：`dlls/ntdll/unix/signal_x86_64.c` 的 `alloc_fs_sel()` 与 `modify_ldt()` 硬编码 `int $0x80`（IA-32 syscall）。Linux 5.4.302 在 `CONFIG_IA32_EMULATION=n` 时编译掉了 `entry_INT80_compat`。**但** `__USER32_CS` (`0x23`) 仍在 GDT 中，且原生 64 位 `syscall(__NR_modify_ldt)` 未被 `CONFIG_IA32_EMULATION` 屏蔽（仅受 `CONFIG_MODIFY_LDT_SYSCALL` 控制）。因此存在**最小补丁（64 位 `modify_ldt` + LDT 回退路径）使 WoW64 在 `IA32_EMULATION=n` 下运行 Win32 PE 的理论可能**，需在 Phase 3 通过真实 Linux 5.4.302 内核实验验证。 | **源码直接核验**（待 Phase 3 实验确认） |
| **Q2. 原厂 Wine 10 + DXVK 能否运行纯 64 位 D3D11 游戏？** | 理论上可行。车机报告 Vulkan API **1.4.317**（`libvulkan_radeon.so` / RADV），已满足 DXVK 2.7.1 与 DXVK 3.2.1 的驱动要求；Wine 10 具备 `x86_64-unix`、`x86_64-windows`、`winevulkan`、`winebus`、`xinput`、`winealsa`、`winegstreamer`。需 Phase 2 实测确认非软件渲染及 DLL/符号兼容性。 | **待实车 Phase 2 验证** |
| **Q3. 《双人成行》是否依赖 EA App？** | **不再依赖**。2024-05-29 更新已移除 Steam 版 EA App 启动器强制依赖，游戏成为 Steam Deck Verified；本地分屏合作支持离线模式且无需 EA 账号。 | **官方公告核验** |
| **Q4. Windows 版 Steam 是否已完全 64 位化？** | Valve 于 **2026-01-01** 正式终止对 32 位 Windows 系统的支持，核心客户端 `steam.exe` 与 `steamwebhelper.exe` 已迁移至 x86_64。但为兼容 32 位游戏，目录中仍保留部分 32 位 helper/overlay/redistributable 组件（如 32 位 `steamclient.dll` / `gameoverlayrenderer.dll`）。仍需 Phase 4 实测完整安装/更新/启动链路。 | **官方/媒体核验（细节待 Phase 4 实测）** |
| **Q5. Vega 11 运行《双人成行》性能预期？** | 桌面 Ryzen 5 2400G / 3400G（双通道 DDR4 + Vega 11）低中画质下：720p 约 45–60 FPS、900p 约 35–45 FPS、1080p 约 25–35 FPS。车机为 4C8T Ryzen Embedded V1807F（256MB 固定显存 + 共享内存，无独显，受热功耗与内存带宽约束），因此设定 **720p / 渲染比例 75% / 锁 30 FPS** 作为初始目标具备合理性，但须以实车数据为准。 | **参考基准（非车机实测）** |

---

## 二、参考项目 `allplay-tesla` 可复用工程经验分析

通过阅读本地 `/home/wubin/github/allplay-tesla`（remote: `https://github.com/ciaizmai1024-sudo/allplay-tesla.git`）的 `README.md`、`DEVELOPMENT.md`、`CMakeLists.txt`、`src/supervisor/carplay_supervisor.c`、`src/common/vehicle_sample.h`、`src/plugin/qtcar_window.h`、`special/legacy/restart_media.sh`，提炼以下可直接复用（架构借鉴，不直接修改原仓库）的设计：

1. **进程监督架构（`src/supervisor/carplay_supervisor.c`）**
   - 非特权用户运行（检查 `geteuid() == 0` 拒绝以 root 运行业务进程）。
   - `setsid()` + `PR_SET_PDEATHSIG=SIGKILL` 保证子进程不孤立。
   - 独立心跳管道 + `waitpid(WNOHANG)` + 指数退避重启（1s→16s，稳定 30s 复位）。
   - 固定宽度的状态文件原子 `pwrite` 更新，避免竞争与文件膨胀。
   - **可直接用于 GamePlay-Tesla 的游戏进程/X11 容器/监控 daemon 管理**。

2. **原厂 PPID-1 清理机制适配（`special/legacy/restart_media.sh`）**
   - 车机 `/sbin/runmode_helper` 的 `orphaned_pids()` 会在 runlevel 变化时清理未知 PPID-1 进程。
   - AllPlay 使用只读 rootfs 下的内存临时副本 + `mount --bind` 注入白名单（不修改 SquashFS），重启自动恢复。
   - GamePlay-Tesla 部署时需独立追加白名单条目且不破坏 AllPlay 已有条目。

3. **只读诊断与 U 盘导出模式（`DEVELOPMENT.md` / `src/usb`）**
   - 独立低依赖诊断程序，严格区分“未知”与“正常/异常”，不导出个人敏感信息。
   - 阶段 1 `gameplay-diag` 沿用此原则：默认只读、无侵入、结构化 JSON 输出。

4. **驻车状态与安全门控（`src/common/vehicle_sample.h` & `src/plugin/`）**
   - AllPlay 强调“关键车辆状态未知时禁止执行敏感操作”（如维修模式退出补电、前排切栈、驻车视频广播）。
   - Qt 4.8.7 插件绑定宿主窗口并校验 `libQtCarGUI` / `libQtCarUIFramework` / `libQtCore` 的 **GNU Build ID**，不匹配拒绝加载。
   - Phase 7 游戏中心 UI 必须继承同一安全策略：**仅 P 挡且车速为 0 时允许启动/运行；离开 P 挡或状态未知时立即暂停并让出显示与输入**。

5. **音频与运行环境（`restart_media.sh`）**
   - AllPlay 实车脚本使用 `PIPEWIRE_RUNTIME_DIR=/var/run/pipewire`、`PIPEWIRE_CONFIG_NAME=client.conf`、`chpst -u tesla:tesla:pipewire:audio` 及 `/usr/bin/audioctl stream-dump` 检测音频流状态。
   - **重要核实点**：任务说明中的车机检测记录列出了 `ALSA` 与 `GStreamer 1.26.5`，而 AllPlay CN 2026.26.200.11 实际通过 PipeWire (`mediaserver` sink) 和 `audiod` 工作！因此 Phase 1 诊断工具必须同时检测 ALSA、PipeWire 与 `audioctl`。

6. **独立构建与隔离打包**
   - 全部输出位于 `build/`、`dist/`，支持完全离线/断网 Docker 构建；部署到独立目录（如 `/opt/games/gameplay-tesla`），避免与 `/tmp/allplay-tesla` 冲突，具备完整卸载与回滚脚本。

---

## 三、关键技术专项分析（附来源与源码证据）

### 3.1 Steam Windows 客户端 64 位迁移与架构现状

- Valve 官方公告确认于 **2026-01-01** 终止对 32 位 Windows（Windows 10 32-bit）的支持；64 位 Windows 上客户端已完成向 64 位（x86_64）迁移。
  - 来源：<https://store.steampowered.com/> / Steam Support 32-bit Windows EOL 公告（搜索结果引自 `steampowered.com` / `techpowerup.com` / `igorslab.de`）
- **组件架构现状**：
  - `steam.exe`：已迁移至 64 位 x86_64。
  - `steamwebhelper.exe`（CEF 嵌入式浏览器）：已迁移至 64 位 x86_64。
  - `SteamSetup.exe` / 更新器 / `steamservice.exe` / `steamclient.dll` / `gameoverlayrenderer.dll`：部分公开资料指出**安装引导器、提权服务以及用于挂接 32 位游戏的兼容库可能仍存在 32 位 PE 二进制**（官方未逐文件公开完整架构清单）。
  - **结论**：不得在未下载官方安装包并执行 `file`/`objdump` 检测前假定 Windows Steam 完全不含 PE32。需在 Phase 4 对真实官方包逐文件审计。

### 3.2 Linux ELF32 执行 vs Windows PE32 执行（本质区别）

| 维度 | Linux ELF32 | Windows PE32（传统 Wine） | Windows PE32（Wine 10/11 新版 WoW64） |
| --- | --- | --- | --- |
| 宿主用户空间库 | 需要 `/lib32` / `i386-linux-gnu` | 需要 `i386-unix` + `/lib32` | **不需要** Linux 32 位库（PE32 通过 thunk 调用 64 位 `*-unix`） |
| CPU 执行模式 | 32 位兼容模式（`CS=0x23`） | 32 位兼容模式（`CS=0x23`） | **仍需 CPU 进入 32 位兼容模式（`CS=0x23`）执行 PE32 指令** |
| Linux 系统调用方式 | `int $0x80` / `sysenter` / `syscall32` | `int $0x80` / `sysenter` | WoW64 CPU thunk 跳转回 64 位（`ljmp` 到 `CS=0x33`）发 64 位 `syscall`；**但线程初始化的 `alloc_fs_sel`/`modify_ldt` 在上游 Wine 11.0 源码中仍使用 `int $0x80`** |
| 受 `CONFIG_IA32_EMULATION=n` 影响 | **完全无法执行** | **完全无法执行** | **上游未修改版本触发 `int $0x80` → 预计 SIGSEGV** |

### 3.3 一手源码证据：Linux 5.4.302 内核与 Wine 11.0

#### A. Linux 5.4.302 `CONFIG_IA32_EMULATION=n` 的真实源码边界

直接拉取 `git.kernel.org` `v5.4.302` 源码验证：

1. **`arch/x86/include/asm/segment.h`**：
   - 第 189–191 行：`GDT_ENTRY_DEFAULT_USER32_CS = 4`、`GDT_ENTRY_DEFAULT_USER_DS = 5`、`GDT_ENTRY_DEFAULT_USER_CS = 6`。
   - 第 217 行：`#define __USER32_CS (GDT_ENTRY_DEFAULT_USER32_CS*8 + 3)` → **`0x23`**。
   - **未受 `CONFIG_IA32_EMULATION` 宏包裹**。
2. **`arch/x86/kernel/cpu/common.c`**：
   - 第 133–135 行（`#ifdef CONFIG_X86_64` 内）：`GDT_ENTRY_DEFAULT_USER32_CS` 始终初始化为 `0xc0fb`（32 位用户态代码段描述符）。
   - 第 1853 行：`wrmsr(MSR_STAR, 0, (__USER32_CS << 16) | __KERNEL_CS);` 始终执行。
   - 第 1856 行：**`#ifdef CONFIG_IA32_EMULATION`** 仅包裹 `MSR_CSTAR` (`entry_SYSCALL_compat`)、`SYSENTER`、`entry_INT80_compat` 等 32 位系统调用入口！
3. **`arch/x86/Kconfig`**：
   - 第 2464 行：`CONFIG_MODIFY_LDT_SYSCALL` 默认 `y`（独立于 `CONFIG_IA32_EMULATION`），控制 64 位原生系统调用 `__NR_modify_ldt`（154）。
   - 第 2931 行：`CONFIG_IA32_EMULATION` 仅控制 compat ELF/syscall/sigaction。
4. **`arch/x86/kernel/ldt.c`**：不含 `CONFIG_IA32_EMULATION` 依赖。

- 来源：
  - <https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/arch/x86/include/asm/segment.h?h=v5.4.302>
  - <https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/arch/x86/kernel/cpu/common.c?h=v5.4.302>
  - <https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/arch/x86/Kconfig?h=v5.4.302>
  - <https://git.kernel.org/pub/scm/linux/kernel/git/stable/linux.git/plain/arch/x86/kernel/ldt.c?h=v5.4.302>

#### B. Wine 11.0 源码中的 `int $0x80` 调用点与 LDT 回退路径

直接拉取 `gitlab.winehq.org/wine/wine/-/raw/wine-11.0/` 验证（Wine 11.0 稳定版发布于 2026-01-13，官方源码包 `https://dl.winehq.org/wine/source/11.0/wine-11.0.tar.xz`；此外 2026-11-29 已有 Wine 11.23 开发版与 12.0-rc2）：

1. **`dlls/ntdll/unix/signal_x86_64.c`**：
   - 第 104–127 行：`alloc_fs_sel()` 切换栈至 32 位地址，执行 `movl $0xf3,%eax` (`SYS_set_thread_area`) + **`int $0x80`**。
   - 第 143–164 行：`modify_ldt()` 切换栈至 32 位地址，执行 `movl $0x7b,%eax` (`SYS_modify_ldt`) + **`int $0x80`**。
   - 第 2850–2858 行（`signal_init_process`）：
     ```c
     #ifdef __linux__
         cs32_sel = 0x23;
         fs32_sel = alloc_fs_sel( -1, wow_teb );
     #elif defined(__APPLE__)
         cs32_sel = ldt_alloc_entry( ldt_make_cs32_entry() );
     #endif
     ```
   - 第 2785–2793 行（`signal_alloc_thread`）：**已内置 `!fs32_sel` 时的 LDT 回退分支**：
     ```c
     if (!fs32_sel) {
         thread_data->fs = ldt_alloc_entry( ldt_make_fs32_entry( wow_teb ));
         if (!thread_data->fs) return STATUS_TOO_MANY_THREADS;
     }
     ```
   - 第 2733 行（`ldt_set_entry`）：调用 `modify_ldt( &ldt_info )`。
2. **`dlls/wow64cpu/cpu.c`**：
   - 使用远跳转 `ljmp *(%r14)` 在 `cs32_sel (0x23)` 与 `cs64_sel (0x33)` 间切换，不依赖 `int $0x80`。
3. **关键推论（待 Phase 3 实验证伪或证实）**：
   - **未经修改的上游 Wine 11.0 WoW64** 在 `CONFIG_IA32_EMULATION=n` 下调用 `alloc_fs_sel` 的 `int $0x80` 时预计崩溃（SIGSEGV）。
   - **最小补丁方案**：将 `modify_ldt()` 改为直接调用原生 64 位 `syscall(__NR_modify_ldt, 0x11, &ldt_info, sizeof(ldt_info))`（且不调用 `alloc_fs_sel()` 使 `fs32_sel = 0`，走内置 LDT 回退路径），则 **理论上有机会** 在 `CONFIG_IA32_EMULATION=n` 且 `CONFIG_MODIFY_LDT_SYSCALL=y` 的 Linux 5.4.302 上运行 Win32 PE！
   - **局限**：① 需确认车机实测 `CONFIG_MODIFY_LDT_SYSCALL=y`（以及未被 seccomp/XPin/AppArmor 禁止）；② LDT 最多 8192 项，对多进程/多线程普通程序充足，但需实测信号投递、异常处理与 `fs` 寄存器恢复；③ 若 Win32 程序自身直接内联 `int $0x80` 或 `sysenter`，仍会崩溃（正常 Windows 程序不会这样做）。

- 来源：
  - <https://gitlab.winehq.org/wine/wine/-/raw/wine-11.0/dlls/ntdll/unix/signal_x86_64.c>
  - <https://gitlab.winehq.org/wine/wine/-/raw/wine-11.0/dlls/wow64cpu/cpu.c>
  - <https://dl.winehq.org/wine/source/11.0/wine-11.0.tar.xz>

### 3.4 Linux 5.4 对新版 Wine 11 与 DXVK 的兼容性

- **NTSYNC**：Wine 11.0 新增原生 NTSYNC 同步支持，但内核需要 **Linux 6.14+** 才原生包含 `/dev/ntsync`。Linux 5.4.302 缺少 NTSYNC，Wine 将自动回退到 wineserver（或 esync/fsync；注意 **fsync (`futex_waitv`) 需 Linux 5.16+**，5.4 仅支持 esync / wineserver）。
- **Wine 11.0 运行本身**：除上述 `int $0x80` 问题外，纯 64 位 Wine 11.0 可在 Linux 5.4 + glibc 2.41 上运行（仍需在 Phase 3 本地 5.4.302 VM 中验证）。
- **DXVK**：DXVK 核心依赖用户态 Vulkan 驱动（RADV）而非高版本内核接口；车机已报告 Vulkan **1.4.317**，但需注意 Linux 5.4 的 `amdgpu` 内核驱动可能影响特定新特性（如 `VK_EXT_descriptor_heap`、GTT 溢出行为、时间线信号量性能等）。

### 3.5 `CONFIG_USER_NS=n` 对 Windows Steam 与 Linux Steam 的影响

| 场景 | 依赖 `CONFIG_USER_NS`？ | 影响与说明 |
| --- | --- | --- |
| **原生 Linux Steam（含 Steam Runtime Sniper / pressure-vessel）** | **强依赖** | pressure-vessel / bubblewrap 需要非特权用户命名空间或 setuid helper 挂载隔离容器；`CONFIG_USER_NS=n` 且无 root/setuid 时容器运行时直接失败。 |
| **原生 Linux CEF (`steamwebhelper`)** | **强依赖**（除非启用 SUID `chrome-sandbox`） | Chromium Linux 沙箱依赖 user namespace；缺失时触发 `No usable sandbox!`。可通过官方启动参数 `-no-cef-sandbox` 规避，但降低隔离性。 |
| **Windows Steam（运行于 Wine 下）** | **不依赖 Linux `USER_NS`** | Windows 版 CEF 使用的是 Windows 进程令牌/Job/Restricted Token 沙箱机制，经 Wine 模拟（Wine 对 Chromium 沙箱实现仍不完整，社区通常需要 `--no-sandbox`，但根因不是 Linux `USER_NS`）。 |

- **重要合规约束**：按本项目规范，禁止通过关闭安全沙箱来掩盖兼容性问题；Phase 4 将如实记录沙箱报错与官方支持的行为。

### 3.6 AMD Vega 11 对 DXVK 版本的支持

从 GitHub API 实测读取的 DXVK 发布清单（<https://github.com/doitsujin/dxvk/releases>）：

| 版本 | 发布日期 | 关键特性 | 针对 Vega 11 (RADV / Vulkan 1.4.317) 评估 |
| --- | --- | --- | --- |
| **DXVK v2.6.2** | 2025-06-10 | 成熟 2.x 分支，依赖 `VK_EXT_graphics_pipeline_library` (GPL) 与经典 SPIR-V 翻译 | 极稳妥的回退对照版本 |
| **DXVK v2.7.1** | 2025-08-30 | 2.x 系列最新稳定版；引入 `VK_EXT_descriptor_buffer` 绑定模型 | **推荐对照版本 1**（兼顾稳定与现代性能） |
| **DXVK v3.2.1** | 2026-12-08 | 基于 `dxbc-spirv` 新着色器编译器（官方称在部分游戏可省 ~1GiB 内存！）、默认 `VK_EXT_descriptor_heap`、`DXVK_SHADER_CACHE_PATH` 磁盘缓存；修复 WebView2 与 RADV GTT 溢出建议 | **推荐对照版本 2**（内存占用更低，对 16GB 共享内存车机有潜在优势；需实测 5.4 内核 `amdgpu` + RADV 兼容性） |

- 注：DXVK v3.0 起移除了环境变量 `DXVK_FRAME_RATE`，改为配置项 `dxvk.maxFrameRate = n`（`dxvk.conf`）。

### 3.7 《双人成行》（It Takes Two）运行需求与性能参考

- **AppID**：本体 `1426210`，好友通行证（Friend's Pass）`2995920`，主程序 `Nuts/Binaries/Win64/ItTakesTwo.exe`（64 位 UE4，Direct3D 11）。
- **EA App 依赖**：2024-05-29 官方更新已移除 Steam 版 EA App 启动器，并获 Steam Deck Verified；**本地同屏合作支持 Steam 离线模式且无需 EA 账号**（仅跨平台联机需要 EA 账号）。
- **ProtonDB 状态**：Gold / Steam Deck Verified（Deck 1280×800 中低画质可稳 30–60 FPS）。
- **参考 APU 性能（非车机实测，仅供参考）**：
  - 硬件对照说明：**Model Y AMD MCU3 仅使用 V1807F 集成的 Radeon Vega 11（11 CU，无独显）**，切勿与 Model S/X 的 Navi 23 独显混淆。
  - 桌面 Ryzen 5 2400G / 3400G（Vega 11 + 双通道 DDR4-3000/3200，低中画质）：
    - 1280×720：**45–60+ FPS**
    - 1600×900：**35–45 FPS**
    - 1920×1080：**25–35 FPS**
- **车机特有制约因素**：
  1. **共享内存带宽**：V1807F 原生双通道内存控制器（理论 DDR4-3200 约 51.2 GB/s，实际车机 LPDDR4/DDR4 频率与通道数待 Phase 1/实车核实），核显对带宽极度敏感。
  2. **固定显存 256MB**：与桌面 BIOS 可调 2GB/4GB UMA 不同，需高度依赖 GTT/动态共享内存；DXVK v3.x 的低内存占用可能尤为关键，但需注意 Linux 5.4 `amdgpu` 驱动下的 GTT 迁移开销。
  3. **持续功耗与热管理**：车载密闭机箱需与原厂导航/UI/ADAS 可视化共享 CPU/GPU/散热预算；目标应定在稳 30 FPS 而非跑满 GPU。
  4. **中控屏 1920×1200（16:10）与 16:9 游戏窗口**：需在 1280×720 / 1152×648 / 960×540 下保持比例缩放，避免无谓像素填充浪费。

---

## 四、方案重新排序与总体评估

1. **方案 B（优先验证重点）**：独立 Wine 11（区分纯 64 位与 LDT 补丁版 WoW64）+ DXVK (v2.7.1 / v3.2.1) + Windows Steam → 解决 Steam 可能的 32 位遗留依赖与新版 DXVK 内存优势。
2. **方案 A（最快验证路径）**：原厂 Wine 10 + DXVK (v2.7.1 / v3.2.1) + Windows Steam（若 Steam 完全 64 位或所需子组件可运行）→ 部署侵入最小。
3. **方案 C（高确定性备用）**：独立纯 64 位 Wine（10/11）+ DXVK → 运行合法授权且无启动器/无 32 位依赖的纯 64 位 Windows 游戏。
4. **方案 D（长期探索）**：原生 Linux x86_64 游戏（受 `CONFIG_USER_NS=n` 影响，不含容器化依赖的原生游戏仍可运行）。

> **总体判断**：由于《双人成行》主程序 `ItTakesTwo.exe` 为纯 64 位 UE4 D3D11 且已移除 EA App，**游戏本体**在车机 Vega 11 + RADV + Wine 10/11 + DXVK 上具备**中高可行性**；最大不确定性在于 **① Steam 客户端是否仍含必须在 `CONFIG_IA32_EMULATION=n` 下运行的 32 位组件，以及 ② LDT 补丁版 Wine 11 WoW64 在实车 5.4.302 内核上是否被 `CONFIG_MODIFY_LDT_SYSCALL` 或安全策略（XPin/AppArmor/seccomp）拦截**。
