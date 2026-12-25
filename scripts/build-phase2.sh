#!/usr/bin/env bash
# Cross-compile Phase 2 Win64 D3D11 + native Vulkan benchmark suite using Docker.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
IMAGE="local/gameplay-tesla-mingw:24.04"
OUT="$ROOT/dist/phase2-dxvk-bench"

echo "[1/4] Building MinGW-w64 Docker toolchain image ($IMAGE)..."
docker build --network=host -t "$IMAGE" -f "$ROOT/packaging/Dockerfile.mingw" "$ROOT/packaging"

echo "[2/4] Cross-compiling Win64 benchmarks..."
mkdir -p "$OUT/win64" "$OUT/bin" "$OUT/dxvk"
docker run --rm --user "$(id -u):$(id -g)" -v "$ROOT:/work" "$IMAGE" bash -euo pipefail -c '
    CC=x86_64-w64-mingw32-gcc
    CFLAGS="-O2 -Wall -Wextra -static-libgcc"
    $CC $CFLAGS benchmarks/win64/win64_hello.c -o dist/phase2-dxvk-bench/win64/win64_hello.exe
    for t in d3d11_triangle d3d11_texture d3d11_multiviewport d3d11_stress; do
        $CC $CFLAGS "benchmarks/d3d11/${t}.c" -o "dist/phase2-dxvk-bench/win64/${t}.exe" \
            -ld3d11 -ldxgi -ldxguid -luuid -lgdi32 -luser32 -lm
    done
    # Verify PE32+ x86-64 headers
    for f in dist/phase2-dxvk-bench/win64/*.exe; do
        echo "PE check: $f"
        x86_64-w64-mingw32-objdump -f "$f" | grep "file format"
    done
'

echo "[3/4] Building native Linux Vulkan benchmark..."
cmake -S "$ROOT" -B "$ROOT/build/phase2-vk" -DCMAKE_BUILD_TYPE=Release \
    -DGPT_BUILD_DIAGNOSTICS=OFF -DGPT_BUILD_BENCHMARKS_VULKAN=ON -DBUILD_TESTING=OFF
cmake --build "$ROOT/build/phase2-vk" -j
cp "$ROOT/build/phase2-vk/bin/vk_bench" "$OUT/bin/vk_bench"

echo "[4/4] Bundling scripts & DXVK x64 DLLs (if downloaded)..."
cp "$ROOT/scripts/run-phase2-bench.sh" "$OUT/"
chmod +x "$OUT/run-phase2-bench.sh"
for ver in 2.7.1 3.2.1; do
    if [[ -d "$ROOT/runtime/dxvk/dxvk-${ver}/x64" ]]; then
        mkdir -p "$OUT/dxvk/dxvk-${ver}/x64"
        cp -a "$ROOT/runtime/dxvk/dxvk-${ver}/x64/"*.dll "$OUT/dxvk/dxvk-${ver}/x64/"
    fi
done

echo "Phase 2 bundle ready at: $OUT"
ls -lh "$OUT/win64" "$OUT/bin"
