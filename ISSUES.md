# ISSUES

本文件记录研发与验证过程中发现的技术问题与阻塞项（实时更新）。

| ID | 级别 | 阶段 | 问题简述 | 状态 | 对应文档 |
| --- | --- | --- | --- | --- | --- |
| GPT-001 | CRITICAL | Phase 0/3 | 上游 Wine 11.0 `dlls/ntdll/unix/signal_x86_64.c` 的 `alloc_fs_sel()` 与 `modify_ldt()` 硬编码 `int $0x80`（IA-32 syscall），在 `CONFIG_IA32_EMULATION=n` 内核上无 `entry_INT80_compat` 处理 | OPEN（本地验证中） | `docs/KNOWN_ISSUES.md` |
| GPT-002 | HIGH | Phase 0 | 车机内核 `CONFIG_USER_NS=n`，影响原生 Linux Steam / pressure-vessel 容器沙箱 | OPEN | `docs/KNOWN_ISSUES.md` |
| GPT-003 | HIGH | Phase 0 | 实车 `CONFIG_MODIFY_LDT_SYSCALL` 状态未知（此前检测未列出），将决定 LDT WoW64 回退补丁能否在车机生效 | NOT_TESTED（需 Phase 1 上车确认） | `docs/KNOWN_ISSUES.md` |
| GPT-004 | MEDIUM | Phase 0 | 实车仅 256MB 固定显存 + 共享 LPDDR4/DDR4 带宽，且车机散热/持续功耗不同于桌面 2400G/3400G | OPEN | `docs/KNOWN_ISSUES.md` |
| GPT-005 | MEDIUM | Phase 0 | 车机只读 SquashFS rootfs + PPID-1 `runmode_helper` 会清理未知守护进程 | OPEN（可复用 AllPlay 白名单模式） | `docs/KNOWN_ISSUES.md` |
