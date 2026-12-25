# ISSUES

本文件记录研发与验证过程中发现的技术问题与阻塞项。

| ID | 级别 | 阶段 | 问题简述 | 状态 | 对应文档 |
| --- | --- | --- | --- | --- | --- |
| GPT-001 | CRITICAL | Phase 0/3 | 上游 Wine 11.0 `signal_x86_64.c` 硬编码 `int $0x80`，在 Linux 5.4.302 `CONFIG_IA32_EMULATION=n` 上导致 Win32 PE 失败 | **MITIGATED（本地 VM 已验证通过）** — 5 处补丁改为 64 位 `modify_ldt` + 每线程 LDT `fs`；待实车复核 | `docs/PHASE3_REPORT.md` |
| GPT-002 | HIGH | Phase 0 | 车机内核 `CONFIG_USER_NS=n`，阻碍原生 Linux Steam / pressure-vessel 容器沙箱 | OPEN（不阻塞 Windows Steam / Wine） | `docs/KNOWN_ISSUES.md` |
| GPT-003 | HIGH | Phase 0/3 | 实车 `CONFIG_MODIFY_LDT_SYSCALL` 与 XPin/AppArmor/seccomp 策略未知 | NOT_TESTED（需 Phase 1 上车确认） | `docs/PHASE3_REPORT.md` |
| GPT-004 | MEDIUM | Phase 0 | 实车仅 256MB 固定显存 + 共享内存带宽 + 密闭散热约束 | OPEN | `docs/KNOWN_ISSUES.md` |
| GPT-005 | MEDIUM | Phase 0 | 只读 SquashFS rootfs + PPID-1 `runmode_helper` 清理机制 + PipeWire vs ALSA 待核实 | OPEN | `docs/KNOWN_ISSUES.md` |
| GPT-006 | MEDIUM | Phase 0 | Linux 5.4 缺失 NTSYNC (6.14+) 与 fsync (5.16+) | OPEN | `docs/KNOWN_ISSUES.md` |
| GPT-007 | LOW | Phase 2 | DXVK v3.0+ 移除了 `DXVK_FRAME_RATE` 环境变量（改为 `dxvk.maxFrameRate`） | MITIGATED（脚本改用 `dxvk.conf`） | `docs/PHASE2_REPORT.md` |
| GPT-008 | LOW | Phase 3 | QEMU 8.2 TCG 在 `-cpu max` 下存在 `iretq`+SMAP 缺陷 | MITIGATED（使用 `-cpu max,-smap,-smep`；实车硅片行为待测） | `docs/PHASE3_REPORT.md` |
| GPT-009 | LOW | Phase 3 | 本地编译的 `ntdll.so` 依赖 `libunwind.so.8` | OPEN（实车部署前需确认库存在或以 `--without-unwind` 重编） | `docs/PHASE3_REPORT.md` |
