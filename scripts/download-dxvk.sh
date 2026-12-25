#!/usr/bin/env bash
# Download two official DXVK releases for side-by-side comparison (v2.7.1 & v3.2.1).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DXVK_DIR="$ROOT/runtime/dxvk"
mkdir -p "$DXVK_DIR"

VERSIONS=("v2.7.1" "v3.2.1")
MANIFEST="$DXVK_DIR/MANIFEST.txt"
: > "$MANIFEST"

for ver in "${VERSIONS[@]}"; do
    num="${ver#v}"
    tarball="$DXVK_DIR/dxvk-${num}.tar.gz"
    url="https://github.com/doitsujin/dxvk/releases/download/${ver}/dxvk-${num}.tar.gz"
    if [[ ! -f "$tarball" ]]; then
        echo "Downloading DXVK $ver from $url ..."
        curl -fL --retry 3 -o "$tarball" "$url"
    fi
    sha=$(sha256sum "$tarball" | awk '{print $1}')
    echo "${ver} | ${url} | sha256:${sha}" >> "$MANIFEST"
    outdir="$DXVK_DIR/dxvk-${num}"
    if [[ ! -d "$outdir" ]]; then
        tar -xzf "$tarball" -C "$DXVK_DIR"
    fi
    echo "Ready: $outdir (sha256: $sha)"
done

cat "$MANIFEST"
