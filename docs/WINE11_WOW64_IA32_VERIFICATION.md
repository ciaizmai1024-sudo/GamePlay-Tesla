# 新版 Wine 11.0 WoW64 与 `CONFIG_IA32_EMULATION=n` 独立验证结论

> **核心纠偏**：**不能**简单地将“缺少 `CONFIG_IA32_EMULATION`”等同于“新版 Wine WoW64 必然无法运行 32 位 Windows PE”。  
> 决定能否在无 32 位 Linux 运行库（无 `/lib32`、无 `/lib/ld-linux.so.2`）的系统上运行 Win32 PE 的**真实条件矩阵**如下。

---

## 一、四组实测对照矩阵（全部基于本项目原始实验数据）

| 序号 | Wine 变体 | 内核环境 | `IA32_EMULATION` | `MODIFY_LDT_SYSCALL` | `int $0x80` 探测 | Win64 PE | Win32 PE | 实测结论 |
| --- | --- | --- | :---: | :---: | :---: | :---: | :---: | --- |
| 1 | 传统 `wine-11.0-amd64`（依赖 `i386-unix`） | Ubuntu 6.8（无 `/lib/ld-linux.so.2`） | `y` | `y` | — | `FAIL` | `FAIL` | 缺乏 32 位 Linux 动态链接器直接报错退出 |
| 2 | 上游原版 `wine-11.0-amd64-wow64` | 本地 Linux `5.4.302` VM | **`n`** | **`y`** | `crashed` (SIGSEGV 11) | `PASS` | `FAIL` | `signal_x86_64.c` 硬编码两处 `int $0x80`（`0xf3` / `0x7b`） |
| 3 | **LDT 补丁版 `wine-11.0-amd64-wow64`** | 本地 Linux `5.4.302` VM | **`n`** | **`y`** | `crashed` (SIGSEGV 11) | **`PASS`** | **`PASS`** | **`CS=0x23`, `FS=0x107` (LDT)，4 线程、VEH 异常恢复、32↔64 跨进程全部通过** |
| 4 | 上游原版 / LDT 补丁版 `wine-11.0-amd64-wow64` | **实车 `5.4.302-INFOZ` (Zen 1 V1807F)** | **`n`** | **`n`** (`ENOSYS 38`) | `crashed` (SIGSEGV 11) | **`PASS`** | **`BLOCKED`** | **实车阻断根因是 `MODIFY_LDT_SYSCALL=n` + Zen 1 `%fs=0`/`MSR_FS_BASE` 触发 SIGSEGV** |

原始数据来源：
- [PHASE3_REPORT.md](file:///home/wubin/github/GamePlay-Tesla/docs/PHASE3_REPORT.md)
- [summary.json](file:///home/wubin/github/GamePlay-Tesla/experiments/phase3/logs/summary.json)
- [REAL_CAR_VERIFICATION_REPORT.md](file:///home/wubin/github/GamePlay-Tesla/docs/REAL_CAR_VERIFICATION_REPORT.md)
- [wine-11.0-wow64-ldt-no-int80.patch](file:///home/wubin/github/GamePlay-Tesla/runtime/wine/wine-11.0-wow64-ldt-no-int80.patch)

---

## 二、对 `allplay-tesla` 通用游戏运行环境的架构意义

1. **纯 Windows x86_64 游戏（如 UE4 `*-Win64-Shipping.exe`、《双人成行》*It Takes Two*）**：
   - **完全不受 `IA32_EMULATION=n` 或 `MODIFY_LDT_SYSCALL=n` 影响**。
   - 在实车上直接走 **纯 64 位 Wine (10.0 / 11.0) + DXVK x64 (v2.7.1 / v3.2.1) + Mesa RADV Vulkan 1.4.305**，零 32 位 Linux 依赖。
2. **仅需在 `IA32_EMULATION=n` 但 `MODIFY_LDT_SYSCALL=y` 的 Linux 5.4 内核上跑 Win32 PE**：
   - 我们的 5 处源码补丁 (`wine-11.0-wow64-ldt-no-int80.patch`，`ntdll.so` 内 `int $0x80` 指令数为 **0**) 已实证可行。
3. **在实车原厂 `5.4.302-INFOZ`（`IA32_EMULATION=n` 且 `MODIFY_LDT_SYSCALL=n`）上遇到必需的 Win32 PE**：
   - **唯一不改内核的合法路径**是用户态 x86-32 指令模拟（如 FEX / Box32 / QEMU-i386 与 Wine WoW64 集成），仅在确实遇到无法绕过的 32 位组件时引入。
   - 对游戏本身而言，优先筛选纯 **Windows x86_64 PE** 可彻底规避此复杂度。
