#!/usr/bin/env bash
# Builds a self-contained initramfs and boots our compiled Linux 5.4.302 kernel
# (CONFIG_IA32_EMULATION=n, CONFIG_USER_NS=n, CONFIG_MODIFY_LDT_SYSCALL=y) under QEMU.
# Executes:
#   0. gameplay-diag --probe-int80 (proves kernel config + int $0x80 crash)
#   1. Unmodified Wine 11.0 amd64-wow64 (Win64 & Win32 PE tests)
#   2. LDT-patched Wine 11.0 amd64-wow64 (Win64, Win32, 32->64, 64->32, threads, VEH)
#   3. Pure 64-bit Wine 11.0 check (without /lib/ld-linux.so.2)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EXP="$ROOT/experiments/phase3"
BZIMAGE="$EXP/tmp/bzImage-5.4.302"
INITRD="$EXP/tmp/initramfs.cpio.gz"
STAGE="$EXP/tmp/initramfs-root"
KIMG="local/gameplay-tesla-ktest:24.04"
LOG="$EXP/logs/qemu-linux-5.4.302-results.log"

PATCHED_NTDLL="$ROOT/runtime/wine/build-ntdll/obj/dlls/ntdll/ntdll.so"
if [[ ! -f "$PATCHED_NTDLL" ]]; then
    echo "Missing patched ntdll.so at $PATCHED_NTDLL" >&2
    exit 1
fi

echo "[1/3] Staging initramfs with Wine 11.0 WoW64 (stock + LDT-patched)..."
rm -rf "$STAGE"
mkdir -p "$STAGE"/{bin,sbin,etc,proc,sys,dev,tmp,root,lib64,lib/x86_64-linux-gnu,tests,opt/wine-stock,opt/wine-patched}
chmod 1777 "$STAGE/tmp"

# Copy busybox-static & symlinks from ktest image
docker run --rm --user "$(id -u):$(id -g)" -v "$STAGE:/stage" "$KIMG" bash -euo pipefail -c '
    cp /bin/busybox /stage/bin/busybox
    for cmd in sh ash ls cat echo mkdir chmod rm cp mv grep sed awk uname gzip sleep mount umount poweroff reboot id tr wc head tail cut; do
        ln -sf /bin/busybox "/stage/bin/$cmd"
    done
    # Copy host glibc runtime needed by wine, wineserver, ntdll.so, gameplay-diag
    cp -L /lib64/ld-linux-x86-64.so.2 /stage/lib64/
    for lib in libc.so.6 libdl.so.2 libpthread.so.0 libm.so.6 libgcc_s.so.1 librt.so.1 libz.so.1; do
        if [[ -e "/lib/x86_64-linux-gnu/$lib" ]]; then
            cp -L "/lib/x86_64-linux-gnu/$lib" /stage/lib/x86_64-linux-gnu/
        fi
    done
'
# Copy libunwind runtime from winebuild image for patched ntdll.so
docker run --rm --user "$(id -u):$(id -g)" -v "$STAGE:/stage" local/gameplay-tesla-winebuild:24.04 bash -euo pipefail -c '
    for lib in libunwind.so.8 liblzma.so.5 libunwind-x86_64.so.8; do
        if [[ -e "/lib/x86_64-linux-gnu/$lib" ]]; then
            cp -L "/lib/x86_64-linux-gnu/$lib" /stage/lib/x86_64-linux-gnu/
        fi
    done
'

# Copy gameplay-diag & PE test binaries
cp "$ROOT/dist/gameplay-diag/bin/gameplay-diag" "$STAGE/bin/"
cp "$EXP/tmp/pe-tests/"*.exe "$STAGE/tests/"

# Copy minimal wine-11.0-amd64-wow64 (exclude heavy unused fonts/debug symbols for fast boot)
echo "  Copying Wine 11.0 WoW64 stock runtime..."
cp -a "$ROOT/runtime/wine/prebuilt/wine-11.0-amd64-wow64/"* "$STAGE/opt/wine-stock/"

# Build wine-patched tree using hardlinks to stock + patched ntdll.so!
echo "  Creating Wine 11.0 WoW64 LDT-patched tree..."
cp -al "$STAGE/opt/wine-stock/"* "$STAGE/opt/wine-patched/"
rm -f "$STAGE/opt/wine-patched/lib/wine/x86_64-unix/ntdll.so"
cp -f "$PATCHED_NTDLL" "$STAGE/opt/wine-patched/lib/wine/x86_64-unix/ntdll.so"
chmod 755 "$STAGE/opt/wine-patched/lib/wine/x86_64-unix/ntdll.so"

# Minimal /etc/passwd and /etc/group
echo "root:x:0:0:root:/root:/bin/sh" > "$STAGE/etc/passwd"
echo "root:x:0:" > "$STAGE/etc/group"

