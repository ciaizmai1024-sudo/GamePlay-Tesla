#!/usr/bin/env bash
# End-to-end Phase 3 kernel verification on a real Linux 5.4.302 kernel with:
#   CONFIG_IA32_EMULATION=n
#   CONFIG_USER_NS=n
#   CONFIG_BINFMT_MISC=n
#   CONFIG_FUSE_FS=n
#   CONFIG_OVERLAY_FS=n
#   CONFIG_MODIFY_LDT_SYSCALL=y
#
# Runs three Wine 11.0 scenarios inside QEMU:
#   1. Pure 64-bit Wine 11.0 (wine-11.0-amd64)
#   2. Unmodified upstream Wine 11.0 WoW64 (wine-11.0-amd64-wow64)
#   3. LDT-patched Wine 11.0 WoW64 (native 64-bit syscall(__NR_modify_ldt), no int $0x80)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
EXP="$ROOT/experiments/phase3"
mkdir -p "$EXP/logs" "$EXP/tmp"

KERNEL_VER="5.4.302"
KERNEL_TAR="$EXP/tmp/linux-${KERNEL_VER}.tar.xz"
KERNEL_URL="https://cdn.kernel.org/pub/linux/kernel/v5.x/linux-${KERNEL_VER}.tar.xz"
BZIMAGE="$EXP/tmp/bzImage-${KERNEL_VER}"
KIMG="local/gameplay-tesla-ktest:24.04"

echo "[1/5] Building kernel/QEMU Docker image ($KIMG)..."
docker build --network=host -t "$KIMG" -f "$ROOT/packaging/Dockerfile.kernel-test" "$ROOT/packaging"

if [[ ! -f "$KERNEL_TAR" ]]; then
    echo "[2/5] Downloading Linux ${KERNEL_VER} source..."
    curl -fL --retry 3 -o "$KERNEL_TAR" "$KERNEL_URL"
fi

if [[ ! -f "$BZIMAGE" ]]; then
    echo "[3/5] Compiling Linux ${KERNEL_VER} (IA32_EMULATION=n, USER_NS=n)..."
    docker run --rm --user "$(id -u):$(id -g)" -v "$EXP:/exp" "$KIMG" bash -euo pipefail -c "
        rm -rf /exp/tmp/linux-${KERNEL_VER}
        mkdir -p /exp/tmp/linux-${KERNEL_VER}
        tar -xf /exp/tmp/linux-${KERNEL_VER}.tar.xz -C /exp/tmp/linux-${KERNEL_VER} --strip-components=1
        cd /exp/tmp/linux-${KERNEL_VER}
        make CC=gcc-12 HOSTCC=gcc-12 x86_64_defconfig
        # Match Tesla Model Y 2022 critical kernel constraints
        scripts/config --disable IA32_EMULATION
        scripts/config --disable USER_NS
        scripts/config --disable BINFMT_MISC
        scripts/config --disable FUSE_FS
        scripts/config --disable OVERLAY_FS
        scripts/config --enable MODIFY_LDT_SYSCALL
        scripts/config --enable IKCONFIG
        scripts/config --enable IKCONFIG_PROC
        scripts/config --enable DEVTMPFS
        scripts/config --enable DEVTMPFS_MOUNT
        scripts/config --enable TMPFS
        scripts/config --enable BINFMT_ELF
        scripts/config --enable BINFMT_SCRIPT
        scripts/config --enable FUTEX
        scripts/config --enable SYSVIPC
        scripts/config --enable EPOLL
        scripts/config --enable EVENTFD
        scripts/config --enable SIGNALFD
        scripts/config --enable TIMERFD
        scripts/config --enable SHMEM
        scripts/config --enable UNIX
        scripts/config --enable INET
        scripts/config --enable SERIAL_8250
        scripts/config --enable SERIAL_8250_CONSOLE
        scripts/config --disable MODULES
        make CC=gcc-12 HOSTCC=gcc-12 olddefconfig
        grep -E 'CONFIG_(IA32_EMULATION|USER_NS|BINFMT_MISC|FUSE_FS|OVERLAY_FS|MODIFY_LDT_SYSCALL|X86_16BIT|X86_ESPFIX64)' .config | tee /exp/logs/kernel-5.4.302.config.subset
        make CC=gcc-12 HOSTCC=gcc-12 -j\$(nproc) bzImage
        cp arch/x86/boot/bzImage /exp/tmp/bzImage-${KERNEL_VER}
    "
fi

echo "[4/5] Building Win32/Win64 PE test binaries..."
MINGW_IMG="local/gameplay-tesla-mingw:24.04"
mkdir -p "$EXP/tmp/pe-tests"
docker run --rm --user "$(id -u):$(id -g)" -v "$ROOT:/work" "$MINGW_IMG" bash -euo pipefail -c '
    x86_64-w64-mingw32-gcc -O2 -static-libgcc benchmarks/win64/win64_hello.c -o experiments/phase3/tmp/pe-tests/win64_hello.exe
    x86_64-w64-mingw32-gcc -O2 -static-libgcc benchmarks/win64/win64_subsystem_probe.c -o experiments/phase3/tmp/pe-tests/win64_subsystem_probe.exe -lgdi32 -luser32
    x86_64-w64-mingw32-gcc -O2 -static-libgcc benchmarks/win32/spawn_child.c -o experiments/phase3/tmp/pe-tests/spawn_child_64.exe
    i686-w64-mingw32-gcc -O2 -static-libgcc benchmarks/win32/win32_pe_test.c -o experiments/phase3/tmp/pe-tests/win32_pe_test.exe
    i686-w64-mingw32-gcc -O2 -static-libgcc benchmarks/win32/spawn_child.c -o experiments/phase3/tmp/pe-tests/spawn_child_32.exe
'

echo "[5/5] Phase 3 kernel VM harness ready. bzImage: $BZIMAGE"
ls -lh "$BZIMAGE" "$EXP/tmp/pe-tests/"
