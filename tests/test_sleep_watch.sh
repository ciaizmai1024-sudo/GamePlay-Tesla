#!/bin/sh
set -eu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Exercise the production state machine without hardware, wall time or IPC.
awk '/^umask 077/{exit} {print}' "$1" >"$work/watch"
set -- 123 "$work/socket"
. "$work/watch"
GPT_RUNTIME_BASE=$work
src=$work/wineprefix/drive_c/users/tesla/AppData/Local/ItTakesTwo
mkdir -p "$src"
echo snapshot >"$src/SaveData.Nuts"
born=42; game=55; gear='"P"'; speed='"0.0"'; brake='"true"'; reply_mock='OK game_close_requested'
birth() { echo 42; }
pgrep() { echo 55; }
read_stock() {
    case "$1" in
        CD_displayState) echo "$display" ;;
        VAPI_driveRailOn) echo '"false"' ;;
        VAPI_parkBrakeApplied) echo "$brake" ;;
        VAPI_shiftState) echo "$gear" ;;
        VAPI_vehicleSpeed) echo "$speed" ;;
        *) exit 1 ;;
    esac
}
timeout() { cat >>"$work/messages"; echo "$reply_mock"; }
frames() {
    display=$1; count=$2
    while [ "$count" -gt 0 ]; do tick; count=$((count - 1)); done
}
reset
frames 0 20
frames 2 1; frames 6 20; frames 0 15; frames 3 1
frames 0 10; frames unknown 1; frames 0 20
frames 3 1; frames 4 1; frames 0 20
gear='"D"'; frames 2 1; frames 0 16; gear='"P"'
speed='"1.0"'; frames 2 1; frames 0 16; speed='"0"'
brake='"false"'; frames 2 1; frames 0 16; brake='"true"'
[ ! -e "$work/messages" ]
frames '"3"' 1; frames '"6"' 4; frames '"0"' 16; frames 0 30
[ "$(cat "$work/messages")" = 'sleep prepare 123' ]
cmp "$src/SaveData.Nuts" "$work/home/.gameplay-backup/SaveData.Nuts"
reply_mock='ERR game_window_not_ready'
frames 2 1; frames 0 50
[ "$(wc -l <"$work/messages")" -eq 4 ]
echo 'sleep watch passed'
