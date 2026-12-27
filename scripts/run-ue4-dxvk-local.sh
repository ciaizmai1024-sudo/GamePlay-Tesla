#!/usr/bin/env bash
# run-ue4-dxvk-local.sh — Run a Windows x86_64 UE4 game/demo in a completely isolated
# local Wine 11.0 + DXVK prefix (Xvfb headless X11), recording DXVK HUD/log metrics.
# Designed for reuse with allplay-tesla / It Takes Two pre-validation.
set -euo pipefail

if [[ $# -lt 2 ]]; then
  echo "Usage: $0 <exe_path> <dxvk_version: 2.7.1|3.2.1> [duration_sec=60] [work_dir]" >&2
  exit 1
fi

GAME_EXE="$(realpath "$1")"
DXVK_VER="$2"
DURATION="${3:-60}"
WORK_DIR="$(realpath -m "${4:-/home/wubin/github/GamePlay-Tesla/experiments/games/ue4_local}")"

REPO_ROOT="/home/wubin/github/GamePlay-Tesla"
WINE_DIR="${WINE_DIR:-$REPO_ROOT/runtime/wine/prebuilt/wine-11.0-amd64-wow64}"
WINE_BIN="$WINE_DIR/bin/wine"
DXVK_X64="$REPO_ROOT/runtime/dxvk/dxvk-${DXVK_VER}/x64"

if [[ ! -x "$WINE_BIN" ]]; then
  echo "Error: wine binary not executable: $WINE_BIN" >&2
  exit 2
fi
if [[ ! -d "$DXVK_X64" ]]; then
  echo "Error: DXVK x64 dir not found: $DXVK_X64" >&2
  exit 2
fi

PREFIX="$WORK_DIR/wineprefix-dxvk-${DXVK_VER}"
LOG_DIR="$WORK_DIR/logs-dxvk-${DXVK_VER}"
mkdir -p "$PREFIX" "$LOG_DIR"

export WINEPREFIX="$PREFIX"
export WINEARCH="win64"
export WINEDEBUG="-all,+err,+loaddll"
export WINEDLLOVERRIDES="d3d11=n,b;dxgi=n,b;d3d10core=n,b;d3d9=n,b;winemenubuilder.exe=d;mscoree,mshtml="
export DXVK_HUD="fps,frametimes,gpuload,memory,api,compiler"
export DXVK_LOG_PATH="$LOG_DIR"
export DXVK_LOG_LEVEL="info"
export DXVK_STATE_CACHE_PATH="$LOG_DIR"
export XDG_CACHE_HOME="$WORK_DIR/cache"
mkdir -p "$XDG_CACHE_HOME"

# Initialize prefix if needed
if [[ ! -d "$PREFIX/drive_c/windows/system32" ]]; then
  echo "[1/3] Initializing isolated 64-bit WINEPREFIX at $PREFIX ..."
  xvfb-run -a -s "-screen 0 1280x720x24" "$WINE_BIN" wineboot -u >"$LOG_DIR/wineboot.log" 2>&1 || true
fi

# Install DXVK x64 DLLs (pure 64-bit PE, no 32-bit Linux libs)
echo "[2/3] Installing DXVK v${DXVK_VER} x64 DLLs into system32 ..."
cp -f "$DXVK_X64/d3d11.dll" "$DXVK_X64/dxgi.dll" "$DXVK_X64/d3d10core.dll" "$DXVK_X64/d3d9.dll" "$PREFIX/drive_c/windows/system32/"

# Launch UE4 game with DX11 forced and sample CPU/RSS
echo "[3/3] Running $(basename "$GAME_EXE") for ${DURATION}s under Xvfb 1280x720 ..."
CSV="$LOG_DIR/metrics.csv"
echo "elapsed_s,pid,cpu_pct,rss_kb" > "$CSV"

xvfb-run -a -s "-screen 0 1280x720x24" \
  "$WINE_BIN" "$GAME_EXE" -d3d11 -windowed -ResX=1280 -ResY=720 -log \
  >"$LOG_DIR/wine_stdout.log" 2>&1 &
WRAP_PID=$!

START=$(date +%s)
TARGET=$((START + DURATION))
GAME_BASE="$(basename "$GAME_EXE")"
while true; do
  NOW=$(date +%s)
  ELAPSED=$((NOW - START))
  if ! kill -0 "$WRAP_PID" 2>/dev/null; then
    echo "EXITED at ${ELAPSED}s"
    break
  fi
  GPID=$(pgrep -f "$GAME_BASE" | head -n1 || true)
  if [[ -n "$GPID" ]]; then
    read -r PCPU RSS < <(ps -o pcpu=,rss= -p "$GPID" 2>/dev/null || echo "NA NA")
    echo "${ELAPSED},${GPID},${PCPU:-NA},${RSS:-NA}" >> "$CSV"
  fi
  if [[ "$NOW" -ge "$TARGET" ]]; then
    kill -TERM "$WRAP_PID" 2>/dev/null || true
    pkill -TERM -f "$GAME_BASE" 2>/dev/null || true
    break
  fi
  sleep 2
done
wait "$WRAP_PID" 2>/dev/null || true
echo "Done. Logs saved to $LOG_DIR"
