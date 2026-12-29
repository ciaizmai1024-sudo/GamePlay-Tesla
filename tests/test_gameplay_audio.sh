#!/bin/sh
set -eu
helper=$1
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
export XDG_RUNTIME_DIR=$work PATH="$work:$PATH"
cat > "$work/audioctl" <<'EOF'
#!/bin/sh
cd "$XDG_RUNTIME_DIR"
case "$*" in
    stream-dump)
        echo 'stream list:'
        read -r owner < owner
        if [ "$owner" = malformed ]; then echo 'stream: games';
        elif [ "$owner" != free ]; then
            printf 'stream: games\n owner: %s\n pcm: games\n' "$owner"
        fi ;;
    'stream gameplay enable games cabin') echo enable >> actions; echo gameplay > owner ;;
    'stream gameplay disable games') echo disable >> actions; echo free > owner ;;
    *) echo unexpected >> actions; exit 1 ;;
esac
echo ok
EOF
cat > "$work/pw-link" <<'EOF'
#!/bin/sh
cd "$XDG_RUNTIME_DIR"
read -r n < tick
if [ "$n" -lt "${LINK_TICKS:-2}" ]; then
    echo "${SINK}:playback_1"
    echo '  |<- alsa_playback.wine-preloader:output_1'
fi
EOF
cat > "$work/sleep" <<'EOF'
#!/bin/sh
cd "$XDG_RUNTIME_DIR"
read -r n < tick
if [ "$n" = 0 ] && [ "$TAKEOVER" = 1 ]; then echo native > owner; fi
echo $((n+1)) > tick
if [ "$n" = 4 ]; then kill -TERM "$PPID"; fi
EOF
chmod +x "$work/audioctl" "$work/pw-link" "$work/sleep"
check() {
    echo 0 > "$work/tick"
    echo "$1" > "$work/owner"
    : > "$work/actions"
    SINK=$2 TAKEOVER=$3 timeout 5 sh "$helper" "$$"
    [ "$(tr '\n' ' ' < "$work/actions")" = "$4" ] || { echo "unexpected actions for $*"; exit 1; }
}
check free games 0 'enable disable '
check native games 0 ''
check malformed games 0 ''
check free games 1 'enable '
check free mediaserver 0 ''
check gameplay games 0 'disable '

export GPT_AUDIO_REQUIRE_VIEW=1
export GP_TEST_PID=$$ GP_REAL_AWK=$(command -v awk)
cat > "$work/pgrep" <<'EOF'
#!/bin/sh
read -r n < "$XDG_RUNTIME_DIR/tick"
case "$VIEW:$n" in missing:*|restart:1) exit 1 ;; esac
printf '%s\n' "$GP_TEST_PID"
EOF
cat > "$work/readlink" <<'EOF'
#!/bin/sh
[ "$1" = "/proc/$GP_TEST_PID/exe" ] && echo /usr/tesla/UI/bin/QtCar
EOF
cat > "$work/awk" <<'EOF'
#!/bin/sh
if [ "${2:-}" = "/proc/$GP_TEST_PID/maps" ]; then exit 0; fi
exec "$GP_REAL_AWK" "$@"
EOF
chmod +x "$work/pgrep" "$work/readlink" "$work/awk"
VIEW=missing check free games 0 ''
VIEW=missing check gameplay games 0 'disable '
VIEW=restart LINK_TICKS=4 check free games 0 'enable disable enable disable '
