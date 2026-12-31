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
AUDIO_GAME="${GPT_AUDIO_GAME:-auto}"
SILENT="0"

while [ $# -gt 0 ]; do
  case "$1" in
    --mode) MODE="$2"; shift 2 ;;
    --preset) PRESET="$2"; shift 2 ;;
    --sharp) SHARP="$2"; shift 2 ;;
    --park-confirmed) PARK_OK="1"; shift ;;
    --audio-game) AUDIO_GAME="1"; shift ;;
    --mute) AUDIO_GAME="0"; shift ;;
    --silent) SILENT="1"; shift ;;
    -h|--help)
      echo "Usage: $0 [--mode side|full] [--preset 600p|640p|540p|576p] [--sharp 0..20] [--park-confirmed] [--audio-game|--mute] [--silent]"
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
  # Side-panel default container (1180x972 below 48px toolbar).
  # Omit -b so SDL2 keeps SDL_WINDOW_RESIZABLE when reparented inside GamePlayView,
  # allowing clean Vulkan swapchain resize on both Side -> Full and Full -> Side.
  GS_FLAGS="-w 1180 -h 972 -W 1180 -H 972 -r 60 --force-composition"
fi

ALSA_CFG="$BASE/alsa_null3.conf"
PW_DIR="/nonexistent"
if [ "$AUDIO_GAME" = auto ] && [ -f "$BASE/game-audio.enabled" ]; then AUDIO_GAME=1; fi
if [ "$AUDIO_GAME" = 1 ]; then
  if [ -S /var/run/pipewire/pipewire-0 ] && [ -r /var/lib/alsa/asound-game.conf ] &&
     [ -r "$BASE/alsa_null3.conf" ]; then
    # Keep Wine's plughw probes silent and use the vehicle's PipeWire PCM.
    # Never change the global default or mixer volume.
    ALSA_CFG="$LOG_DIR/alsa-games.conf"
    printf '<%s>\n</var/lib/alsa/asound-game.conf>\n' "$BASE/alsa_null3.conf" > "$ALSA_CFG"
    PW_DIR="/var/run/pipewire"
  else
    echo 'Game audio unavailable; keeping null output' >&2
  fi
fi

# Leave Steam's overlay and Friends UI available for in-game invitations.
# Legacy benchmark sessions can still opt out without editing Steam settings.
STEAM_ARGS="-nocrashdialog -nocrashmonitor -cef-disable-gpu -cef-disable-sandbox -noverifyfiles -nobootstrapupdate -skipinitialbootstrap -language schinese"
OVERLAY_OVERRIDE=""
if [ "${GPT_STEAM_OVERLAY:-1}" = 0 ]; then
  STEAM_ARGS="$STEAM_ARGS -no-friendsui"
  OVERLAY_OVERRIDE=";gameoverlayrenderer64=d"
fi
if [ "$SILENT" = "1" ]; then
  STEAM_ARGS="-silent $STEAM_ARGS"
else
  # Default to Game Library after login (unauthenticated users still see Login UI first;
  # avoids Store tab timing out on cellular networks where store.steampowered.com is blocked).
  STEAM_ARGS="$STEAM_ARGS steam://open/games"
fi
PROXY_URL="${GPT_STEAM_PROXY:-${ALL_PROXY:-${HTTPS_PROXY:-}}}"

INNER="$LOG_DIR/inner_steam_session.sh"
cat > "$INNER" <<EOI
#!/bin/sh
export WINEPREFIX="$BASE/wineprefix"
export WINEARCH=win64
export WINEDEBUG="-all,+err"
export ALSA_CONFIG_PATH="$ALSA_CFG"
export AUDIODEV=default
export WINEDLLOVERRIDES="d3d11=n,b;dxgi=n,b;d3d9=n,b;mscoree,mshtml=;winepulse.drv=d;winegstreamer=d;winedmo=d;mfmp4srcsnk=d$OVERLAY_OVERRIDE"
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
# GamePlay owns its game route independently of other media applications.
if [ "$PW_DIR" = /var/run/pipewire ]; then
  # One car playback cycle is 2048 frames. Wine can request only 4 x 480
  # frames. Reserve at least two cycles for 48 kHz stereo float playback,
  # leaving the system quantum and any larger negotiated buffer untouched.
  if [ -z "\${PIPEWIRE_ALSA:-}" ]; then
    export PIPEWIRE_ALSA='{ alsa.buffer-bytes = { min = 32768 } }'
  fi
  export PIPEWIRE_NODE=games
else
  unset PIPEWIRE_NODE
fi
if [ -n "$PROXY_URL" ]; then
  export HTTP_PROXY="$PROXY_URL" HTTPS_PROXY="$PROXY_URL" ALL_PROXY="$PROXY_URL"
  export http_proxy="$PROXY_URL" https_proxy="$PROXY_URL" all_proxy="$PROXY_URL"
fi
mkdir -p "\$DXVK_LOG_PATH"
if ! pgrep -f "steam.exe" >/dev/null 2>&1; then
  "$BASE/wine-11.0/bin/wineserver" -k 2>/dev/null || true
