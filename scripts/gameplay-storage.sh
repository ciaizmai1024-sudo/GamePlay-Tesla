#!/usr/bin/env sh
# Persistent Steam library manager for GamePlay-Tesla.
# Manages an ext4 loopback image on a writable persistent partition (e.g. /opt/games/usr,
# mounted noexec by default) so Steam games can be downloaded, executed, listed, and deleted
# without touching rootfs, TeslaCam USB, or factory .ssq packages.
set -eu

IMG_PATH="${GPT_GAMES_IMG:-/opt/games/usr/gameplay-games.img}"
MOUNT_POINT="${GPT_GAMES_MNT:-/mnt/gameplay-games}"
LIBRARY_ROOT="${GPT_STEAM_LIBRARY:-$MOUNT_POINT}"
STEAMAPPS="$LIBRARY_ROOT/steamapps"
RUNTIME_BASE="${GPT_RUNTIME_BASE:-/mnt/steam/steam_verify}"

usage() {
  cat <<'EOF'
Usage: gameplay-storage.sh <command> [args...]

Commands:
  status                    Show persistent disk image & free space status
  init-disk [SIZE_GB]       Create sparse ext4 loopback image (default: 64 GB) [root]
  mount                     Mount loopback image with exec enabled [root]
  umount                    Unmount loopback image cleanly [root]
  list                      List installed Steam games (human-readable)
  list-tsv                  List installed Steam games (appid<TAB>name<TAB>size_bytes<TAB>installdir)
  delete <APPID>            Disabled: use Steam's own uninstall and verify backups
  launch <APPID>            Request running Steam to launch AppID (set GPT_STEAM_DISPLAY)
EOF
}

require_root() {
  if [ "$(id -u)" -ne 0 ]; then
    echo "ERROR: root privileges required for '$1'." >&2
    exit 1
  fi
}

is_mounted() {
  grep -q " $MOUNT_POINT " /proc/mounts 2>/dev/null
}

read_acf_field() {
  file="$1"; key="$2"
  awk -v k="$key" -F'"' '$2 == k {print $4; exit}' "$file"
}

cmd_status() {
  echo "IMG_PATH=$IMG_PATH"
  echo "MOUNT_POINT=$MOUNT_POINT"
  echo "LIBRARY_ROOT=$LIBRARY_ROOT"
  echo "MOUNTED=$(is_mounted && echo yes || echo no)"
  if [ -f "$IMG_PATH" ]; then
    ls -lh "$IMG_PATH"
  fi
  if [ -d "$LIBRARY_ROOT" ]; then
    echo "LIBRARY_FILESYSTEM (logical mounted filesystem):"
    df -h "$LIBRARY_ROOT"
  fi
  parent_dir=$(dirname "$IMG_PATH")
  if [ -d "$parent_dir" ]; then
    echo "BACKING_FILESYSTEM (physical free space for image):"
    df -h "$parent_dir"
    echo "Sparse image capacity is not a guarantee of physical free space."
  fi
}

cmd_init_disk() {
  require_root "init-disk"
  size_gb="${1:-64}"
  case "$size_gb" in
    ''|*[!0-9]*) echo "ERROR: invalid SIZE_GB '$size_gb'" >&2; exit 2 ;;
  esac
  if [ "$size_gb" -lt 4 ] || [ "$size_gb" -gt 200 ]; then
    echo "ERROR: SIZE_GB must be between 4 and 200" >&2
    exit 2
  fi
  if [ -e "$IMG_PATH" ]; then
    echo "Image already exists: $IMG_PATH (refusing to overwrite)" >&2
    exit 1
  fi
  parent_dir=$(dirname "$IMG_PATH")
  mkdir -p "$parent_dir" "$MOUNT_POINT"
  # Sparse allocation: consumes host blocks only as games are downloaded.
  truncate -s "${size_gb}G" "$IMG_PATH"
  mkfs.ext4 -F -L "GPT_GAMES" "$IMG_PATH"
  echo "Created sparse ${size_gb}G ext4 image: $IMG_PATH"
}

cmd_mount() {
  require_root "mount"
  [ -f "$IMG_PATH" ] || { echo "ERROR: image not found: $IMG_PATH (run init-disk first)" >&2; exit 1; }
  mkdir -p "$MOUNT_POINT"
  if is_mounted; then
    echo "Already mounted: $MOUNT_POINT"
    return 0
  fi
  mount -o loop,rw,relatime "$IMG_PATH" "$MOUNT_POINT"
  mkdir -p "$MOUNT_POINT/steamapps/common" "$MOUNT_POINT/steamapps/downloading" "$MOUNT_POINT/steamapps/shadercache"
  chown -R tesla:tesla "$MOUNT_POINT/steamapps" 2>/dev/null || true
  echo "Mounted $IMG_PATH -> $MOUNT_POINT (rw, exec enabled)"
}