# Write /init script executed directly on Linux 5.4.302 kernel
cat > "$STAGE/init" <<'EOF'
#!/bin/sh
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
export HOME=/root
export TMPDIR=/tmp
mount -t proc proc /proc
mount -t sysfs sysfs /sys
mount -t devtmpfs devtmpfs /dev
mount -t tmpfs tmpfs /tmp
mkdir -p /tmp/prefix-stock /tmp/prefix-patched
chmod 700 /tmp/prefix-stock /tmp/prefix-patched

echo "============================================================"
echo "GAMEPLAY-TESLA PHASE 3 REAL KERNEL EXPERIMENT"
echo "============================================================"
echo "UNAME: $(uname -a)"
echo "--- /proc/config.gz key flags ---"
gzip -dc /proc/config.gz | grep -E 'CONFIG_(IA32_EMULATION|USER_NS|BINFMT_MISC|FUSE_FS|OVERLAY_FS|MODIFY_LDT_SYSCALL|X86_16BIT|X86_ESPFIX64)'
echo "--- gameplay-diag --probe-int80 ---"
/bin/gameplay-diag --probe-int80 > /tmp/diag.json 2>&1 || true
cat /tmp/diag.json

echo "============================================================"
echo "TEST A: STOCK (UNMODIFIED) WINE 11.0 WoW64"
echo "============================================================"
export WINEPREFIX=/tmp/prefix-stock
export WINEDEBUG=-all
echo "--- A1: stock wine win64_hello.exe ---"
/opt/wine-stock/bin/wine /tests/win64_hello.exe 2>&1; echo "RC_A1=$?"
echo "--- A2: stock wine win32_pe_test.exe ---"
WINEDEBUG=+seh,+err /opt/wine-stock/bin/wine /tests/win32_pe_test.exe 2>&1; echo "RC_A2=$?"
echo "--- A3: stock wine spawn_child_32 -> win64_hello ---"
/opt/wine-stock/bin/wine /tests/spawn_child_32.exe /tests/win64_hello.exe 2>&1; echo "RC_A3=$?"
/opt/wine-stock/bin/wineserver -k 2>/dev/null || true
rm -rf /tmp/prefix-stock

echo "============================================================"
echo "TEST B: LDT-PATCHED WINE 11.0 WoW64 (NO int 0x80)"
echo "============================================================"
export WINEPREFIX=/tmp/prefix-patched
export WINEDEBUG=-all
echo "--- B1: patched wine win64_hello.exe ---"
/opt/wine-patched/bin/wine /tests/win64_hello.exe 2>&1; echo "RC_B1=$?"
echo "--- B2: patched wine win32_pe_test.exe ---"
WINEDEBUG=+seh,+err,+warn /opt/wine-patched/bin/wine /tests/win32_pe_test.exe 2>&1; echo "RC_B2=$?"
echo "--- B2_minimal: check errno via wine cmd /c echo ---"
/opt/wine-patched/bin/wine /tests/win32_pe_test.exe > /tmp/b2.out 2> /tmp/b2.err; echo "RC_B2_RAW=$?"
echo "=== B2 STDOUT ==="; cat /tmp/b2.out
echo "=== B2 STDERR ==="; cat /tmp/b2.err
echo "--- B3: patched wine spawn_child_32 -> win64_hello ---"
WINEDEBUG=+seh,+err /opt/wine-patched/bin/wine /tests/spawn_child_32.exe /tests/win64_hello.exe 2>&1; echo "RC_B3=$?"
echo "--- B4: patched wine spawn_child_64 -> win32_pe_test ---"
/opt/wine-patched/bin/wine /tests/spawn_child_64.exe /tests/win32_pe_test.exe 2>&1; echo "RC_B4=$?"
echo "--- B5: patched wine win64_subsystem_probe.exe ---"
/opt/wine-patched/bin/wine /tests/win64_subsystem_probe.exe 2>&1; echo "RC_B5=$?"
/opt/wine-patched/bin/wineserver -k 2>/dev/null || true
rm -rf /tmp/prefix-patched

echo "============================================================"
echo "EXPERIMENT COMPLETE"
echo "============================================================"
poweroff -f
EOF
chmod +x "$STAGE/init"

echo "[2/3] Packing initramfs.cpio.gz (fast gzip)..."
(cd "$STAGE" && find . | cpio -o -H newc --quiet | gzip -1 > "$INITRD")
ls -lh "$INITRD"

echo "[3/3] Booting Linux 5.4.302 in QEMU (TCG, timeout 300s)..."
timeout 300 docker run --rm --user "$(id -u):$(id -g)" -v "$EXP:/exp" "$KIMG" \
    qemu-system-x86_64 \
    -M q35 -cpu max,-smap,-smep -smp 4 -m 4096M \
    -nographic -no-reboot \
    -kernel /exp/tmp/bzImage-5.4.302 \
    -initrd /exp/tmp/initramfs.cpio.gz \
    -append "console=ttyS0 panic=1 rdinit=/init quiet" \
    2>&1 | tee "$LOG"

echo "Serial log saved to: $LOG"
