#!/usr/bin/env bash
# Phase 2 benchmark runner (WineD3D vs DXVK v2.7.1 vs DXVK v3.2.1 vs Native Vulkan).
# Uses an isolated WINEPREFIX; never modifies system Wine or rootfs.
set -euo pipefail
DIR="$(cd "$(dirname "$0")" && pwd)"
OUT_DIR="${1:-$DIR/results-$(date -u +%Y%m%dT%H%M%SZ)}"
WINE_BIN="${WINE_BIN:-/usr/bin/wine64}"
BASE_PREFIX="${BASE_PREFIX:-/tmp/gameplay-tesla-p2-prefix}"
RESOLUTIONS=("960x540" "1152x648" "1280x720" "1600x900" "1920x1080")
FRAMES="${FRAMES:-180}"
STRESS_COMPLEXITY="${STRESS_COMPLEXITY:-4}"

mkdir -p "$OUT_DIR"

sample_sys_metrics() {
    local out="$1"
    local cpu_line mem_avail gpu_busy gpu_temp
    cpu_line=$(head -n 1 /proc/stat || echo "unknown")
    mem_avail=$(awk '/MemAvailable:/{print $2}' /proc/meminfo || echo "0")
    gpu_busy=$(cat /sys/class/drm/card*/device/gpu_busy_percent 2>/dev/null | head -n 1 || echo "n/a")
    gpu_temp=$(cat /sys/class/drm/card*/device/hwmon/hwmon*/temp1_input 2>/dev/null | head -n 1 || echo "n/a")
    printf '{"cpu_stat":"%s","mem_avail_kb":%s,"gpu_busy_pct":"%s","gpu_temp_mc":"%s"}\n' \
        "$cpu_line" "${mem_avail:-0}" "$gpu_busy" "$gpu_temp" > "$out"
}

echo "=== Native Vulkan Baseline ==="
for res in "${RESOLUTIONS[@]}"; do
    w="${res%x*}"; h="${res#*x}"
    "$DIR/bin/vk_bench" --width "$w" --height "$h" --frames "$FRAMES" --passes 4 \
        --json "$OUT_DIR/vulkan_native_${res}.json" || echo "WARN: vk_bench failed at $res"
    sample_sys_metrics "$OUT_DIR/vulkan_native_${res}.sys.json"
done

if [[ ! -x "$WINE_BIN" ]]; then
    echo "INFO: $WINE_BIN not found; skipping D3D11 WineD3D/DXVK runs."
    exit 0
fi

run_d3d11_backend() {
    local backend="$1"
    local dxvk_dir="${2:-}"
    local prefix="${BASE_PREFIX}-${backend}"
    export WINEPREFIX="$prefix"
    export WINEARCH=win64
    export WINEDEBUG=-all
    export XDG_CACHE_HOME="${XDG_CACHE_HOME:-/tmp/.cache}"
    export DXVK_LOG_PATH="$OUT_DIR"
    export DXVK_CONFIG_FILE="$OUT_DIR/dxvk.conf"
    mkdir -p "$XDG_CACHE_HOME"
    cat > "$DXVK_CONFIG_FILE" <<EOF
dxvk.enableAsync = False
# Uncapped for benchmark; use dxvk.maxFrameRate = 30 for gameplay
EOF
    rm -rf "$prefix"
    mkdir -p "$prefix"
    "$WINE_BIN" wineboot -u >/dev/null 2>&1 || true

    if [[ -n "$dxvk_dir" && -d "$dxvk_dir" ]]; then
        cp -f "$dxvk_dir"/d3d11.dll "$dxvk_dir"/dxgi.dll "$prefix/drive_c/windows/system32/"
        export WINEDLLOVERRIDES="d3d11=n,b;dxgi=n,b"
    else
        export WINEDLLOVERRIDES="d3d11=b;dxgi=b"
    fi

    echo "=== Backend: $backend ==="
    "$WINE_BIN" "$DIR/win64/win64_hello.exe" > "$OUT_DIR/${backend}_win64_hello.json" 2>&1 || true
    for test_name in d3d11_triangle d3d11_texture d3d11_multiviewport d3d11_stress; do
        for res in "${RESOLUTIONS[@]}"; do
            w="${res%x*}"; h="${res#*x}"
            extra=()
            [[ "$test_name" == "d3d11_stress" ]] && extra=(--complexity "$STRESS_COMPLEXITY")
            "$WINE_BIN" "$DIR/win64/${test_name}.exe" --width "$w" --height "$h" --frames "$FRAMES" \
                "${extra[@]}" --json "$OUT_DIR/${backend}_${test_name}_${res}.json" \
                2>> "$OUT_DIR/${backend}.stderr.log" || echo "WARN: $backend $test_name $res failed"
            sample_sys_metrics "$OUT_DIR/${backend}_${test_name}_${res}.sys.json"
        done
    done
    wineserver -k >/dev/null 2>&1 || true
}

run_d3d11_backend "wined3d" ""
for ver in 2.7.1 3.2.1; do
    if [[ -d "$DIR/dxvk/dxvk-${ver}/x64" ]]; then
        run_d3d11_backend "dxvk-${ver}" "$DIR/dxvk/dxvk-${ver}/x64"
    fi
done

echo "All Phase 2 outputs stored in: $OUT_DIR"
