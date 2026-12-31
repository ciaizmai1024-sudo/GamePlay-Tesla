#!/bin/sh
# Stage a self-contained bundle for a platform-managed installation. Never write
# to the factory application tree or change vehicle startup/security settings.
set -eu
src=${1:-$(cd "$(dirname "$0")/.." && pwd -P)}
base=/mnt/steam/steam_verify
if [ "${GPT_REGISTER:-0}" != 0 ] || [ "${GPT_INIT_DISK_GB:-0}" != 0 ]; then
    echo 'Registration and disk initialization are not installation actions.' >&2
    exit 2
fi
[ "$(uname -m)" = x86_64 ] && grep -q ' /mnt/steam ext4 rw,' /proc/mounts || {
    echo 'Expected the mounted x86_64 GamePlay runtime' >&2; exit 1;
}
[ -d "$base" ] && [ ! -L "$base" ] && [ -w "$base" ] || exit 1
for dir in bin apps apps/GamePlayView; do
    [ ! -L "$base/$dir" ] || exit 1
done
scripts='gameplay-storage.sh gameplay-session.sh gameplay-audio.sh gameplay-sleep-watch.sh gameplay-ui-recover.sh gameplay-uninstall.sh gameplay-gamepad.sh'
for f in bin/gameplay-host apps/GamePlayView/libGamePlayView.so apps/GamePlayView/app.conf apps/GamePlayView/gameplay.png; do
    [ -s "$src/$f" ] || { echo "Missing $f" >&2; exit 1; }
done
for f in $scripts; do
    [ -s "$src/scripts/$f" ] && sh -n "$src/scripts/$f" || exit 1
done
if pgrep -ix 'gameplay-host|gpt-host-x11|steam[.]exe|gamescope' >/dev/null; then
    echo 'Exit the active session and finish cloud sync before updating.' >&2; exit 1
else
    [ "$?" -eq 1 ] || exit 1
fi
umask 022
mkdir -p "$base/bin" "$base/apps/GamePlayView"
stage=$(mktemp -d "$base/.install.XXXXXX")
trap 'rm -rf "$stage"' EXIT
install_file() {
    cp "$src/$1" "$stage/next"
    chmod "$3" "$stage/next"
    cmp -s "$src/$1" "$stage/next"
    mv -fT "$stage/next" "$base/$2"
}
for f in app.conf gameplay.png libGamePlayView.so; do
    install_file "apps/GamePlayView/$f" "apps/GamePlayView/$f" 644
done
for f in $scripts; do install_file "scripts/$f" "bin/$f" 755; done
install_file bin/gameplay-host bin/gameplay-host 755
echo "Runtime installed. View package staged at $base/apps/GamePlayView."
echo 'Dock registration requires a supported platform app manager; no registration or autostart attempted.'
