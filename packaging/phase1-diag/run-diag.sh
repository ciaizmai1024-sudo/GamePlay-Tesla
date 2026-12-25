#!/bin/sh
# Read-only Phase 1 diagnostic runner. Does not modify system configuration.
set -eu
DIR=$(CDPATH= cd -- "$(dirname -- "$0")" && pwd)
OUT="${1:-$DIR/gameplay-diag-$(date -u +%Y%m%dT%H%M%SZ).json}"
DISPLAY="${DISPLAY:-:0.0}" "$DIR/bin/gameplay-diag" --output "$OUT"
echo "Diagnostic JSON written to: $OUT"
