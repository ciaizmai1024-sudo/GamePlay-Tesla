# Phase 2 报告：DXVK 图形加速验证（本地开发部分）

> **声明**：本报告仅记录开发机上的交叉编译、打包与本地烟雾测试结果。**实车 AMD Vega 11（RADV Vulkan 1.4.317）上的 WineD3D / DXVK / 原生 Vulkan 性能对比尚未执行，全部标记为 `NOT_TESTED`**。

## 一、交付物清单

| 程序 / 组件 | 架构 | 大小 | 导入依赖检查 | 状态 |
| --- | --- | --- | --- | --- |
| `win64_hello.exe` | PE32+ x86-64 | 246 KB | `KERNEL32.dll`, `msvcrt.dll` | `PASS`（本地 Wine 11.0 WoW64 实跑通过） |
| `d3d11_triangle.exe` | PE32+ x86-64 | 464 KB | `d3d11.dll`, `KERNEL32.dll`, `msvcrt.dll`, `USER32.dll` | 已交叉编译（实车 GPU `NOT_TESTED`） |
| `d3d11_texture.exe` | PE32+ x86-64 | 465 KB | `d3d11.dll`, `KERNEL32.dll`, `msvcrt.dll`, `USER32.dll` | 已交叉编译（实车 GPU `NOT_TESTED`） |
| `d3d11_multiviewport.exe` | PE32+ x86-64 | 465 KB | `d3d11.dll`, `KERNEL32.dll`, `msvcrt.dll`, `USER32.dll` | 已交叉编译（实车 GPU `NOT_TESTED`） |
| `d3d11_stress.exe` | PE32+ x86-64 | 465 KB | `d3d11.dll`, `KERNEL32.dll`, `msvcrt.dll`, `USER32.dll` | 已交叉编译（实车 GPU `NOT_TESTED`） |
| `vk_bench` | ELF x86-64 | 26 KB | `libvulkan.so.1`, `libm.so.6`, `libc.so.6` | `PASS`（本地 `llvmpipe` 五档分辨率烟雾测试） |
| DXVK v2.7.1 (`x64/*.dll`) | PE32+ x86-64 | 已下载校验 | `sha256: d85ce7c79f57ecd765aaa1b9e7007cb875e6fde9f6d331df799bce73d513ce87` | 就绪（实车 `NOT_TESTED`） |
| DXVK v3.2.1 (`x64/*.dll`) | PE32+ x86-64 | 已下载校验 | `sha256: 18798917339c189a6b310f7f72a52fb85bbffc3b2c947b7934b5d271e522405c` | 就绪（实车 `NOT_TESTED`） |

打包产物：`dist/phase2-dxvk-bench-v0.1.0.tar.gz`（约 15 MB，含 `win64/*.exe`、`bin/vk_bench`、`dxvk/dxvk-{2.7.1,3.2.1}/x64/*.dll` 与 `run-phase2-bench.sh`）。

## 二、DXVK 版本选型说明

- **DXVK v2.7.1**（2025-08-30）：2.x 系列稳定终点版本，基于 `VK_EXT_descriptor_buffer`，兼容性与稳定性经过广泛验证。
- **DXVK v3.2.1**（2026-12-08）：引入 `dxbc-spirv` 着色器编译器（显著降低内存占用）及 `VK_EXT_descriptor_heap`；注意 v3.0+ 已移除 `DXVK_FRAME_RATE` 环境变量，脚本使用 `dxvk.conf` 的 `dxvk.maxFrameRate` 控制。

## 三、本地烟雾测试结果（非车机性能参考）

### 3.1 `win64_hello.exe` under `wine-11.0-amd64-wow64`
- 结果：`PASS`（`ptr_size=8`, `native_arch="x86_64"`, `processors=20`, `total_phys_mib=64109`, `pid=32`）。
- 顺带验证：传统 `wine-11.0-amd64`（依赖 `/lib/ld-linux.so.2`）在纯 64 位 Ubuntu 宿主机上直接报错 `/lib/ld-linux.so.2: could not open`。

### 3.2 `vk_bench` 本地 `llvmpipe` 软件渲染烟雾测试
仅用于验证程序逻辑、五档分辨率参数、JSON 字段完整性与软件渲染器识别（`is_software_renderer: true`），**不代表真实 GPU 或车机 Vega 11 性能**：

| 分辨率 | 渲染器 | `is_software_renderer` | 平均 FPS | 1% Low FPS | P95 (ms) | P99 (ms) |
| --- | --- | --- | --- | --- | --- | --- |
| 960×540 | llvmpipe (LLVM 20.1.2) | `true` | 1596.45 | 243.35 | 1.124 | 1.661 |
| 1152×648 | llvmpipe (LLVM 20.1.2) | `true` | 1337.60 | 291.84 | 0.723 | 0.776 |
| 1280×720 | llvmpipe (LLVM 20.1.2) | `true` | 1036.52 | 256.84 | 1.276 | 1.961 |
| 1600×900 | llvmpipe (LLVM 20.1.2) | `true` | 698.45 | 148.75 | 1.601 | 2.101 |
| 1920×1080 | llvmpipe (LLVM 20.1.2) | `true` | 442.80 | 75.53 | 2.467 | 2.699 |

- 注：开发机 RTX 3080 在当前非特权会话（无 `video`/`render` 组权限）下 `vkCreateDevice` 返回 `-3`，因此本地烟雾测试显式指定 `VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/lvp_icd.json`。

## 四、实车待测项目（`NOT_TESTED`）

1. 使用车机原厂 `/usr/bin/wine64` + 独立 `WINEPREFIX` 运行 `run-phase2-bench.sh`。
2. 对比 `WineD3D` / `DXVK v2.7.1` / `DXVK v3.2.1` / `Native Vulkan` 在 5 档分辨率下的平均 FPS、1% Low、P95/P99、着色器编译耗时、CPU/GPU 占用、显存/GTT 占用、频率、温度及原厂 UI 响应。
3. 核实 `is_amd: true` 与 `vendor_id: "0x1002"`，确认非软件渲染。
