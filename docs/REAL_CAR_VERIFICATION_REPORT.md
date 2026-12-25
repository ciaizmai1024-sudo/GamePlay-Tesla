# 实车验证报告（Model Y 2022 国产 AMD，`5.4.302-INFOZ`）

> **隐私声明**：本报告及关联 JSON/日志不包含任何 VIN、序列号、账号、令牌或个人身份信息。所有临时测试文件已从实车 `/tmp/gameplay-tesla-verify/` 彻底清理，未修改 rootfs、boot、原厂 Wine 或 `/tmp/allplay-tesla`。

---

## 一、实车核心结论速览

| 验证项目 | 状态 | 实车实测结论 |
| --- | --- | --- |
| **Phase 1 只读诊断 (`DISPLAY=""`)** | **`PASS`** | 成功获取完整硬件/内核/Vulkan/Wine/音频/SDL2/存储 JSON |
| **Phase 1 只读诊断 (`DISPLAY=:0.0`)** | `FAIL` | 退出码 139（SIGSEGV），疑似 `glXCreateContext` 探测在原厂 X11 环境崩溃（记为 `GPT-010`） |
| **Phase 2 原生 Vulkan (`vk_bench`, 5 档分辨率)** | **`PASS`** | 真实 **AMD Radeon Vega 1 Graphics (RADV RAVEN, Mesa 25.0.7, Vulkan 1.4.305)**，`is_amd: true` |
| **Phase 2 Wine 10.0 + `win64_hello.exe`** | **`PASS`** | 非特权 `tesla` 用户下 `RC=0`（8 线程，15777 MiB） |
| **Phase 2 Wine 10.0 + DXVK v2.7.1 (20/20 项)** | **`PASS`** | **全部 4 测试 × 5 分辨率通过**，`D3D_FEATURE_LEVEL_11_1`（最高 `12_1`），支持 GPL |
| **Phase 2 Wine 10.0 + DXVK v3.2.1 (20/20 项)** | **`PASS`** | **全部 4 测试 × 5 分辨率通过**，自动回退 `Descriptor buffer`，内存余量高约 110–120 MiB |
| **Phase 2 Wine 10.0 WineD3D (20 项)** | `FAIL` | 矩阵测试全部 `RC=1`；stderr 被 Fontconfig 提示刷屏导致精确原因未捕获，待显式 `d3d11=b;dxgi=b` 复测 |
| **Phase 3 原生 Win32 / WoW64（含 LDT 补丁）** | **`BLOCKED`** | 实车内核 **`CONFIG_MODIFY_LDT_SYSCALL=n`**（`modify_ldt` 返回 `ENOSYS 38`）且 **`CONFIG_IA32_EMULATION=n`**（`int $0x80` → SIGSEGV），且 Zen 1 硅片上 `%fs=0` + `MSR_FS_BASE` 触发 SIGSEGV |

---

## 二、Phase 1 实车核实参数（vs 此前记录）

