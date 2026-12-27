#!/bin/sh
# Safely stop and optionally remove the isolated real-car Windows x64 Steam
# verification directory (/mnt/steam/steam_verify).
#
# Never touches /mnt/steam/runtime, stock system files, services, or QtCar.
# Usage:
#   ssh car-tailnet 'sh -s' < scripts/cleanup-car-steam-verify.sh             # dry-run
#   ssh car-tailnet 'sh -s -- --confirm' < scripts/cleanup-car-steam-verify.sh

set -u

VERIFY_DIR="/mnt/steam/steam_verify"
CONFIRM=0
if [ "${1:-}" = "--confirm" ]; then
  CONFIRM=1
fi

echo "=== cleanup-car-steam-verify (confirm=$CONFIRM) ==="

find_verify_pids() {
  for p in /proc/[0-9]*; do
    pid=${p##*/}
    [ "$pid" = "$$" ] && continue
    exe=$(readlink "$p/exe" 2>/dev/null || true)
    case "$exe" in
      "${VERIFY_DIR}"/*)
        comm=$(cat "$p/comm" 2>/dev/null || echo "unknown")
        echo "$pid $comm $exe"
        ;;
    esac
  done
}

PROCS=$(find_verify_pids)
if [ -n "$PROCS" ]; then
  echo "Matching test processes:"
  echo "$PROCS"
  if [ "$CONFIRM" -eq 1 ]; then
    echo "$PROCS" | while read -r pid _comm _exe; do
      [ -n "$pid" ] && kill -TERM "$pid" 2>/dev/null || true
    done
    sleep 4
    REMAIN=$(find_verify_pids)
    if [ -n "$REMAIN" ]; then
      echo "Force-stopping remaining PIDs:"
      echo "$REMAIN"
      echo "$REMAIN" | while read -r pid _comm _exe; do
        [ -n "$pid" ] && kill -KILL "$pid" 2>/dev/null || true
      done
      sleep 1
    fi
  fi
else
  echo "Matching test processes: none"
fi

if [ -d "$VERIFY_DIR" ]; then
  du -sh "$VERIFY_DIR" 2>/dev/null || true
  if [ "$CONFIRM" -eq 1 ]; then
    rm -rf "$VERIFY_DIR"
    echo "Removed $VERIFY_DIR"
  else
    echo "DRY-RUN: would remove $VERIFY_DIR (pass --confirm to delete)"
  fi
else
  echo "Directory already absent: $VERIFY_DIR"
fi

echo "=== Post-check ==="
LEFT=$(find_verify_pids)
if [ -z "$LEFT" ]; then
  echo "verify_procs=0"
else
  echo "verify_procs_remaining:"
  echo "$LEFT"
fi
if [ -d /mnt/steam/runtime ]; then
  echo "runtime_intact=yes"
else
  echo "runtime_intact=no"
fi
ps -eo pid,pcpu,rss,comm | awk 'NR==1 || $4=="QtCar"'
df -h /mnt/steam
