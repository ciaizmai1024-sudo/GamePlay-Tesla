#!/usr/bin/env sh
# Unified gamescope :1 session launcher for GamePlay-Tesla.
# Starts Windows x64 Steam (login / library UI visible by default) + Wine 11.0 + DXVK 3.2.1 + RADV
# inside ONE gamescope :1 session so Steam, explorer.exe, and launched games never hit
# cross-display BadWindow (0x1200003), VK_SUBOPTIMAL_KHR, or lock_display_devices errors.
set -eu

MODE="side"          # side | full
PARK_OK="0"
PRESET="600p"        # 600p | 640p | 540p | 576p (fullscreen FSR 1.0 preset)
SHARP="6"
AUDIO_GAME="0"
SILENT="0"

while [ $# -gt 0 ]; do
  case "$1" in
    --mode) MODE="$2"; shift 2 ;;
    --preset) PRESET="$2"; shift 2 ;;
    --sharp) SHARP="$2"; shift 2 ;;
    --park-confirmed) PARK_OK="1"; shift ;;
    --audio-game) AUDIO_GAME="1"; shift ;;
    --silent) SILENT="1"; shift ;;
    -h|--help)
      echo "Usage: $0 [--mode side|full] [--preset 600p|640p|540p|576p] [--sharp 0..20] [--park-confirmed] [--audio-game] [--silent]"
      exit 0
      ;;
    *) echo "Unknown arg: $1" >&2; exit 2 ;;
  esac
done

BASE="${GPT_RUNTIME_BASE:-/mnt/steam/steam_verify}"
LOG_DIR="$BASE/logs/session"
XDG_DIR="/tmp/gpt_gs_xdg"
mkdir -p "$LOG_DIR" "$XDG_DIR"
chown tesla:tesla "$LOG_DIR" "$XDG_DIR" 2>/dev/null || true
chmod 700 "$XDG_DIR"

if [ "$MODE" = "full" ]; then
  if [ "$PARK_OK" != "1" ]; then
    echo "SAFETY STOP: Fullscreen mode requires --park-confirmed (P gear)." >&2
    exit 2
  fi
  case "$PRESET" in
    600p) IW=960;  IH=600; OW=1920; OH=1200 ;;
    640p) IW=1024; IH=640; OW=1920; OH=1200 ;;
    540p) IW=960;  IH=540; OW=1920; OH=1080 ;;
    576p) IW=1024; IH=576; OW=1920; OH=1080 ;;
    *) echo "Invalid preset: $PRESET" >&2; exit 2 ;;
  esac
  GS_FLAGS="-w $IW -h $IH -W $OW -H $OH -r 60 -U --fsr-sharpness $SHARP -f --force-composition"
else
  # Side-panel default container (1180x972 below 48px toolbar)
  GS_FLAGS="-w 1180 -h 972 -W 1180 -H 972 -r 60 -b --force-composition"
fi

if [ "$AUDIO_GAME" = "1" ] && [ -f /usr/share/alsa-tesla/alsa.game.conf ]; then
  ALSA_CFG="/usr/share/alsa-tesla/alsa.game.conf"
  PW_DIR="/var/run/pipewire"
else
  ALSA_CFG="$BASE/alsa_null3.conf"
  PW_DIR="/nonexistent"
fi

STEAM_ARGS="-nocrashdialog -nocrashmonitor -no-friendsui -cef-disable-gpu -cef-disable-sandbox -noverifyfiles -nobootstrapupdate -skipinitialbootstrap -language schinese"
[ "$SILENT" = "1" ] && STEAM_ARGS="-silent $STEAM_ARGS"

INNER="$LOG_DIR/inner_steam_session.sh"
cat > "$INNER" <<EOI
#!/bin/sh
export WINEPREFIX="$BASE/wineprefix"
export WINEARCH=win64
export WINEDEBUG="-all,+err"
export ALSA_CONFIG_PATH="$ALSA_CFG"
export AUDIODEV=default
export WINEDLLOVERRIDES="d3d11=n,b;dxgi=n,b;d3d9=n,b;mscoree,mshtml=;winepulse.drv=d;winegstreamer=d;winedmo=d;mfmp4srcsnk=d;gameoverlayrenderer64=d"
export DXVK_LOG_PATH="$BASE/logs/dxvk_session"
export DXVK_FRAME_RATE=60
export MESA_VK_WSI_PRESENT_MODE=fifo
export VK_ICD_FILENAMES=/usr/share/vulkan/icd.d/radeon_icd.x86_64.json
export MESA_SHADER_CACHE_DIR="$BASE/cache/mesa"
export MESA_SHADER_CACHE_MAX_SIZE=2G
export PATH="$BASE/wine-11.0/bin:\$PATH"
export DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent
export DBUS_SYSTEM_BUS_ADDRESS=unix:path=/nonexistent
export PIPEWIRE_RUNTIME_DIR="$PW_DIR"
mkdir -p "\$DXVK_LOG_PATH"
exec "$BASE/wine-11.0/bin/wine" "$BASE/steam/steam.exe" $STEAM_ARGS
EOI
chmod 755 "$INNER"

if [ "$(id -u)" -eq 0 ]; then
  exec /mnt/steam/runtime/bin/run_as_tesla env \
    DISPLAY=:0.0 HOME="$BASE/home" USER=tesla LOGNAME=tesla \
    XDG_RUNTIME_DIR="$XDG_DIR" XDG_CACHE_HOME="$BASE/cache" \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
    /usr/bin/gamescope $GS_FLAGS -- "$INNER"
else
  exec env \
    DISPLAY=:0.0 HOME="$BASE/home" USER=tesla LOGNAME=tesla \
    XDG_RUNTIME_DIR="$XDG_DIR" XDG_CACHE_HOME="$BASE/cache" \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
    /usr/bin/gamescope $GS_FLAGS -- "$INNER"
fi
