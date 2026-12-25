# 已知问题与风险清单（Phase 0）

## GPT-001 [CRITICAL] 上游 Wine 11.0 WoW64 硬编码 `int $0x80`

- **现象预期**：上游 Wine 11.0 `dlls/ntdll/unix/signal_x86_64.c` 中：
  - `alloc_fs_sel()`（104–127 行）使用 `int $0x80` (`SYS_set_thread_area`, `0xf3`) 分配 GDT TLS 描述符。
  - `modify_ldt()`（143–164 行）使用 `int $0x80` (`SYS_modify_ldt`, `0x7b`) 写入 LDT。
- **根因**：Linux 5.4.302 在 `CONFIG_IA32_EMULATION=n` 时不注册 `entry_INT80_compat`（位于 `#ifdef CONFIG_IA32_EMULATION` 内），用户态执行 `int $0x80` 会触发段错误 / SIGSEGV。
- **缓解候选**：
  - 将 `modify_ldt()` 改为原生 64 位 `syscall(__NR_modify_ldt, 0x11, &ldt_info, sizeof(ldt_info))`（syscall #154）。
  - 在 `signal_init_process()` 中跳过 `alloc_fs_sel()`（令 `fs32_sel = 0`），复用 Wine 已有的 LDT 回退路径（第 2789 行）。
  - 保留 `cs32_sel = 0x23`（已核实 Linux 5.4.302 `GDT_ENTRY_DEFAULT_USER32_CS` 不依赖 `CONFIG_IA32_EMULATION`）。
- **验证计划**：Phase 3 在本地构建的 Linux 5.4.302（`CONFIG_IA32_EMULATION=n`, `CONFIG_USER_NS=n`）QEMU 虚拟机上同时实测“未打补丁上游 Wine 11.0 WoW64”与“LDT 补丁版 Wine 11.0 WoW64”。

## GPT-002 [HIGH] `CONFIG_USER_NS=n` 对原生 Linux 方案与容器的影响

- **影响**：阻碍 pressure-vessel / bubblewrap（Linux Steam Runtime）与无 setuid  helper 的 Chromium Linux 沙箱。
- **缓解**：优先评估 Windows Steam（Wine）与无容器依赖的独立方案；不得靠默默关闭沙箱来掩盖问题。

## GPT-003 [HIGH] 实车 `CONFIG_MODIFY_LDT_SYSCALL` 与安全策略未知

- **风险**：尽管 Linux 5.4 默认开启 `CONFIG_MODIFY_LDT_SYSCALL=y`，但车载加固内核可能关闭它，或者通过 XPin / AppArmor / seccomp 禁止 `modify_ldt` 系统调用。
- **验证计划**：已在 Phase 1 `gameplay-diag` 中加入 `modify_ldt(0, NULL, 0)` 只读探测与 `/proc/config.gz` / `kconfig` 读取项（无任何写入副作用）。

## GPT-004 [MEDIUM] 显存、共享内存带宽与持续热功耗约束

- **风险**：Model Y V1807F 仅 256MB 固定显存且无独显，与桌面 2400G/3400G（通常配置 2GB+ UMA 与桌面级散热）差异显著。
- **缓解**：测试 DXVK v3.2.1（新 `dxbc-spirv` 低内存编译器）与 v2.7.1 对比；默认将分辨率控制在 540p–720p 并锁 30 FPS；监控 CPU/GPU 频率、温度与原厂 UI 响应延迟。

## GPT-005 [MEDIUM] 只读 SquashFS、PPID-1 清理与音频栈差异

- **风险**：
  - `allplay-tesla` 实车经验显示 `/sbin/runmode_helper` 会清理未知 PPID-1 进程；重启后 `/tmp` 丢失。
  - `allplay-tesla` 使用 PipeWire (`mediaserver`) 与 `audiod` (`audioctl`)，而此前诊断记录提到 ALSA。
- **缓解**：Phase 1 同时检测 ALSA 与 PipeWire/`audioctl`；部署脚本与白名单机制严格隔离于 AllPlay。

## GPT-006 [MEDIUM] Linux 5.4 内核缺失 NTSYNC 与 fsync

- **影响**：Wine 11.0 的 NTSYNC 需 Linux 6.14+，fsync (`futex_waitv`) 需 Linux 5.16+。5.4.302 仅支持 esync 或传统 wineserver，多线程游戏 CPU 开销略高。
- **缓解**：在 Phase 2/5 基准中对比 `WINEESYNC=1` 与默认 wineserver 的帧时间 P95/P99。

## GPT-007 [LOW] DXVK v3.0+ 移除了 `DXVK_FRAME_RATE` 环境变量

- **影响**：测试脚本和文档不可再依赖 `DXVK_FRAME_RATE=30`；v3.x 需通过 `dxvk.conf` 的 `dxvk.maxFrameRate = 30` 或外部限帧器控制。
- **缓解**：Phase 2 脚本同时生成 `dxvk.conf` 并记录生效的 DXVK 版本与限帧方式。

## GPT-008 [LOW] 构建机 `/dev/kvm` 访问权限与工具缺失

- **现象**：当前 Ubuntu 开发机未安装 `mingw-w64`、`qemu-system-x86`、`meson`、`ninja-build`、`wine`，且当前用户对 `/dev/kvm` 无读写权限（但在 `docker` 组）。
- **缓解**：所有交叉编译与内核验证均可在隔离 Docker 镜像内完成，不污染宿主机；QEMU 验证可使用 TCG 软件仿真运行最小 Win32/Win64 测试（必要时评估镜像环境权限）。
