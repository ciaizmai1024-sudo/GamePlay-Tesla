#!/usr/bin/env bash
# Build Wine 11.0 (official source) inside an isolated Docker container.
# Modes:
#   win64      -> Pure 64-bit Wine 11.0 (--enable-win64)
#   wow64      -> Unmodified upstream Wine 11.0 WoW64 (--enable-archs=x86_64,i386)
#   wow64-ldt  -> Wine 11.0 WoW64 patched to replace int $0x80 with 64-bit modify_ldt
set -euo pipefail
MODE="${1:-wow64-ldt}"
WINE_VER="${WINE_VER:-11.0}"
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
WORK="$ROOT/runtime/wine/src"
OUT="$ROOT/runtime/wine/wine-${WINE_VER}-${MODE}"
IMAGE="local/gameplay-tesla-winebuild:24.04"
JOBS="${JOBS:-$(nproc)}"

mkdir -p "$WORK" "$OUT"
TARBALL="$WORK/wine-${WINE_VER}.tar.xz"
URL="https://dl.winehq.org/wine/source/${WINE_VER}/wine-${WINE_VER}.tar.xz"
if [[ ! -f "$TARBALL" ]]; then
    echo "Downloading Wine ${WINE_VER} from ${URL} ..."
    curl -fL --retry 3 -o "$TARBALL" "$URL"
fi

if [[ ! -f "$ROOT/packaging/Dockerfile.winebuild" ]]; then
    echo "Missing packaging/Dockerfile.winebuild" >&2
    exit 1
fi

echo "Building Docker image $IMAGE ..."
docker build --network=host -t "$IMAGE" -f "$ROOT/packaging/Dockerfile.winebuild" "$ROOT/packaging"

SRC_DIR="$WORK/wine-${WINE_VER}-${MODE}-src"
BUILD_DIR="$WORK/wine-${WINE_VER}-${MODE}-build"
rm -rf "$SRC_DIR" "$BUILD_DIR"
mkdir -p "$SRC_DIR" "$BUILD_DIR"
tar -xf "$TARBALL" -C "$SRC_DIR" --strip-components=1

if [[ "$MODE" == "wow64-ldt" ]]; then
    echo "Applying GamePlay-Tesla LDT/no-int80 patch..."
    bash "$ROOT/runtime/wine/apply-wow64-ldt-patch.sh" "$SRC_DIR/dlls/ntdll/unix/signal_x86_64.c"
fi

CONF_FLAGS=(--prefix="$OUT" --disable-tests --without-oss --without-pulse)
case "$MODE" in
    win64)     CONF_FLAGS+=(--enable-win64) ;;
    wow64|wow64-ldt) CONF_FLAGS+=(--enable-archs=x86_64,i386) ;;
    *) echo "Unknown mode: $MODE" >&2; exit 2 ;;
esac

echo "Configuring & building Wine ${WINE_VER} (${MODE}) with -j${JOBS}..."
docker run --rm --user "$(id -u):$(id -g)" \
    -v "$ROOT:$ROOT" -w "$BUILD_DIR" "$IMAGE" \
    bash -euo pipefail -c "
        '$SRC_DIR/configure' ${CONF_FLAGS[*]}
        make -j${JOBS}
        make install
    "

echo "Built Wine ${WINE_VER} (${MODE}) -> $OUT"
