#!/bin/sh
# A per-Steam-session route guard, run as the same user as Wine.
# PipeWire's games sink alone is silent until audiod grants a cabin route.
set -eu
case ${1:-} in ''|0|*[!0-9]*) exit 2 ;; esac
steam_pid=$1
export PIPEWIRE_RUNTIME_DIR=/var/run/pipewire
exec 9>"${XDG_RUNTIME_DIR:?}/gameplay-audio.lock"
flock -w 3 9 || exit 1

route_state() {
    dump=$(timeout 2 audioctl stream-dump) || return 1
    printf '%s\n' "$dump" | awk '
        /^stream list:/ { list=1 }
        /^stream:/ { name=$2; owner=""; if (name=="games") named=1; next }
        $1=="owner:" { owner=$2 }
        $1=="pcm:" && (name=="games" || $2=="games") {
            if (name=="games" && $2=="games" && owner=="gameplay") owned=1
            else busy=1
        }
        /^ok$/ { ok=1 }
        END { if (!list || !ok || (named && !owned && !busy)) exit 1
              print busy ? "busy" : (owned ? "owned" : "free") }'
}

release() {
    state=$(route_state) || return 1
    [ "$state" = owned ] || return 0
    timeout 2 audioctl stream gameplay disable games >/dev/null || return 1
    echo 'GamePlay: released games cabin' >&2
}
trap 'release || :' EXIT
trap 'exit 0' HUP INT TERM

view_registered() {
    [ "${GPT_AUDIO_REQUIRE_VIEW:-0}" = 1 ] || return 0
    ui=$(pgrep -x QtCar) || return 1
    case "$ui" in ''|*[!0-9]*) return 1 ;; esac
    [ "$(readlink "/proc/$ui/exe")" = /usr/tesla/UI/bin/QtCar ] &&
        awk '$6=="/usr/tesla/UI/apps/GamePlayView/libGamePlayView.so" && NF==6 {loaded=1} END {exit !loaded}' "/proc/$ui/maps"
}

# Watch the actual playback links, not the always-running Steam UI. Never
# take over a native arcade route or repeatedly fight a source change.
active=0
idle=0
while kill -0 "$steam_pid" 2>/dev/null; do
    # A surviving Wine process cannot own cabin audio while the car display
    # has restarted or has not loaded GamePlay. Retry once the view returns.
    if ! view_registered; then
        if release; then active=0; fi
        idle=0
        sleep 2
        continue
    fi
    if links=$(timeout 2 pw-link -il); then
        if printf '%s\n' "$links" | awk '
            /^[^[:space:]]/ { game=($1 ~ /^games:playback_[12]$/) }
            game && /[|]<- alsa_playback[.]wine(-preloader)?[^:]*:output_/ { seen=1 }
            END { exit !seen }'; then
            idle=0
            if [ "$active" = 0 ]; then
                case $(route_state || :) in
                    free)
                        if timeout 2 audioctl stream gameplay enable games cabin | grep -qx ok; then
                            echo 'GamePlay: requested games cabin' >&2
                            active=1
                        fi ;;
                    owned) active=1 ;;
                esac
            fi
        else
            idle=$((idle + 1))
            if [ "$idle" -eq 2 ]; then
                if release; then active=0; else idle=1; fi
            fi
        fi
    fi
    sleep 2
done
