#!/usr/bin/env bash
# audit-native-game.sh — Audit a native Linux game binary (ELF arch, glibc, missing libs)
# and emit a structured JSON record matching the GamePlay-Tesla 14-field matrix.
set -euo pipefail

if [[ $# -lt 2 ]]; then
  echo "Usage: $0 <game_name> <elf_binary> [ld_library_path] [output_json]" >&2
  exit 1
fi

GAME_NAME="$1"
ELF_BIN="$2"
EXTRA_LD_PATH="${3:-}"
OUT_JSON="${4:-}"

if [[ ! -f "$ELF_BIN" ]]; then
  echo "Error: binary not found: $ELF_BIN" >&2
  exit 2
fi

ELF_ARCH=$(file -b "$ELF_BIN" | cut -d',' -f1-2)
GLIBC_REQ=$(readelf -V "$ELF_BIN" 2>/dev/null | grep -oE 'GLIBC_[0-9.]+' | sort -V | tail -n1 || true)
GLIBC_REQ="${GLIBC_REQ:-unknown}"

if [[ -n "$EXTRA_LD_PATH" ]]; then
  LDD_OUT=$(LD_LIBRARY_PATH="$EXTRA_LD_PATH" ldd "$ELF_BIN" 2>&1 || true)
else
  LDD_OUT=$(ldd "$ELF_BIN" 2>&1 || true)
fi

MISSING_LIBS_JSON="[]"
if command -v python3 >/dev/null 2>&1; then
  MISSING_LIBS_JSON=$(LDD_OUT="$LDD_OUT" python3 - <<'PY'
import json, os, re
missing = []
for line in os.environ.get("LDD_OUT", "").splitlines():
    m = re.match(r"^\s*(\S+)\s*=>\s*not found", line)
    if m:
        missing.append(m.group(1))
print(json.dumps(missing))
PY
)
fi

# Collect host/car info if available
OPENGL_VER="NOT_TESTED"
GPU_RENDERER="NOT_TESTED"
RESOLUTION="NOT_TESTED"

if [[ -n "${DISPLAY:-}" ]] && command -v glxinfo >/dev/null 2>&1; then
  GLX_OUT=$(glxinfo -B 2>/dev/null || true)
  if [[ -n "$GLX_OUT" ]]; then
    OPENGL_VER=$(echo "$GLX_OUT" | awk -F': ' '/OpenGL version string:/{print $2; exit}')
    GPU_RENDERER=$(echo "$GLX_OUT" | awk -F': ' '/OpenGL renderer string:/{print $2; exit}')
  fi
fi

# Escape helper
json_str() {
  python3 -c 'import json,sys; print(json.dumps(sys.argv[1]))' "$1"
}

JSON_PAYLOAD=$(cat <<EOF
{
  "game_name": $(json_str "$GAME_NAME"),
  "elf_architecture": $(json_str "$ELF_ARCH"),
  "glibc_required": $(json_str "$GLIBC_REQ"),
  "missing_libraries": $MISSING_LIBS_JSON,
  "opengl_version": $(json_str "${OPENGL_VER:-NOT_TESTED}"),
  "gpu_renderer": $(json_str "${GPU_RENDERER:-NOT_TESTED}"),
  "resolution": $(json_str "$RESOLUTION"),
  "average_fps": "NOT_TESTED",
  "minimum_fps": "NOT_TESTED",
  "cpu_usage": "NOT_TESTED",
  "gpu_usage": "NOT_TESTED",
  "audio_status": "NOT_TESTED",
  "controller_status": "NOT_TESTED",
  "soak_test_30min": "NOT_TESTED"
}
EOF
)

if [[ -n "$OUT_JSON" ]]; then
  mkdir -p "$(dirname "$OUT_JSON")"
  printf '%s\n' "$JSON_PAYLOAD" > "$OUT_JSON"
fi
printf '%s\n' "$JSON_PAYLOAD"
