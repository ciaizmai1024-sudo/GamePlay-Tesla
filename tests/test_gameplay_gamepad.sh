#!/bin/sh
set -eu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export PATH="$work:$PATH" TRACE="$work/trace"
cat > "$work/bluetoothctl" <<'EOF'
#!/bin/sh
case $1 in
    devices) echo 'Device 02:00:00:00:00:01 GameSir-Nova Lite' ;;
    info)
        echo 'Name: GameSir-Nova Lite'
        echo 'Icon: input-gaming'
        echo "Paired: $PAIRED"
        echo "Trusted: $TRUSTED"
        echo "Blocked: $BLOCKED"
        echo "Connected: $CONNECTED"
        echo 'UUID: Human Interface Device (00001124-0000-1000-8000-00805f9b34fb)'
        if [ "$VISIBLE" = yes ]; then echo 'RSSI: -43'; fi ;;
    *) exit 1 ;;
esac
EOF
printf '%s\n' '#!/bin/sh' 'echo "$*" >> "$TRACE"' > "$work/gdbus"
printf '%s\n' '#!/bin/sh' 'exit 0' > "$work/sleep"
chmod +x "$work/bluetoothctl" "$work/gdbus" "$work/sleep"
script=$1
check() {
    : > "$TRACE"
    # Without a real joystick, even a successful D-Bus reply must not pass.
    if CONNECTED=$1 VISIBLE=$2 PAIRED=$3 TRUSTED=$4 BLOCKED=$5 sh "$script" --once; then exit 1; fi
    if [ "$6" = connect ]; then
        grep -qF 'dev_02_00_00_00_00_01 --method org.bluez.Device1.ConnectProfile 00001124-0000-1000-8000-00805f9b34fb' "$TRACE"
    else
        test ! -s "$TRACE"
    fi
}
check no yes yes yes no connect
check no no yes yes no connect
check yes no yes yes no connect
check no yes no yes no skip
check no yes yes no no skip
check no yes yes yes yes skip
