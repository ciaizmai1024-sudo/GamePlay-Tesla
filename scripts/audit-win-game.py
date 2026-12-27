#!/usr/bin/env python3
"""audit-win-game.py — Recursively audit a Windows game directory's PE binaries
(x86_64 vs x86-32, total size, key DLL references) without executing anything."""
import json
import os
import struct
import sys
from pathlib import Path

MACHINE_MAP = {
    0x014C: "x86-32 (I386)",
    0x8664: "x86-64 (AMD64)",
    0xAA64: "ARM64",
    0x01C0: "ARM",
}

def read_pe_machine(path: Path) -> str:
    try:
        with path.open("rb") as f:
            if f.read(2) != b"MZ":
                return "not-PE"
            f.seek(0x3C)
            pe_off_raw = f.read(4)
            if len(pe_off_raw) < 4:
                return "invalid-PE"
            pe_off = struct.unpack("<I", pe_off_raw)[0]
            f.seek(pe_off)
            if f.read(4) != b"PE\x00\x00":
                return "not-PE"
            mach_raw = f.read(2)
            if len(mach_raw) < 2:
                return "invalid-PE"
            mach = struct.unpack("<H", mach_raw)[0]
            return MACHINE_MAP.get(mach, f"unknown-0x{mach:04x}")
    except OSError as e:
        return f"error:{e}"

def main():
    if len(sys.argv) < 2:
        print(f"Usage: {sys.argv[0]} <game_dir> [output_json]", file=sys.stderr)
        sys.exit(1)

    root = Path(sys.argv[1]).resolve()
    if not root.is_dir():
        print(f"Error: not a directory: {root}", file=sys.stderr)
        sys.exit(2)

    total_bytes = 0
    exes = []
    dlls = []
    interesting = []
    keys = ("steam_api", "d3d11", "dxgi", "d3dcompiler", "xinput", "xaudio", "vcruntime", "msvcp", "ue4", "prereq", "launcher", "shipping")

    for dirpath, _, filenames in os.walk(root):
        for name in filenames:
            p = Path(dirpath) / name
            try:
                sz = p.stat().st_size
            except OSError:
                continue
            total_bytes += sz
            low = name.lower()
            if low.endswith((".exe", ".dll")):
                rel = str(p.relative_to(root))
                arch = read_pe_machine(p)
                rec = {"path": rel, "size_bytes": sz, "arch": arch}
                if low.endswith(".exe"):
                    exes.append(rec)
                else:
                    dlls.append(rec)
                if any(k in low for k in keys):
                    interesting.append(rec)

    x64_exes = [r for r in exes if r["arch"].startswith("x86-64")]
    x86_exes = [r for r in exes if r["arch"].startswith("x86-32")]
    x64_dlls = [r for r in dlls if r["arch"].startswith("x86-64")]
    x86_dlls = [r for r in dlls if r["arch"].startswith("x86-32")]

    report = {
        "root": str(root),
        "total_bytes": total_bytes,
        "total_gib": round(total_bytes / (1024 ** 3), 3),
        "summary": {
            "exe_total": len(exes),
            "exe_x86_64": len(x64_exes),
            "exe_x86_32": len(x86_exes),
            "dll_total": len(dlls),
            "dll_x86_64": len(x64_dlls),
            "dll_x86_32": len(x86_dlls),
        },
        "exes": sorted(exes, key=lambda r: r["path"]),
        "key_files": sorted(interesting, key=lambda r: r["path"]),
        "x86_32_files": sorted(x86_exes + x86_dlls, key=lambda r: r["path"]),
    }

    text = json.dumps(report, indent=2, ensure_ascii=False)
    if len(sys.argv) >= 3:
        out = Path(sys.argv[2])
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(text + "\n", encoding="utf-8")
    print(text)

if __name__ == "__main__":
    main()
