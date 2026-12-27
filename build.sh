#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

RUN=0

for arg in "$@"; do
    case "$arg" in
        --run|-r) RUN=1 ;;
        --help|-h) echo "Usage: ./buildpc.sh [--run]"; exit 0 ;;
        *) echo "Unknown option: $arg" >&2; exit 1 ;;
    esac
done

require_cmd() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "Error: required tool '$1' not found in PATH" >&2
        exit 1
    fi
}

require_cmd nasm

PYTHON_BIN=""
if command -v python3 >/dev/null 2>&1; then
    PYTHON_BIN="python3"
elif command -v python >/dev/null 2>&1; then
    PYTHON_BIN="python"
fi

mkdir -p "$ROOT_DIR/build"

if [ -n "$PYTHON_BIN" ] && [ -f "tools/pack_basefs.py" ]; then
    if [ -d "basefs_tree" ]; then
        echo "[0/3] packing basefs_tree -> build/basefs.bin"
        "$PYTHON_BIN" "tools/pack_basefs.py" "basefs_tree" "build/basefs.bin"
    fi
    if [ -d "extfs_tree" ]; then
        echo "[0/3] packing extfs_tree -> build/extfs.bin"
        "$PYTHON_BIN" "tools/pack_basefs.py" "extfs_tree" "build/extfs.bin"
    fi
fi

echo "[1/3] assembling arch/x86/boot/{boot,stage2}.asm"
nasm -f bin -I . "arch/x86/boot/boot.asm" -o "build/boot.bin"
nasm -f bin -I . "arch/x86/boot/stage2.asm" -o "build/stage2.bin"

echo "[2/3] assembling init/kernel.asm"
nasm -f bin -I . -I include/sphera "init/kernel.asm" -o "build/kernel.bin"

echo "[3/3] building build/sphera.img (128 MiB)"
dd if=/dev/zero of="build/sphera.img" bs=512 count=262144 status=none
dd if="build/boot.bin" of="build/sphera.img" conv=notrunc status=none
dd if="build/stage2.bin" of="build/sphera.img" seek=8 conv=notrunc status=none
dd if="build/kernel.bin" of="build/sphera.img" seek=16 conv=notrunc status=none
if [ -n "$PYTHON_BIN" ]; then
    "$PYTHON_BIN" - << 'EOF'
import struct
with open("build/sphera.img", "r+b") as f:
    f.seek(0x1BE)
    # bootable=0x80, CHS start/end dummy, type=0x0C (FAT32 LBA), start=2048, sectors=260096
    entry = struct.pack("<BBBBBBBBII", 0x80, 0, 33, 0, 0x0C, 254, 255, 255, 2048, 260096)
    f.write(entry)
EOF
fi
echo "Done: build/boot.bin, build/kernel.bin, build/sphera.img"

if [ "$RUN" -eq 1 ]; then
    require_cmd qemu-system-i386
    qemu-system-i386 \
        -drive file=build/sphera.img,format=raw,if=ide,index=0,media=disk \
        -netdev user,id=n0 -device rtl8139,netdev=n0 \
        -m 1536 -serial stdio -boot c
fi