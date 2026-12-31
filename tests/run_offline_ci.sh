#!/usr/bin/env bash
# Portable-only checks; no target-system components, hardware, mount, root or deployment.
set -euo pipefail
cd "$(dirname "$0")/.."
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
flags=(-Wall -Wextra -Wpedantic -Werror -g)
case "${1:-normal}" in
  normal) ;;
  sanitizers) flags+=(-fsanitize=address,undefined -fno-omit-frame-pointer -fno-pie -no-pie);;
  *) echo "invalid test mode" >&2; exit 2;;
esac
"${CC:-gcc}" -std=gnu11 "${flags[@]}" tests/test_steam_acf.c -o "$work/acf"
"${CC:-gcc}" -std=gnu11 "${flags[@]}" tests/test_steam_overlay.c -o "$work/overlay"
"${CXX:-g++}" -std=c++17 "${flags[@]}" tests/test_gameplay_layout.cpp -o "$work/layout"
"${CXX:-g++}" -std=c++17 "${flags[@]}" tests/test_gameplay_park.cpp -o "$work/park"
"$work/acf"
"$work/overlay"
"$work/layout"
"$work/park"
for script in scripts/gameplay-storage.sh scripts/gameplay-uninstall.sh; do sh -n "$script"; done
sh -n scripts/gameplay-sleep-watch.sh
sh tests/test_sleep_watch.sh "$PWD/scripts/gameplay-sleep-watch.sh"
sh tests/test_storage_script.sh "$PWD/scripts/gameplay-storage.sh"
if sh scripts/gameplay-uninstall.sh --purge-disk >"$work/purge.log" 2>&1; then
  echo "FAIL: purge must be refused" >&2; exit 1
fi
grep -q 'automatic disk purge is disabled' "$work/purge.log"
if sh scripts/gameplay-uninstall.sh >"$work/uninstall.log" 2>&1; then
  echo "FAIL: automatic uninstall must be refused" >&2; exit 1
fi
grep -q 'automatic uninstall is disabled' "$work/uninstall.log"
python3 tests/test_summarize_fps.py
python3 tests/test_desktop_controller_check.py
echo "Portable offline checks passed"
