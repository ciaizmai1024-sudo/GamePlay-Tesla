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
  delete <APPID> [--yes] [--force]
                            Safely delete game manifest + common/<installdir> inside steamapps/
  launch <APPID>            Request running Steam client to launch AppID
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

safe_installdir() {
  d="$1"
  [ -n "$d" ] || return 1
  case "$d" in
    /*|*..*|*/*|*\\*) return 1 ;;
  esac
  return 0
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
    df -h "$LIBRARY_ROOT"
  fi
  parent_dir=$(dirname "$IMG_PATH")
  if [ -d "$parent_dir" ]; then
    df -h "$parent_dir"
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
  appid="${1:-}"
  shift || true
  confirmed=0
  force=0
  for a in "$@"; do
    case "$a" in
      --yes) confirmed=1 ;;
      --force) force=1 ;;
      *) echo "Unknown flag: $a" >&2; exit 2 ;;
    esac
  done
  case "$appid" in
    ''|*[!0-9]*) echo "ERROR: AppID must be numeric" >&2; exit 2 ;;
  esac
  if [ "$appid" = "228980" ] && [ "$force" != "1" ]; then
    echo "REFUSED: AppID 228980 is Steamworks Common Redistributables (pass --force to delete)." >&2
    exit 3
  fi
  acf="$STEAMAPPS/appmanifest_${appid}.acf"
  [ -f "$acf" ] || { echo "ERROR: manifest not found: $acf" >&2; exit 1; }
  idir=$(read_acf_field "$acf" "installdir")
  name=$(read_acf_field "$acf" "name")
  if ! safe_installdir "$idir"; then
    echo "ERROR: unsafe installdir '$idir' in $acf" >&2
    exit 1
  fi
  common_real=$(cd "$STEAMAPPS/common" 2>/dev/null && pwd -P) || { echo "ERROR: missing $STEAMAPPS/common" >&2; exit 1; }
  target="$common_real/$idir"
  # Refuse deleting symlinks that escape steamapps/common
  if [ -L "$target" ]; then
    resolved=$(readlink -f "$target" 2>/dev/null || echo "")
    case "$resolved" in
      "$common_real"/*) ;;
      *) echo "ERROR: refusing symlink target outside steamapps/common: $target -> $resolved" >&2; exit 1 ;;
    esac
  fi
  if [ "$confirmed" != "1" ]; then
    echo "About to delete AppID $appid (${name:-unknown}):"
    echo "  Manifest: $acf"
    echo "  Folder:   $target"
    echo "Re-run with --yes to confirm."
    exit 2
  fi
  [ -e "$target" ] || [ -L "$target" ] && rm -rf -- "$target"
  rm -f -- "$acf" "$STEAMAPPS/shadercache/$appid" 2>/dev/null || rm -rf -- "$STEAMAPPS/shadercache/$appid"
  echo "Deleted AppID $appid (${name:-unknown}). Steam credentials and saves were preserved."
}

cmd_launch() {
  appid="${1:-}"
  case "$appid" in
    ''|*[!0-9]*) echo "ERROR: AppID must be numeric" >&2; exit 2 ;;
  esac
  GS_DISP="${DISPLAY:-:1}"
  for n in 1 2 3; do
    if [ -S "/tmp/.X11-unix/X$n" ]; then GS_DISP=":$n"; break; fi
  done
  if [ "$(id -u)" -eq 0 ] && [ -x /mnt/steam/runtime/bin/run_as_tesla ]; then
    exec /mnt/steam/runtime/bin/run_as_tesla env \
      DISPLAY="$GS_DISP" \
      HOME="$RUNTIME_BASE/home" \
      WINEPREFIX="$RUNTIME_BASE/wineprefix" \
      WINEARCH=win64 \
      WINEDEBUG=-all,+err \
      PATH="$RUNTIME_BASE/wine-11.0/bin:$PATH" \
      "$RUNTIME_BASE/wine-11.0/bin/wine" "$RUNTIME_BASE/steam/steam.exe" -applaunch "$appid"
  else
    exec env \
      DISPLAY="$GS_DISP" \
      HOME="$RUNTIME_BASE/home" \
      WINEPREFIX="$RUNTIME_BASE/wineprefix" \
      WINEARCH=win64 \
      WINEDEBUG=-all,+err \
      PATH="$RUNTIME_BASE/wine-11.0/bin:$PATH" \
      "$RUNTIME_BASE/wine-11.0/bin/wine" "$RUNTIME_BASE/steam/steam.exe" -applaunch "$appid"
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
