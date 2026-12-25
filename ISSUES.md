# ISSUES

| ID | 级别 | 阶段 | 问题简述 | 状态 | 对应文档 |
| --- | --- | --- | --- | --- | --- |
| GPT-001 | CRITICAL | Phase 0/3 | 上游 Wine 11.0 `signal_x86_64.c` 硬编码 `int $0x80`，在 `IA32_EMULATION=n` 上失败 | 本地 `MODIFY_LDT=y` VM 已突破；**但被 `GPT-003` 在实车上阻断** | `docs/PHASE3_REPORT.md` |
| GPT-002 | HIGH | Phase 0 | 实车内核已实测确认 `CONFIG_USER_NS=n` | OPEN（不影响 Windows Wine/Steam） | `docs/KNOWN_ISSUES.md` |
| GPT-003 | **CRITICAL** | Phase 1/3 | **实车 `5.4.302-INFOZ` 已确认 `CONFIG_MODIFY_LDT_SYSCALL=n`（`ENOSYS 38`）**，且 Zen 1 硅片 `%fs=0` + `MSR_FS_BASE` 触发 SIGSEGV | **CONFIRMED BLOCKER**（原生 Win32 PE 无法在原厂内核运行） | `docs/REAL_CAR_VERIFICATION_REPORT.md` |
| GPT-004 | MEDIUM | Phase 0/2 | 固定显存 256MB（但 RADV 暴露 10.43 GiB DEVICE_LOCAL 共享堆）；仍需长时间热功耗实测 | OPEN | `docs/REAL_CAR_VERIFICATION_REPORT.md` |
| GPT-005 | MEDIUM | Phase 0/1 | 实车已确认 ALSA 与 PipeWire/`audioctl` 并存；`/` 与 `/opt/games` 只读；`runmode_helper` 机制仍需适配 | OPEN | `docs/REAL_CAR_VERIFICATION_REPORT.md` |
| GPT-006 | MEDIUM | Phase 0 | Linux 5.4 无 NTSYNC/fsync | OPEN | `docs/KNOWN_ISSUES.md` |
| GPT-007 | LOW | Phase 2 | DXVK v3.0+ 移除 `DXVK_FRAME_RATE` | MITIGATED | `docs/PHASE2_REPORT.md` |
| GPT-008 | LOW | Phase 3 | QEMU 8.2 TCG `-cpu max` `iretq`+SMAP 缺陷 | MITIGATED | `docs/PHASE3_REPORT.md` |
| GPT-009 | LOW | Phase 3 | 补丁 `ntdll.so` 依赖 `libunwind.so.8` | RESOLVED（实车 `/usr/lib/libunwind.so.8` 8.1.0 已存在） | `docs/REAL_CAR_VERIFICATION_REPORT.md` |
| GPT-010 | LOW | Phase 1 | `gameplay-diag` 在实车 `DISPLAY=:0.0` 下 SIGSEGV (139)，`DISPLAY=""` 正常 | OPEN（需隔离 GLX 探测） | `docs/REAL_CAR_VERIFICATION_REPORT.md` |
| GPT-011 | LOW | Phase 2 | 实车 `WineD3D` 矩阵全部 `RC=1`，日志被 Fontconfig 无可写缓存提示刷屏 | OPEN（需 `XDG_CACHE_HOME` + `d3d11=b;dxgi=b` 复测） | `docs/REAL_CAR_VERIFICATION_REPORT.md` |
