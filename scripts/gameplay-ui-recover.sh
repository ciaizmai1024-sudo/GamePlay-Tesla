#!/bin/sh
# GamePlay's own session lifecycle. Never load code into, restart, or modify QtCar.
set -eu
base=/mnt/steam/steam_verify
view=/usr/tesla/UI/apps/GamePlayView
sock=/tmp/gameplay-tesla.sock
read_value() { timeout 1 /usr/local/bin/lv "$1" 1 2>/dev/null; }
ui_id() {
    pid=$(pgrep -x QtCar) || return 1
    case "$pid" in ''|*[!0-9]*) return 1 ;; esac
    awk '$2=="(QtCar)" && $3!="Z" {print $1 ":" $22; ok=1} END {exit !ok}' "/proc/$pid/stat" 2>/dev/null
}
view_state() {
    [ -n "$1" ] || { echo ui-unavailable; return; }
    for f in app.conf gameplay.png libGamePlayView.so; do
        [ -s "$view/$f" ] || { echo package-missing; return; }
    done
    # A mapped view is evidence of loading, NOT evidence of Dock pinning.
    awk -v path="$view/libGamePlayView.so" '
        NF==6 && $6==path {loaded=1}
        END {if (NR) print loaded ? "loaded" : "not-loaded"; else exit 1}' \
        "/proc/${1%%:*}/maps" 2>/dev/null || echo unknown
}
foreground() {
    app=$(read_value GUI_activeAppView) && [ "$app" = '"GamePlay"' ] &&
    gear=$(read_value VAPI_shiftState) && [ "$gear" = '"P"' ] &&
    speed=$(read_value VAPI_vehicleSpeed) &&
    printf '%s\n' "$speed" | grep -qxE '"0(\.0+)?"'
}
host_ready() {
    [ -S "$sock" ] || return 1
    reply=$(printf 'status\n' | timeout 2 socat -T1 - "UNIX-CONNECT:$sock" 2>/dev/null) || return 1
    case "$reply" in 'mode=side tab='*|'mode=full tab='*) return 0 ;; *) return 1 ;; esac
}
slot_free() {
    if pgrep -ix 'gameplay-host|gpt-host-x11|gamescope|steam[.]exe|ItTakesTwo[.]exe' >/dev/null; then
        return 1
    else
        [ "$?" -eq 1 ]
    fi
}
ready() {
    [ -n "$1" ] && [ "$(view_state "$1")" = loaded ] && foreground &&
    [ "$(ui_id || :)" = "$1" ] && grep -q ' /mnt/steam ext4 rw,' /proc/mounts &&
    [ -x "$base/bin/gameplay-host" ] && [ -w "$base/home" ]
}
status() {
    identity=$(ui_id || :)
    state=$(view_state "$identity")
    if host_ready; then host=ready; elif slot_free; then host=absent; else host=busy; fi
    allowed=no
    if ready "$identity"; then allowed=yes; fi
    printf 'view=%s dock=unverified host=%s eligible=%s\n' "$state" "$host" "$allowed"
}
activate() {
    ready "$1" || return 1
    if host_ready; then echo 'GamePlay host already running'; return 0; fi
    slot_free || { echo 'Existing session left untouched' >&2; return 1; }
    sleep 1
    ready "$1" && slot_free || return 1
    # Drop the monitor lock before exec. No session script runs until the user taps Steam.
    setsid env DISPLAY=:0.0 HOME="$base/home" GPT_RUNTIME_BASE="$base" \
        "$base/bin/gameplay-host" --idle --steamapps "$base/steam/steamapps" \
        --storage-script "$base/bin/gameplay-storage.sh" --session-script "$base/bin/gameplay-session.sh" \
        --sock "$sock" </dev/null >>"$base/home/gameplay-idle.log" 2>&1 9>&- &
    for attempt in 1 2 3 4 5; do
        sleep 1
        if host_ready; then echo 'GamePlay waiting page ready'; return 0; fi
    done
    echo 'Waiting page not confirmed; no automatic retry on this visit' >&2
    return 1
}
case ${1:-} in
    --status) status; exit 0 ;;
    --once|--watch) ;;
    *) echo "Usage: $0 --status | --once | --watch" >&2; exit 2 ;;
esac
[ "$(id -un)" = tesla ] || { echo 'Run as the unprivileged GamePlay session user (tesla)' >&2; exit 1; }
umask 077
exec 9<"$0"
flock -n 9 || { echo 'GamePlay recovery already active' >&2; exit 1; }
if [ "$1" = --once ]; then
    activate "$(ui_id || :)" || { status; exit 1; }
    exit 0
fi
# One attempt per foreground visit or new UI instance. Do not undo a manual
# close, start on boot, or loop if the session cannot be opened.
visited=
while :; do
    current=$(ui_id || :)
    if active=$(read_value GUI_activeAppView) && [ -n "$active" ] && [ "$active" != '"<invalid>"' ]; then
        if [ "$active" != '"GamePlay"' ]; then
            visited=
        elif [ "$current" != "$visited" ] && ready "$current"; then
            visited=$current
            activate "$current" || status
        fi
    fi
    sleep 4
done
