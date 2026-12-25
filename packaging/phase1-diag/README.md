# Phase 1 独立只读诊断包

- 仅包含 `bin/gameplay-diag` 与 `run-diag.sh`。
- 默认只读，不安装软件包，不修改系统配置，不接触 AllPlay，不采集账号、令牌或 VIN。
- 动态加载 `libvulkan.so.1`、`libX11.so.6`、`libGL.so.1`、`libasound.so.2`、`libSDL2-2.0.so.0`、`libgstreamer-1.0.so.0`，缺少任一库仍可正常输出完整 JSON。
- 如需探测内核是否支持 `int $0x80`（默认跳过），可手动追加 `--probe-int80`（在隔离 fork 子进程中执行）。
- 卸载：直接删除解压目录即可，无任何系统残留。
