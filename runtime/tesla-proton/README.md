# tesla-proton — 纯 64 位通用车机游戏运行底座

为国产特斯拉 Model Y（AMD V1807F / Radeon Vega 1 / `5.4.302-INFOZ`）设计的**去容器化、纯 x86_64** Wine + DXVK 运行底座，供 `allplay-tesla` 及后续所有纯 64 位 Windows 游戏（包括《双人成行》）共用。

## 设计原则
- **零改动**原厂 rootfs、boot、内核与车辆控制组件。
- **零 32 位依赖**：不依赖 `IA32_EMULATION`、`MODIFY_LDT_SYSCALL`、`USER_NS`（`pressure-vessel`）或 `/lib32`。
- **一套底座，多游戏复用**：所有游戏共用 `/mnt/steam/runtime/`；每个游戏仅隔离自己的 `wineprefix/`、`home/`、`cache/`、`logs/`（存档与着色器缓存互不污染）。
- **默认 DXVK `v3.2.1`**：实车 UE4.22 对比测试中，`v3.2.1`（`Descriptor buffer` + `GPL`）比 `v2.7.1` GPU 负载更低、温度低 4–5°C、内存省 ~92 MB。

## 车机目录布局
```text
/mnt/steam/
├── runtime/
│   ├── bin/
│   │   ├── run_as_tesla        # 保留 video/audio/input/pipewire 组降权至 uid=1111
│   │   └── tesla-proton        # 统一启动器（支持 --check 与自动切换 DXVK 版本）
│   └── dxvk/
│       ├── dxvk-3.2.1/x64/     # 默认主力
│       └── dxvk-2.7.1/x64/     # 兼容回退
└── games/
    ├── manicminers/            # 独立 WINEPREFIX + 存档 + 着色器缓存
    └── it-takes-two/           # 后续复用
```

## 使用方法
```sh
# 环境自检
/mnt/steam/runtime/bin/tesla-proton --check

# 启动任意纯 64 位 Windows 游戏（默认 DXVK v3.2.1）
/mnt/steam/runtime/bin/tesla-proton manicminers \
  /mnt/steam/manicminers/game/ManicMiners2022-05-08/ManicMiners/Binaries/Win64/ManicMiners-Win64-Shipping.exe \
  -d3d11 -windowed -ResX=1280 -ResY=720 -log

# 临时切换 DXVK v2.7.1 对比
DXVK_VER=2.7.1 /mnt/steam/runtime/bin/tesla-proton <game_id> <exe_path> [args...]
```
