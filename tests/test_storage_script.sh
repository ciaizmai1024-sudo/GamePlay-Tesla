#!/usr/bin/env sh
set -eu
SCRIPT="$1"
TMP=$(mktemp -d /tmp/gpt_storage_test_XXXXXX)
trap 'rm -rf "$TMP"' EXIT

mkdir -p "$TMP/steamapps/common/DemoGame"
echo "data" > "$TMP/steamapps/common/DemoGame/file.bin"
cat > "$TMP/steamapps/appmanifest_4242.acf" <<'EOF'
"AppState"
{
	"appid"		"4242"
	"name"		"Demo Game"
	"installdir"	"DemoGame"
	"SizeOnDisk"	"10485760"
}
EOF
cat > "$TMP/steamapps/appmanifest_228980.acf" <<'EOF'
"AppState"
{
	"appid"		"228980"
	"name"		"Steamworks Common Redistributables"
	"installdir"	"Steamworks Shared"
	"SizeOnDisk"	"132120576"
}
EOF
cat > "$TMP/steamapps/appmanifest_999.acf" <<'EOF'
"AppState"
{
	"appid"		"999"
	"name"		"Traversal Test"
	"installdir"	"../escape"
	"SizeOnDisk"	"10"
}
EOF

export GPT_STEAM_LIBRARY="$TMP"
# 1. list
sh "$SCRIPT" list-tsv >"$TMP/list.tsv"
grep -Fxq "$(printf '4242\tDemo Game\t10485760\tDemoGame')" "$TMP/list.tsv"
# 2. refuse deleting redistributable 228980
if sh "$SCRIPT" delete 228980 --yes >/dev/null 2>&1; then
  echo "FAIL: should have refused deleting 228980" >&2; exit 1
fi
# 3. refuse path traversal installdir
if sh "$SCRIPT" delete 999 --yes >/dev/null 2>&1; then
  echo "FAIL: should have refused traversal installdir" >&2; exit 1
fi
# 4. require --yes
if sh "$SCRIPT" delete 4242 >/dev/null 2>&1; then
  echo "FAIL: should have required --yes" >&2; exit 1
fi
# 5. direct delete is deliberately disabled until save/Steam coordination is verified.
for flags in '--yes' '--yes --force'; do
  if sh "$SCRIPT" delete 4242 $flags >"$TMP/delete.log" 2>&1; then
    echo "FAIL: direct delete should be refused" >&2; exit 1
  fi
  grep -q 'direct game deletion is disabled' "$TMP/delete.log"
  [ "$(cat "$TMP/steamapps/common/DemoGame/file.bin")" = data ]
  [ -f "$TMP/steamapps/appmanifest_4242.acf" ]
  [ -f "$TMP/steamapps/appmanifest_228980.acf" ]
done
export GPT_GAMES_IMG="$TMP/nonexistent.img" GPT_GAMES_MNT="$TMP"
sh "$SCRIPT" status >"$TMP/status"
grep -q 'LIBRARY_FILESYSTEM' "$TMP/status"
grep -q 'BACKING_FILESYSTEM' "$TMP/status"
grep -q 'Sparse image capacity is not a guarantee' "$TMP/status"
echo "test_storage_script: ALL PASS"
