#!/usr/bin/env bash
set -euo pipefail

ROOT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
cd "$ROOT_DIR"

SRC_DIR="appsrc"
OUT_DIR="app"
MKSPH="tools/mksph.py"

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
else
    echo "Error: required tool 'python3' or 'python' not found in PATH" >&2
    exit 1
fi

if [ ! -f "$MKSPH" ]; then
    echo "Error: '$MKSPH' not found" >&2
    exit 1
fi

if [ ! -d "$SRC_DIR" ]; then
    echo "Error: directory '$SRC_DIR' not found" >&2
    exit 1
fi

mkdir -p "$OUT_DIR"

shopt -s nullglob
files=("$SRC_DIR"/*.asm "$SRC_DIR"/*.ASM)
shopt -u nullglob

if [ ${#files[@]} -eq 0 ]; then
    echo "No .asm files found in $SRC_DIR/"
    exit 0
fi

for src in "${files[@]}"; do
    base_name="$(basename "$src")"
    stem="${base_name%.*}"
    upper_name="$(printf '%s' "$stem" | tr '[:lower:]' '[:upper:]')"
    raw_bin="$OUT_DIR/${stem}.bin"
    sph_out="$OUT_DIR/${upper_name}.SPH"

    nasm -f bin -I . -I include/sphera "$src" -o "$raw_bin"
    "$PYTHON_BIN" "$MKSPH" "$raw_bin" "$sph_out"
    rm -f "$raw_bin"
    echo "  $src -> $sph_out"
done

echo "Done: ${#files[@]} .SPH program(s) built in $OUT_DIR/"