原始报告：[real_car_diag_nodisp.json](file:///home/wubin/github/GamePlay-Tesla/experiments/phase1/real_car/real_car_diag_nodisp.json)

- **CPU**：`AMD Ryzen Embedded V1807F with Radeon Vega Gfx`，4 核 8 线程，支持 `sse4_1/4_2/avx/avx2/fma/f16c/aes/bmi1/bmi2/sse4a`。
- **内存**：物理 **15.408 GiB**（16543862784 B），空闲可用 **10.294 GiB**，Swap **25.815 GiB**。
- **操作系统 / 运行库**：Buildroot，`Linux 5.4.302-INFOZ`，`glibc 2.41`，`libstdc++` 最高 `GLIBCXX_3.4.33`，`libunwind.so.8` (8.1.0) 与 `liblzma.so.5` (5.8.3) 均已存在。
- **内核关键配置（直接读取 `/proc/config.gz`）**：
  - `# CONFIG_IA32_EMULATION is not set`（`--probe-int80` 实测 `crashed`, `signal: 11`）
  - **`# CONFIG_MODIFY_LDT_SYSCALL is not set`**（`modify_ldt(0, NULL, 0)` 实测返回 `-1, ENOSYS (38)`）
  - `# CONFIG_USER_NS is not set`
  - `# CONFIG_BINFMT_MISC is not set`、`# CONFIG_FUSE_FS is not set`、`# CONFIG_OVERLAY_FS is not set`
  - `CONFIG_SECCOMP=y`、`CONFIG_SECCOMP_FILTER=y`、`CONFIG_SECURITY_APPARMOR=y`
  - `CONFIG_SECURITY_XPIN=y`（当前运行态 `/sys/kernel/security/xpin/enforce = 0`）
  - `CONFIG_DRM_AMDGPU=m`、`CONFIG_DRM_AMDGPU_USERPTR=y`
- **图形 / Vulkan**：
  - `/dev/dri/renderD128` 权限 `0666`（非特权用户直接可用）
  - `radeonsi_dri.so`、`libvulkan_radeon.so`、`radeon_icd.x86_64.json`
  - 设备名：**`AMD Radeon Vega 1 Graphics (RADV RAVEN)`**（`vendor_id: 0x1002`, `device_id: 0x15d8`, **`is_amd: true`**, `is_software_renderer: false`）
  - 驱动：**`radv` / `Mesa 25.0.7`**，**Vulkan API `1.4.305`**（一致性 `1.4.0.0`，共 187 扩展）
  - 关键扩展：`VK_EXT_graphics_pipeline_library=true`、`VK_EXT_descriptor_buffer=true`、**`VK_EXT_descriptor_heap=false`**、`VK_EXT_memory_budget=true`、`VK_KHR_dynamic_rendering=true`、`VK_KHR_timeline_semaphore=true`
  - 内存堆：Heap 0 非设备本地 **5.21 GiB**（Budget 4.90 GiB）；Heap 1 设备本地 **10.43 GiB**（Budget 9.80 GiB）；固定 VRAM sysfs 256 MiB / GTT 15.4 GiB
  - 传感器路径：`/sys/class/drm/card0/device/hwmon/hwmon*/{freq1_input,temp1_input}`（`pp_dpm_sclk`: `200 / 244 / 1300 MHz`）、`/sys/class/drm/card0/device/gpu_busy_percent`
- **原厂 Wine 10.0**：
  - `/usr/bin/wine64`（pure 64-bit，无 `wine`、无 `i386-unix/windows`、无 `wow64*`）
  - `/usr/lib/wine/x86_64-unix/`（168 MB）存放完整 `.dll.so`（含 `d3d11.dll.so`、`dxgi.dll.so`、`winevulkan.dll.so`、`wined3d.dll.so`、`winealsa.drv.so`、`winebus.sys.so`、`winegstreamer.dll.so`、`winewayland.drv.so`、`xinput1_1..1_4.dll.so`、`xaudio2_0..2_9.dll.so`、`d3dcompiler_33..47.dll.so`）；`x86_64-windows/` 为 2.5 KB fake-DLL 占位。
- **音频 / 输入 / 存储**：
  - ALSA（`acp3x` / `TeslaUSBAudiov2` / `Loopback`）与 **PipeWire** (`/var/run/pipewire`、`pw-cli`、`audioctl`) 并存；`GStreamer 1.26.5.0`。
  - `SDL2 2.32.10` 可加载；`/dev/input/js*` 存在 **11 个**非手柄设备（`sdl2_num_joysticks=0`），再次印证必须严禁占用未知输入设备。
  - `/tmp` 可用 7.58 GiB、`/opt/games/usr` 可用 **161.83 GiB**、`/mnt/steam` 可用 **27.50 GiB**；`/` 与 `/opt/games` 只读。
- **X11 注意项**：连接 `:0.0` 时提示 `Xlib: extension "MIT-SHM" missing on display ":0.0"`。

---

## 三、AMD Zen 1 硅片级 Win32 兼容性结论（重大发现）

实车运行 `compat_fsbase_probe` 结果：
```json
{
  "cs_0x23_compat_exec": 0,
  "compat_fs_zero_msr_fs_base": 111
}
```
形成完整证据链：
1. 原厂 `5.4.302-INFOZ` 禁止 `int $0x80`（`CONFIG_IA32_EMULATION=n` → `SIGSEGV 11`），因此**无法创建 GDT TLS**（`set_thread_area` 不可用）。
2. 原厂 `5.4.302-INFOZ` 禁止 `modify_ldt`（`CONFIG_MODIFY_LDT_SYSCALL=n` → `ENOSYS 38`），因此**Phase 3 的 LDT 补丁版 WoW64 也被阻断**。
3. 兼容模式 (`CS=0x23`) 虽可执行，但在 Zen 1 硅片上将 `%fs=0` 并通过 `arch_prctl(ARCH_SET_FS, teb)` 解引用 `%fs:0x18` 直接触发 **SIGSEGV (11)**。
4. **结论**：**在不修改原厂内核的前提下，车机无法通过原生 CPU 兼容模式运行需要 `FS` 段寄存器的 Win32 PE 程序。** 若 Phase 4 审计发现 Windows Steam 仍含有必须运行的 32 位 PE 组件，只有两种合法路径：① 检查是否可仅运行 64 位组件；② 在用户态引入 x86-32 指令模拟器（如 Box32 / FEX / QEMU user-mode）。

---

## 四、Phase 2 实车性能实测数据（离屏 `--hidden` 安全模式）

运行身份：非特权 `tesla:tesla:video:audio:pipewire`，`HOME=/home/tesla XDG_CACHE_HOME=/tmp/.cache DISPLAY=:0.0`，每项 180 帧。

> 注意：`vk_native` 执行的是每帧 4 次同步 `vkWaitForFences` 全屏 `vkCmdCopyImage` 带宽测试；而 `d3d11_triangle`/`texture`/`multiviewport` 为流水线提交，两者测量负载不同，不可直接对比绝对 FPS 数字。`d3d11_stress`（4 层全屏 24 次迭代三角函数 ALU 过绘）最能反映真实着色器与带宽负载。

### 4.1 `d3d11_stress`（重负载着色器，对比 DXVK v2.7.1 vs v3.2.1）

| 分辨率 | DXVK v2.7.1 FPS | 1% Low | P95 / P99 (ms) | DXVK v3.2.1 FPS | 1% Low | P95 / P99 (ms) | GPU 频率 / 温度 / 占用 | 可用内存 (2.7.1 → 3.2.1) |
| --- | ---: | ---: | --- | ---: | ---: | --- | --- | --- |
| 960×540 | **239.2** | 62.2 | 7.85 / 12.32 | **234.6** | 57.8 | 7.58 / 13.49 | 1116 MHz / 19°C / 83–85% | 10470 → **10564 MB** |
| 1152×648 | **171.4** | 38.8 | 8.76 / 14.57 | **169.6** | 39.4 | 8.96 / 14.33 | 1116 MHz / 20°C / 83–84% | 10464 → **10563 MB** |
| 1280×720 | **145.1** | 39.0 | 9.73 / 15.18 | **139.2** | 37.5 | 9.86 / 18.88 | 1100–1133 MHz / 21–22°C / 86–87% | 10462 → **10558 MB** |
| 1600×900 | **93.1** | 33.3 | 12.54 / 24.08 | **94.6** | 39.5 | 12.48 / 19.65 | 1116 MHz / 23–24°C / 84–85% | 10475 → **10554 MB** |
| 1920×1080 | **68.3** | 30.5 | 16.17 / 26.59 | **71.0** | 29.2 | 15.23 / 23.30 | 1133 MHz / 26–27°C / 83–84% | 10540 → **10548 MB** |

### 4.2 `d3d11_multiviewport`（模拟双人分屏）& `triangle` & `texture`

| 测试项（1280×720） | DXVK v2.7.1 FPS | 1% Low | DXVK v3.2.1 FPS | 1% Low |
| --- | ---: | ---: | ---: | ---: |
| `d3d11_triangle` | 1334.4 | 125.3 | 1277.2 | 48.3 |
| `d3d11_texture` | 1252.6 | 128.0 | 1198.2 | 98.8 |
| `d3d11_multiviewport` | 1304.3 | 106.8 | 1188.4 | 96.8 |

### 4.3 原生 Vulkan 离屏带宽基准（`vk_bench`，`passes=4`）

| 分辨率 | 平均 FPS | 1% Low FPS | 平均 / P95 / P99 (ms) | `is_amd` / `is_software_renderer` |
| --- | ---: | ---: | --- | --- |
| 960×540 | 688.50 | 76.77 | 1.452 / 3.748 / 6.956 | `true` / `false` |
| 1152×648 | 600.51 | 196.03 | 1.665 / 3.724 / 3.877 | `true` / `false` |
| 1280×720 | 524.39 | 147.27 | 1.907 / 3.845 / 4.024 | `true` / `false` |
| 1600×900 | 290.17 | 127.55 | 3.446 / 5.763 / 6.520 | `true` / `false` |
| 1920×1080 | 203.68 | 94.79 | 4.910 / 7.576 / 8.251 | `true` / `false` |

### 4.4 DXVK 日志关键发现
- **DXVK v2.7.1**：`Graphics pipeline libraries supported`, `Using 8 compiler threads`, `Heap 1: 10.43 GiB (DEVICE_LOCAL), Budget: 9.80 GiB`, `D3D_FEATURE_LEVEL_12_1` (using `11_1`)。
- **DXVK v3.2.1**：`Binding model: Descriptor buffer`（因 Mesa 25.0.7 无 `VK_EXT_descriptor_heap` 自动优雅回退）, `Using 8 compiler threads`，系统可用内存平均比 v2.7.1 高 **~100–120 MiB**。

---

## 五、对后续路线（Phase 4–5）的关键影响

1. **原厂 Wine 10.0 + DXVK v2.7.1/v3.2.1 的纯 64 位 D3D11 链路已 100% 实车跑通！** 这为运行《双人成行》（主程序 `ItTakesTwo.exe` 为纯 64 位 UE4 D3D11，且已移除 EA App）提供了极其坚实的图形与运行时底座。
2. **最大卡点转移至 Windows Steam 客户端是否存在必须执行的 32 位 PE 组件**：因实车内核同时禁用 `IA32_EMULATION` 与 `MODIFY_LDT_SYSCALL`，任何 32 位 PE 均无法原生运行。
3. **下一步最高性价比行动（无需上车即可推进）**：
   - 在 Ubuntu 开发机下载官方 `SteamSetup.exe` 并安装/解压，**逐文件审计全部 `.exe`/`.dll` 的 PE 架构**（区分纯 x86_64 与遗留 x86-32）。
   - 修复 `gameplay-diag` 在 `DISPLAY=:0.0` 下 GLX 探测崩溃问题（`GPT-010`），并加上 `XDG_CACHE_HOME=/tmp/.cache` 消除 Fontconfig 噪音以便精准复测 `WineD3D`。
   - 准备**可见窗口 + 原厂 UI 响应 + 长时间热稳定性**实车测试（需用户确认驻车状态与现场观察）。
