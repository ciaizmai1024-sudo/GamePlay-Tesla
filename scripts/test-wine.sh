#!/usr/bin/env bash
# Phase 3 Wine compatibility test runner (host or Linux 5.4.302 VM).
set -euo pipefail
WINE_BIN="${1:?Usage: test-wine.sh <wine-bin> <tests-dir> <out-json>}"
TESTS_DIR="${2:?}"
OUT_JSON="${3:?}"
PREFIX="${WINEPREFIX:-/tmp/gpt-p3-prefix-$$}"

export WINEPREFIX="$PREFIX"
export WINEDEBUG=-all
export DISPLAY="${DISPLAY:-}"
rm -rf "$PREFIX"
mkdir -p "$PREFIX"

run_one() {
    local label="$1"
    shift
    local out rc=0
    out=$(timeout 45 "$WINE_BIN" "$@" 2>/dev/null) || rc=$?
    echo "{\"label\":\"$label\",\"exit_code\":$rc,\"output_len\":${#out}}"
    if [[ "$label" == "win32_pe_test" ]]; then echo "$out" >&2; fi
}

echo "Running Wine compatibility suite: $WINE_BIN"
"$WINE_BIN" --version || true
"$WINE_BIN" wineboot -u >/dev/null 2>&1 || true

WIN64_HELLO="$TESTS_DIR/win64_hello.exe"
WIN32_TEST="$TESTS_DIR/win32_pe_test.exe"
SPAWN32="$TESTS_DIR/spawn_child_32.exe"
SPAWN64="$TESTS_DIR/spawn_child_64.exe"
PROBE64="$TESTS_DIR/win64_subsystem_probe.exe"

{
    echo "{"
    echo "  \"wine_bin\": \"$WINE_BIN\","
    echo "  \"kernel\": \"$(uname -r)\","
    echo "  \"tests\": ["
    echo -n "    "; run_one "win64_hello" "$WIN64_HELLO"; echo ","
    echo -n "    "; run_one "win32_pe_test" "$WIN32_TEST"; echo ","
    echo -n "    "; run_one "spawn_32_to_64" "$SPAWN32" "$WIN64_HELLO"; echo ","
    echo -n "    "; run_one "spawn_64_to_32" "$SPAWN64" "$WIN32_TEST"; echo ","
    echo -n "    "; run_one "win64_subsystem_probe" "$PROBE64"
    echo "  ]"
    echo "}"
} > "$OUT_JSON"

wineserver -k >/dev/null 2>&1 || true
rm -rf "$PREFIX"
cat "$OUT_JSON"
