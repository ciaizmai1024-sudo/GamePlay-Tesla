# 第三方依赖与许可证清单

| 依赖名称 | 版本 | 官方来源 | 许可证 | 用途 |
| --- | --- | --- | --- | --- |
| DXVK | v2.7.1 | https://github.com/doitsujin/dxvk/releases/tag/v2.7.1 | zlib/libpng | Phase 2/5 D3D11→Vulkan 对照版本 1 |
| DXVK | v3.2.1 | https://github.com/doitsujin/dxvk/releases/tag/v3.2.1 | zlib/libpng | Phase 2/5 D3D11→Vulkan 对照版本 2（`dxbc-spirv`） |
| Wine | 11.0 | https://dl.winehq.org/wine/source/11.0/wine-11.0.tar.xz | LGPL-2.1+ | Phase 3 独立 Wine 11 纯 64 位与 WoW64 实验 |
| Kron4ek Wine-Builds | 11.0 | https://github.com/Kron4ek/Wine-Builds/releases/tag/11.0 | LGPL-2.1+ | Phase 3 预编译对照（`amd64` / `amd64-wow64`） |
| Linux Kernel | 5.4.302 | https://cdn.kernel.org/pub/linux/kernel/v5.x/linux-5.4.302.tar.xz | GPL-2.0 | Phase 3 本地 QEMU 兼容性验证内核 |
| MinGW-w64 | Ubuntu 24.04 | Ubuntu 仓库 (`gcc-mingw-w64-*`) | ZPL/BSD/GPL | Phase 2/3 Win32/Win64 PE 交叉编译 |
| Vulkan Headers | Ubuntu 24.04 | Ubuntu 仓库 (`libvulkan-dev`) | Apache-2.0 | Phase 2 原生 Vulkan 对照基准编译 |

> 精确的压缩包 SHA-256 校验值由 `scripts/download-dxvk.sh` 自动写入 `runtime/dxvk/MANIFEST.txt`。本项目不提交任何商业 DLL、游戏本体或账号凭据到 Git。
