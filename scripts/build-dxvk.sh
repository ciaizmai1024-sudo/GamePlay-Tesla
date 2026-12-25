#!/usr/bin/env bash
# Build DXVK from official GitHub source inside isolated Docker container.
set -euo pipefail
VER="${1:-v2.7.1}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$ROOT/runtime/dxvk/src"
OUT="$ROOT/runtime/dxvk/built-${VER#v}"
IMAGE="local/gameplay-tesla-winebuild:24.04"

mkdir -p "$WORK" "$OUT"
if [[ ! -d "$WORK/dxvk-${VER#v}" ]]; then
    git clone --depth 1 --branch "$VER" --recurse-submodules https://github.com/doitsujin/dxvk.git "$WORK/dxvk-${VER#v}"
fi
docker build --network=host -t "$IMAGE" -f "$ROOT/packaging/Dockerfile.winebuild" "$ROOT/packaging"
docker run --rm --user "$(id -u):$(id -g)" \
    -v "$ROOT:$ROOT" -w "$WORK/dxvk-${VER#v}" "$IMAGE" \
    bash -euo pipefail -c "
        meson setup --cross-file build-win64.txt --buildtype release --prefix '$OUT' build.w64
        ninja -C build.w64 -j$(nproc) install
    "
echo "DXVK ${VER} built -> $OUT"
