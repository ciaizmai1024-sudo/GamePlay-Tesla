#!/bin/sh
set -eu
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Exercise the real readiness guard with no vehicle, display or subprocess launch.
awk '/^case \$\{1:-\} in/{exit} {gsub("/proc/", "${work}/proc/"); print}' "$1" >"$work/functions"
. "$work/functions"
view=$work/view; base=$work/runtime
mkdir -p "$view" "$work/proc/10" "$base/bin" "$base/home"
printf '10 (QtCar) S 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 0 42\n' >"$work/proc/10/stat"
echo 'x /mnt/steam ext4 rw,relatime 0 0' >"$work/proc/mounts"
touch "$base/bin/gameplay-host"; chmod 755 "$base/bin/gameplay-host"
pgrep() { if [ "$1" = -x ]; then echo 10; else return 1; fi; }
read_value() {
    case "$1" in
        GUI_activeAppView) echo "$app" ;;
        VAPI_shiftState) echo "$gear"; return "$failed" ;;
        VAPI_vehicleSpeed) echo "$speed" ;;
        *) return 1 ;;
    esac
}
app='"GamePlay"'; gear='"P"'; speed='"0.000"'; failed=0
id=$(ui_id); [ "$id" = 10:42 ]
[ "$(view_state "$id")" = package-missing ]
for f in app.conf gameplay.png libGamePlayView.so; do echo ok >"$view/$f"; done
echo 'other' >"$work/proc/10/maps"
[ "$(view_state "$id")" = not-loaded ]
if ready "$id"; then exit 1; fi
echo "a b c d e $view/libGamePlayView.so" >"$work/proc/10/maps"
ready "$id"
if ready 10:41; then exit 1; fi
for gear in '"D"' '"R"' '"<invalid>"' ''; do if ready "$id"; then exit 1; fi; done
gear='"P"'; failed=1; if ready "$id"; then exit 1; fi
failed=0
for speed in '"0.01"' '"<invalid>"' ''; do if ready "$id"; then exit 1; fi; done
speed='"0"'; app='"AllPlay"'; if ready "$id"; then exit 1; fi
app='"GamePlay"'; ready "$id"
sleep() { command sleep 0.05; }
host_ready() { [ -s "$work/launched" ]; }
setsid() { echo "$*" >"$work/launched"; }
exec 9<"$work/functions"
activate "$id"
grep -q 'gameplay-host --idle ' "$work/launched"
activate "$id"
echo 'UI readiness tests passed'
