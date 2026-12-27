#!/usr/bin/env bash
# pack-win64-steam-clean.sh — Build a clean, credential-free, rollback-ready
# Windows x64 Steam client deployment tarball for Tesla GamePlay / tesla-proton.
# STRICTLY EXCLUDES account credentials, login tokens, ssfn files, userdata,
# config/, htmlcache/, and personal logs.
set -euo pipefail

SRC="${1:-/home/wubin/github/GamePlay-Tesla/experiments/phase4/tmp/win64_steam_clean}"
OUT="${2:-/home/wubin/github/GamePlay-Tesla/dist/win64-steam-1797911173-clean.tar.gz}"

if [[ ! -f "$SRC/steam.exe" ]]; then
  echo "Error: steam.exe not found in $SRC" >&2
  exit 2
fi

mkdir -p "$(dirname "$OUT")"

tar -C "$SRC" -czf "$OUT" \
  --exclude='config' \
  --exclude='userdata' \
  --exclude='ssfn*' \
  --exclude='htmlcache' \
  --exclude='logs' \
  --exclude='dumps' \
  --exclude='steamapps' \
  --exclude='depotcache' \
  --exclude='package' \
  --exclude='appcache' \
  --exclude='*.log' \
  --exclude='.crash' \
  --exclude='update_hosts_cached.vdf' \
  --exclude='bin/gldriverquery.exe' \
  --exclude='bin/vulkandriverquery.exe' \
  .

sha256sum "$OUT" > "${OUT}.sha256"
ls -lh "$OUT" "${OUT}.sha256"
echo "Clean package ready (no credentials, no tokens, no optional 32-bit driver query exes)."
