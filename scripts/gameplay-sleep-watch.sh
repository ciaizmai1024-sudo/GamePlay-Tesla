#!/bin/sh
# Read-only display observer, not a suspend hook. Never delay vehicle sleep.
set -eu
pid=${1:-}
sock=${2:-}
case "$pid" in ''|0|*[!0-9]*) exit 2 ;; esac
[ -n "$sock" ] || exit 2
birth() {
    awk '$2=="(gpt-host-x11)" && $3!="Z" {print $22}' "/proc/$pid/stat" 2>/dev/null
}
read_stock() { timeout 1 /usr/local/bin/lv "$1" 1 2>/dev/null || return 1; }
parked_for_exit() {
    # Exit only; this is never permission to display a game or expand a view.
    rail=$(read_stock VAPI_driveRailOn) && [ "$rail" = '"false"' ] || return 1
    brake=$(read_stock VAPI_parkBrakeApplied) && [ "$brake" = '"true"' ] || return 1
    gear=$(read_stock VAPI_shiftState) || return 1
    case "$gear" in '"P"'|'"<invalid>"') ;; *) return 1 ;; esac
    speed=$(read_stock VAPI_vehicleSpeed) || return 1
    [ "$speed" = '"<invalid>"' ] || printf '%s\n' "$speed" | grep -qxE '"0(\.0+)?"'
}
backup_save() {
    # One bounded, verified snapshot; never change the live save or cloud files.
    base=${GPT_RUNTIME_BASE:-/mnt/steam/steam_verify}
    save=$base/wineprefix/drive_c/users/tesla/AppData/Local/ItTakesTwo/SaveData.Nuts
    dir=$base/home/.gameplay-backup
    [ -s "$save" ] && mkdir -p "$dir" || return 1
    tmp=$(mktemp "$dir/.save.XXXXXX") || return 1
    if cp "$save" "$tmp" && cmp -s "$save" "$tmp" && [ -s "$tmp" ] &&
       mv -f "$tmp" "$dir/SaveData.Nuts"; then return 0; fi
    rm -f "$tmp"
    return 1
}
reset() { armed=0; samples=0; attempts=0; }
tick() {
    state=$(read_stock CD_displayState) || { reset; return; }
    case "$state" in
        '"2"'|'"3"'|2|3) reset; armed=1; return ;;
        '"6"'|6) samples=0; return ;; # locked alone is not sleep
        '"0"'|0) ;;
        *) reset; return ;;
    esac
    [ "$armed" = 1 ] || return 0
    samples=$((samples + 1))
    [ "$samples" -ge 16 ] || return 0
    parked_for_exit || { reset; return; }
    backup_save || echo 'gameplay-sleep-watch: no verified save snapshot' >&2
    state=$(read_stock CD_displayState) || { reset; return; }
    case "$state" in '"0"'|0) ;; *) reset; return ;; esac
    [ "$(birth || :)" = "$born" ] && [ "$(pgrep -ix ItTakesTwo.exe || :)" = "$game" ] || exit 0
    reply=$(printf 'sleep prepare %s\n' "$pid" | timeout 2 socat -T1 - "UNIX-CONNECT:$sock" || :)
    echo "gameplay-sleep-watch: ${reply:-no reply}" >&2
    # A close request is not confirmation of exit or cloud sync. Never kill
    # Steam, a save dialog, or the session group on timeout.
    attempts=$((attempts + 1))
    case "$reply" in
        ERR\ game_window_not_ready) if [ "$attempts" -lt 3 ]; then samples=11; return; fi ;;
    esac
    reset
}

umask 077
born=$(birth) || exit 1
[ -n "$born" ] && [ -x /usr/local/bin/lv ] && command -v socat >/dev/null || exit 1
reset
game=$(pgrep -ix ItTakesTwo.exe || :)
case "$game" in ''|*[!0-9]*) exit 1 ;; esac
while [ "$(birth || :)" = "$born" ] && [ "$(pgrep -ix ItTakesTwo.exe || :)" = "$game" ]; do
    tick
    sleep 1
done