cmd_umount() {
  require_root "umount"
  if ! is_mounted; then
    echo "Not mounted: $MOUNT_POINT"
    return 0
  fi
  umount "$MOUNT_POINT"
  echo "Unmounted $MOUNT_POINT"
}

cmd_list() {
  tsv="${1:-0}"
  if [ ! -d "$STEAMAPPS" ]; then
    echo "No steamapps directory at $STEAMAPPS" >&2
    return 0
  fi
  found=0
  for acf in "$STEAMAPPS"/appmanifest_*.acf; do
    [ -f "$acf" ] || continue
    appid=$(read_acf_field "$acf" "appid")
    name=$(read_acf_field "$acf" "name")
    idir=$(read_acf_field "$acf" "installdir")
    sz=$(read_acf_field "$acf" "SizeOnDisk")
    [ -n "$appid" ] || continue
    [ -n "$sz" ] || sz=0
    if [ "$tsv" = "1" ]; then
      printf '%s\t%s\t%s\t%s\n' "$appid" "${name:-App $appid}" "$sz" "$idir"
    else
      mb=$((sz / 1048576))
      printf 'AppID %-8s  %6d MB  %-32s  (%s)\n' "$appid" "$mb" "${name:-App $appid}" "$idir"
    fi
    found=$((found + 1))
  done
  if [ "$tsv" = "0" ] && [ "$found" -eq 0 ]; then
    echo "No installed games in $STEAMAPPS"
  fi
}

cmd_delete() {
  # A game may have local saves in its installation directory. External
  # deletion cannot confirm that Steam has stopped writing or synced saves.
  # Fail closed until a supported uninstall workflow can guarantee this.
  echo "REFUSED: direct game deletion is disabled. Back up saves and use Steam's uninstall feature." >&2
  return 3
}

cmd_launch() {
  appid="${1:-}"
  case "$appid" in
    ''|*[!0-9]*) echo "ERROR: AppID must be numeric" >&2; exit 2 ;;
  esac
  # Use the nested display verified by the host, not the first socket left
  # behind by a previous gamescope. Never launch Wine on the car's :0.
  GS_DISP="${GPT_STEAM_DISPLAY:-${DISPLAY:-}}"
  case "$GS_DISP" in :*) ;; *) GS_DISP= ;; esac
  n=${GS_DISP#:}
  n=${n%.0}
  case "$n" in
    ''|0*|*[!0-9]*) echo 'ERROR: set GPT_STEAM_DISPLAY to the active gamescope display' >&2; exit 2 ;;
  esac
  if [ ! -S "/tmp/.X11-unix/X$n" ]; then
    echo "ERROR: Steam display $GS_DISP is unavailable" >&2; exit 1
  fi
  set -- "$appid"
  if [ "$appid" = 1426210 ]; then
    # UE4 launch flags, passed through Steam without editing saves/settings.
    case "${GPT_ITT_RENDER_SIZE:-}" in
      1152x720|1280x800|1440x900|1920x1200|1152x624|1280x694|1440x780|1920x1040)
        set -- "$appid" -windowed -ForceRes "-ResX=${GPT_ITT_RENDER_SIZE%x*}" "-ResY=${GPT_ITT_RENDER_SIZE#*x}" ;;
    esac
  fi
  if [ "$(id -u)" -eq 0 ] && [ -x /mnt/steam/runtime/bin/run_as_tesla ]; then
    exec /mnt/steam/runtime/bin/run_as_tesla env \
      DISPLAY="$GS_DISP" \
      HOME="$RUNTIME_BASE/home" \
      WINEPREFIX="$RUNTIME_BASE/wineprefix" \
      WINEARCH=win64 \
      WINEDEBUG=-all,+err \
      PATH="$RUNTIME_BASE/wine-11.0/bin:$PATH" \
      "$RUNTIME_BASE/wine-11.0/bin/wine" "$RUNTIME_BASE/steam/steam.exe" -applaunch "$@"
  else
    exec env \
      DISPLAY="$GS_DISP" \
      HOME="$RUNTIME_BASE/home" \
      WINEPREFIX="$RUNTIME_BASE/wineprefix" \
      WINEARCH=win64 \
      WINEDEBUG=-all,+err \
      PATH="$RUNTIME_BASE/wine-11.0/bin:$PATH" \
      "$RUNTIME_BASE/wine-11.0/bin/wine" "$RUNTIME_BASE/steam/steam.exe" -applaunch "$@"
  fi
}

cmd="${1:-help}"
shift || true
case "$cmd" in
  status) cmd_status ;;
  init-disk) cmd_init_disk "$@" ;;
  mount) cmd_mount ;;
  umount) cmd_umount ;;
  list) cmd_list 0 ;;
  list-tsv) cmd_list 1 ;;
  delete) cmd_delete "$@" ;;
  launch) cmd_launch "$@" ;;
  -h|--help|help) usage ;;
  *) echo "Unknown command: $cmd" >&2; usage >&2; exit 2 ;;
esac
