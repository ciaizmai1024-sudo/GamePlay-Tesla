#!/usr/bin/env sh
# Root-only temporary tmpfs installer & registrar for GamePlayView.
# - Does NOT modify rootfs, kernel, boot chain, OTA, geofence, or AllPlayView.
# - Does NOT install autostart by default; reboot cleanly restores stock state.
set -eu

if [ "$(id -u)" -ne 0 ]; then
  echo "ERROR: gameplay-install.sh requires root privileges." >&2
  exit 1
fi

ARCH=$(uname -m)
if [ "$ARCH" != "x86_64" ]; then
  echo "ERROR: unsupported architecture '$ARCH' (x86_64 required)." >&2
  exit 1
fi

SRC_DIR="${1:-$(cd "$(dirname "$0")/.." && pwd -P)}"
APPS_DST="/usr/tesla/UI/apps/GamePlayView"
INJECT_DST="/tmp/gameplay-tesla/inject"
BIN_DST="/mnt/steam/steam_verify/bin"
INIT_DISK_GB="${GPT_INIT_DISK_GB:-0}"
REGISTER_NOW="${GPT_REGISTER:-1}"
SCHEDULE_OFF="${GPT_SCHEDULE_OFFSET:-}"
DLOPEN_OFF="${GPT_LIBC_DLOPEN_OFFSET:-0x8f720}"

[ -f "$SRC_DIR/apps/GamePlayView/libGamePlayView.so" ] || {
  echo "ERROR: missing $SRC_DIR/apps/GamePlayView/libGamePlayView.so (build with -DGPT_BUILD_GAMEVIEW=ON first)" >&2
  exit 1
}

if ! grep -q " /usr/tesla/UI/apps tmpfs " /proc/mounts 2>/dev/null; then
  echo "WARNING: /usr/tesla/UI/apps is not mounted as tmpfs; aborting to avoid touching rootfs." >&2
  exit 1
fi

mkdir -p "$APPS_DST" "$INJECT_DST" "$BIN_DST"
cp -f "$SRC_DIR/apps/GamePlayView/libGamePlayView.so" "$APPS_DST/libGamePlayView.so"
cp -f "$SRC_DIR/apps/GamePlayView/app.conf" "$APPS_DST/app.conf"
cp -f "$SRC_DIR/apps/GamePlayView/gameplay.png" "$APPS_DST/gameplay.png"
chmod 755 "$APPS_DST/libGamePlayView.so"
chmod 644 "$APPS_DST/app.conf" "$APPS_DST/gameplay.png"

for f in gameplay_sched4.so gameplay_ptrace_call; do
  if [ -f "$SRC_DIR/inject/$f" ]; then
    cp -f "$SRC_DIR/inject/$f" "$INJECT_DST/$f"
    chmod 755 "$INJECT_DST/$f"
  fi
done
[ -f "$SRC_DIR/inject/gameplay_sched4.so" ] && cp -f "$SRC_DIR/inject/gameplay_sched4.so" "$APPS_DST/gameplay_sched4.so"

for f in gameplay-host; do
  if [ -f "$SRC_DIR/bin/$f" ]; then
    cp -f "$SRC_DIR/bin/$f" "$BIN_DST/$f"
    chmod 755 "$BIN_DST/$f"
  fi
done
for s in gameplay-storage.sh gameplay-session.sh gameplay-audio.sh gameplay-sleep-watch.sh gameplay-uninstall.sh; do
  if [ -f "$SRC_DIR/scripts/$s" ]; then
    cp -f "$SRC_DIR/scripts/$s" "$BIN_DST/$s"
    chmod 755 "$BIN_DST/$s"
  fi
done

if [ "$INIT_DISK_GB" != "0" ] && [ -x "$BIN_DST/gameplay-storage.sh" ]; then
  if [ ! -e "${GPT_GAMES_IMG:-/opt/games/usr/gameplay-games.img}" ]; then
    "$BIN_DST/gameplay-storage.sh" init-disk "$INIT_DISK_GB"
  fi
  "$BIN_DST/gameplay-storage.sh" mount
fi

if [ "$REGISTER_NOW" = "1" ] && [ -x "$INJECT_DST/gameplay_ptrace_call" ] && [ -f "$APPS_DST/gameplay_sched4.so" ]; then
  if [ -z "$SCHEDULE_OFF" ]; then
    if command -v nm >/dev/null 2>&1; then
      SCHEDULE_OFF=$(nm -D "$APPS_DST/gameplay_sched4.so" 2>/dev/null | awk '$3 == "gameplay_schedule" {print "0x" $1; exit}')
    fi
    [ -n "$SCHEDULE_OFF" ] || SCHEDULE_OFF="0x2790"
  fi
  QPID=$(pgrep -x QtCar | head -n 1 || true)
  if [ -n "$QPID" ]; then
    echo "Registering GamePlay icon into QtCar (pid=$QPID, sym=$SCHEDULE_OFF)..."
    "$INJECT_DST/gameplay_ptrace_call" "$QPID" "$DLOPEN_OFF" "$APPS_DST/gameplay_sched4.so" "$SCHEDULE_OFF"
  else
    echo "QtCar not running; skipped live icon registration."
  fi
fi

echo "GamePlay-Tesla installed to tmpfs ($APPS_DST)."
echo "No rootfs changes or autostart were added."
echo "Rollback: $BIN_DST/gameplay-uninstall.sh (or reboot)."
