#!/usr/bin/env python3
"""Summarize existing, windowed FPS logs offline. Does not launch or instrument a game."""
import argparse
import json
import math
import re
from pathlib import Path

RECORD = re.compile(
    r"t=(\d+(?:\.\d+)?) n=(\d+) res=(\d+x\d+) "
    r"avg_fps=(\d+(?:\.\d+)?) min_fps=(\d+(?:\.\d+)?) "
    r"avg_ms=(\d+(?:\.\d+)?) p95_ms=(\d+(?:\.\d+)?) "
    r"max_ms=(\d+(?:\.\d+)?) total=(\d+)"
)
MARKER = re.compile(r"MARKER:([A-Z0-9_]+)")


def summarize(lines):
    """Keep phase transition windows; don't silently drop slow frames."""
    sections = {}
    phase = "UNMARKED"
    previous_t = None
    previous_total = None
    for line_no, raw in enumerate(lines, 1):
        line = raw.strip()
        if not line:
            continue
        marker = MARKER.fullmatch(line)
        if marker:
            phase = marker[1]
            continue
        record = RECORD.fullmatch(line)
        if not record:
            raise ValueError(f"line {line_no}: unrecognized record")
        t, n, res, fps, min_fps, avg_ms, p95, maximum, total = record.groups()
        t, fps, min_fps, avg_ms, p95, maximum = map(
            float, (t, fps, min_fps, avg_ms, p95, maximum)
        )
        n, total = int(n), int(total)
        if not all(map(math.isfinite, (t, fps, min_fps, avg_ms, p95, maximum))):
            raise ValueError(f"line {line_no}: nonfinite measurement")
        if n <= 0 or avg_ms <= 0 or fps <= 0 or p95 > maximum or avg_ms > maximum:
            raise ValueError(f"line {line_no}: invalid measurement")
        if previous_t is not None and (t <= previous_t or total - previous_total != n):
            raise ValueError(f"line {line_no}: nonmonotonic time or missing frames")
        if total < n:
            raise ValueError(f"line {line_no}: inconsistent frame count")
        previous_t, previous_total = t, total
        section = sections.setdefault((phase, res), [])
        section.append((n, fps, avg_ms, p95, maximum))
    if not sections:
        raise ValueError("no FPS records")
    result = []
    for (phase, res), rows in sections.items():
        frames = sum(r[0] for r in rows)
        duration_ms = math.fsum(r[0] * r[2] for r in rows)
        result.append({
            "phase": phase,
            "resolution": res,
            "windows": len(rows),
            "frames": frames,
            "estimated_sample_seconds": round(duration_ms / 1000, 3),
            "approx_weighted_fps": round(frames * 1000 / duration_ms, 2),
            "min_window_avg_fps": min(r[1] for r in rows),
            "worst_window_p95_ms": max(r[3] for r in rows),
            "max_frame_ms": max(r[4] for r in rows),
        })
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("logs", nargs="+", type=Path)
    args = parser.parse_args()
    output = {}
    for path in args.logs:
        try:
            with path.open(encoding="utf-8") as file:
                output[str(path)] = summarize(file)
        except (OSError, ValueError) as err:
            parser.exit(2, f"{path}: {err}\n")
    print(json.dumps(output, indent=2, ensure_ascii=False, allow_nan=False))


if __name__ == "__main__":
    main()
