#!/bin/sh
# Run from an authorized Bluetooth management session, never from Wine.
# BlueZ can establish the radio link and HID profile in one ConnectProfile
# request. Never scan, pair, change trust or disconnect other devices.
set -eu
export LC_ALL=C
hid=00001124-0000-1000-8000-00805f9b34fb

has_pad() {
    # The separate Consumer Control interface is not the joystick.
    for js in /sys/class/input/js[0-9]*; do
        [ -r "$js/device/uniq" ] || continue
        if grep -iqxF "$1" "$js/device/uniq"; then return 0; fi
    done
    return 1
}

pad_state() {
    info=$(timeout 3 bluetoothctl info "$1" 2>/dev/null) || return 1
    printf '%s\n' "$info" | awk -v hid="$hid" '
        $1=="Name:" && NF==3 && $2=="GameSir-Nova" && $3=="Lite" {name=1}
        $1=="Icon:" && $2=="input-gaming" {game=1}
        $1=="Paired:" && $2=="yes" {paired=1}
        $1=="Trusted:" && $2=="yes" {trusted=1}
        $1=="Blocked:" && $2=="no" {allowed=1}
        $1=="Connected:" {connected=$2}
        $1=="RSSI:" {visible=1}
        $1=="UUID:" && index($0,hid) {profile=1}
        END {
            if (!(name && game && paired && trusted && allowed && profile)) exit 1
            if (connected=="yes") print "connected"
            else if (connected=="no") print visible ? "visible" : "offline"
            else exit 1
        }'
}

repair() {
    path=/org/bluez/hci0/dev_$(printf '%s' "$1" | tr : _)
    # A simultaneous remote reconnect may cause BlueZ to return an error
    # even though HID came up. Verify the actual joystick, not the reply.
    timeout 9 gdbus call --system --dest org.bluez --object-path "$path" \
        --method org.bluez.Device1.ConnectProfile "$hid" >/dev/null 2>&1 || :
    sleep 2
    has_pad "$1"
}

find_pad() {
    timeout 3 bluetoothctl devices | awk '
        NF==4 && $3=="GameSir-Nova" && $4=="Lite" && length($2)==17 &&
        $2 ~ /^[0-9A-Fa-f:]+$/ { address=$2; count++ }
        END { if (count==1) print address }'
}

case ${1:-} in
    --once) host= ;;
    --watch)
        host=${2:-}
        case $host in ''|*[!0-9]*) exit 2 ;; esac
        grep -qx gameplay-host "/proc/$host/comm" || exit 1 ;;
    *) echo "Usage: $0 --once | --watch GAMEPLAY_HOST_PID" >&2; exit 2 ;;
esac
pad=$(find_pad)
[ -n "$pad" ] || { echo 'Expected one known GameSir-Nova Lite' >&2; exit 1; }
if [ -z "$host" ]; then
    if ! has_pad "$pad"; then
        pad_state "$pad" >/dev/null || exit 1
        repair "$pad" || exit 1
    fi
    exit 0
fi
# Stop with this host, even if the numeric PID is eventually reused.
start=$(awk '{print $22}' "/proc/$host/stat")
exec 9<"$0"
flock -n 9 || exit 1
cooldown=0
last_state=
while [ -r "/proc/$host/stat" ] && awk -v start="$start" \
    '$2=="(gameplay-host)" && $3!="Z" && $22==start {found=1} END {exit !found}' "/proc/$host/stat"; do
    if has_pad "$pad"; then
        cooldown=0
        last_state=
    elif state=$(pad_state "$pad"); then
        # A discovery report or a new radio link overrides the offline backoff.
        if [ "$state" != offline ] && [ "$state" != "$last_state" ]; then cooldown=0; fi
        last_state=$state
        if [ "$cooldown" -gt 0 ]; then
            cooldown=$((cooldown - 1))
        elif repair "$pad"; then
            echo "GameSir HID restored (was $state)"
            cooldown=0
            last_state=
        elif [ "$state" = offline ]; then
            cooldown=8
        else
            cooldown=1
        fi
    fi
    sleep 2
done
