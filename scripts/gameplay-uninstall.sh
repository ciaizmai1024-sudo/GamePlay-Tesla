#!/usr/bin/env sh
# Clean uninstall / rollback script for GamePlay-Tesla (requires root).
# Preserves Steam credentials and persistent game disk image unless --purge-disk is passed.
set -eu

if [ "$(id -u)" -ne 0 ]; then
  echo "ERROR: gameplay-uninstall.sh requires root privileges." >&2
  exit 1
fi

PURGE_DISK=0
for a in "$@"; do
  case "$a" in
    --purge-disk) PURGE_DISK=1 ;;
    *) echo "Unknown arg: $a" >&2; exit 2 ;;
  esac
done

for proc in gameplay-host gamescope Xwayland ItTakesTwo.exe steam.exe steamwebhelper.exe; do
  pkill -TERM -x "$proc" 2>/dev/null || true
done
sleep 2
for proc in gameplay-host gamescope Xwayland ItTakesTwo.exe steam.exe steamwebhelper.exe; do
  pkill -KILL -x "$proc" 2>/dev/null || true
done

rm -rf /usr/tesla/UI/apps/GamePlayView /tmp/gameplay-tesla /tmp/gpt_gs_xdg /tmp/gameplay-tesla.sock

MNT="${GPT_GAMES_MNT:-/mnt/gameplay-games}"
IMG="${GPT_GAMES_IMG:-/opt/games/usr/gameplay-games.img}"
if grep -q " $MNT " /proc/mounts 2>/dev/null; then
  umount "$MNT" 2>/dev/null || echo "WARNING: could not unmount $MNT"
fi

if [ "$PURGE_DISK" = "1" ] && [ -f "$IMG" ]; then
  rm -f -- "$IMG"
  echo "Removed persistent game image: $IMG"
else
  echo "Preserved persistent game image (if any) and Steam credentials."
fi
echo "GamePlay-Tesla uninstalled. Reboot QtCar (or restart UI only while parked) to clear app-bar icon."