fi

# Pre-satisfy Steamworks CommonRedist HasRunKey checks in Wine registry.
# On pure 64-bit kernels (CONFIG_IA32_EMULATION=n) without Windows SteamService SCM,
# running 32-bit VC_redist.x86.exe / DXSETUP.exe via runasadmin.vdf fails with "Invalid Handle",
# whereas Wine 11.0 + DXVK 3.2.1 already provide 64-bit VC++ runtime and DirectX 9/10/11.
REDIST_REG="$LOG_DIR/common_redist.reg"
cat > "\$REDIST_REG" <<'EOR'
Windows Registry Editor Version 5.00

[HKEY_CURRENT_USER\Software\Wine\WineDbg]
"ShowCrashDialog"=dword:00000000

[HKEY_LOCAL_MACHINE\Software\Microsoft\Windows NT\CurrentVersion\AeDebug]
"Auto"="1"
"Debugger"="false"

[HKEY_LOCAL_MACHINE\Software\Valve\Steam\Apps\CommonRedist\DirectX\Jun2010]
"dxsetup"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Wow6432Node\Valve\Steam\Apps\CommonRedist\DirectX\Jun2010]
"dxsetup"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Valve\Steam\Apps\CommonRedist\vcredist\2015]
"x64"=dword:00000001
"x86"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Valve\Steam\Apps\CommonRedist\vcredist\2017]
"x64"=dword:00000001
"x86"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Valve\Steam\Apps\CommonRedist\vcredist\2019]
"x64"=dword:00000001
"x86"=dword:00000001
"x64 14.28.29334.0"=dword:00000001
"x86 14.28.29334.0"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Wow6432Node\Valve\Steam\Apps\CommonRedist\vcredist\2019]
"x64"=dword:00000001
"x86"=dword:00000001
"x64 14.28.29334.0"=dword:00000001
"x86 14.28.29334.0"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Valve\Steam\Apps\CommonRedist\vcredist\2022]
"x64"=dword:00000001
"x86"=dword:00000001
"x64 14.38.33135.0"=dword:00000001
"x86 14.38.33135.0"=dword:00000001
"x64 14.52.37025.0"=dword:00000001
"x86 14.52.37025.0"=dword:00000001

[HKEY_LOCAL_MACHINE\Software\Wow6432Node\Valve\Steam\Apps\CommonRedist\vcredist\2022]
"x64"=dword:00000001
"x86"=dword:00000001
"x64 14.38.33135.0"=dword:00000001
"x86 14.38.33135.0"=dword:00000001
"x64 14.52.37025.0"=dword:00000001
"x86 14.52.37025.0"=dword:00000001
EOR
"$BASE/wine-11.0/bin/wine" regedit /S "\$REDIST_REG" >/dev/null 2>&1 || true
rm -f "$BASE/steam/steamapps/common/Steamworks Shared/runasadmin.vdf" 2>/dev/null || true

if [ "\${PIPEWIRE_NODE:-}" = games ]; then
  # Without the QtCar view, playing into the cabin would be audio-only.
  if [ -x /usr/tesla/UI/bin/QtCar ]; then export GPT_AUDIO_REQUIRE_VIEW=1; fi
  # exec below keeps this PID for the lifetime of the Steam client.
  /bin/sh "$BASE/bin/gameplay-audio.sh" "\$\$" </dev/null &
fi
exec "$BASE/wine-11.0/bin/wine" "$BASE/steam/steam.exe" $STEAM_ARGS
EOI
chmod 755 "$INNER"

# Use -T with a regular file so a disabled HUD never blocks the stats writer.
set -- $GS_FLAGS
STATS="$LOG_DIR/gamescope.stats"
if STATS_NEW=$(mktemp "$LOG_DIR/.gamescope-stats.XXXXXX"); then
  if chmod 644 "$STATS_NEW" &&
     { [ "$(id -u)" -ne 0 ] || chown tesla:tesla "$STATS_NEW"; } &&
     mv -f "$STATS_NEW" "$STATS"; then
    set -- "$@" -T "$STATS"
  else
    rm -f "$STATS_NEW"
    echo 'Gamescope FPS statistics unavailable' >&2
  fi
fi

if [ "$(id -u)" -eq 0 ]; then
  exec /mnt/steam/runtime/bin/run_as_tesla env \
    DISPLAY=:0.0 HOME="$BASE/home" USER=tesla LOGNAME=tesla \
    XDG_RUNTIME_DIR="$XDG_DIR" XDG_CACHE_HOME="$BASE/cache" \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
    /usr/bin/gamescope "$@" -- "$INNER"
else
  exec env \
    DISPLAY=:0.0 HOME="$BASE/home" USER=tesla LOGNAME=tesla \
    XDG_RUNTIME_DIR="$XDG_DIR" XDG_CACHE_HOME="$BASE/cache" \
    DBUS_SESSION_BUS_ADDRESS=unix:path=/nonexistent \
    /usr/bin/gamescope "$@" -- "$INNER"
fi
