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
"$SCRIPT" list-tsv | grep -q "^4242	Demo Game	10485760	DemoGame$"
# 2. refuse deleting redistributable 228980
if "$SCRIPT" delete 228980 --yes >/dev/null 2>&1; then
  echo "FAIL: should have refused deleting 228980" >&2; exit 1
fi
# 3. refuse path traversal installdir
if "$SCRIPT" delete 999 --yes >/dev/null 2>&1; then
  echo "FAIL: should have refused traversal installdir" >&2; exit 1
fi
# 4. require --yes
if "$SCRIPT" delete 4242 >/dev/null 2>&1; then
  echo "FAIL: should have required --yes" >&2; exit 1
fi
# 5. safe delete succeeds
"$SCRIPT" delete 4242 --yes >/dev/null
[ ! -e "$TMP/steamapps/common/DemoGame" ]
[ ! -e "$TMP/steamapps/appmanifest_4242.acf" ]
[ -f "$TMP/steamapps/appmanifest_228980.acf" ]
echo "test_storage_script: ALL PASS"
