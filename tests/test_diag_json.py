#!/usr/bin/env python3
"""Validate gameplay-diag JSON output schema and read-only safety."""
import json
import subprocess
import sys

def main():
    if len(sys.argv) != 2:
        print("usage: test_diag_json.py <gameplay-diag>", file=sys.stderr)
        return 2
    exe = sys.argv[1]
    res = subprocess.run([exe], capture_output=True, text=True, check=True, timeout=15)
    data = json.loads(res.stdout)

    required_top = [
        "schema", "tool_version", "timestamp_utc", "read_only_mode",
        "cpu", "memory", "kernel", "libraries", "x11", "opengl",
        "vulkan", "wine", "audio", "input", "storage",
    ]
    for key in required_top:
        assert key in data, f"missing top-level key: {key}"

    assert data["schema"] == "gameplay-tesla.diag.v1"
    assert data["read_only_mode"] is True
    assert data["cpu"]["logical_online"] >= 1
    assert data["memory"]["total_bytes"] > 0
    assert data["kernel"]["release"]
    assert "CONFIG_IA32_EMULATION" in data["kernel"]["config"]
    assert "CONFIG_MODIFY_LDT_SYSCALL" in data["kernel"]["config"]
    assert "modify_ldt_read" in data["kernel"]["probes"]
    assert data["libraries"]["glibc_version"]
    assert isinstance(data["storage"], list) and len(data["storage"]) >= 1
    assert "int80_compat_probe" in data["kernel"]["probes"]
    assert data["kernel"]["probes"]["int80_compat_probe"]["status"] == "skipped"

    # Ensure --probe-int80 also emits valid JSON
    res2 = subprocess.run([exe, "--probe-int80"], capture_output=True, text=True, check=True, timeout=15)
    data2 = json.loads(res2.stdout)
    assert data2["kernel"]["probes"]["int80_compat_probe"]["status"] in ("supported", "crashed", "failed", "fork_error")

    print("PASS: gameplay-diag JSON schema and probes verified")
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
