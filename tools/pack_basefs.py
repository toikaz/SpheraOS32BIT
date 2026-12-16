import os
import struct
import sys

MAGIC = b"SBF1"
ENTRY_STRUCT = struct.Struct("<64sB3xII8x")  # 84 bytes
HDR_STRUCT = struct.Struct("<4sIII")      # 16 bytes


def pack_basefs(src_dir: str, out_file: str) -> None:
    if not os.path.isdir(src_dir):
        raise SystemExit(f"Source directory not found: {src_dir}")

    entries = []  # (rel_path, is_dir, abs_path)

    for root, dirs, files in os.walk(src_dir):
        dirs.sort()
        files.sort()
        rel_root = os.path.relpath(root, src_dir)
        norm_root = "" if rel_root == "." else rel_root.replace("\\", "/").strip("/")

        for d in dirs:
            d_clean = d.upper()
            p = f"/{norm_root}/{d_clean}" if norm_root else f"/{d_clean}"
            entries.append((p, True, os.path.join(root, d)))

        for f in files:
            f_clean = f.upper()
            p = f"/{norm_root}/{f_clean}" if norm_root else f"/{f_clean}"
            entries.append((p, False, os.path.join(root, f)))

    table_size = HDR_STRUCT.size + ENTRY_STRUCT.size * len(entries)
    cursor = table_size
    blobs = []
    headers = []

    for virt_path, is_dir, real_path in entries:
        raw_path = virt_path.encode("ascii", errors="strict")
        if len(raw_path) >= 64:
            raise ValueError(f"Path too long (>=64 bytes): {virt_path}")
        path_field = raw_path.ljust(64, b"\x00")

        if is_dir:
            headers.append(ENTRY_STRUCT.pack(path_field, 2, 0, 0))
        else:
            with open(real_path, "rb") as fp:
                data = fp.read()
            headers.append(ENTRY_STRUCT.pack(path_field, 1, cursor, len(data)))
            blobs.append(data)
            cursor += len(data)

    os.makedirs(os.path.dirname(os.path.abspath(out_file)), exist_ok=True)
    header = HDR_STRUCT.pack(MAGIC, len(entries), cursor, 0)

    with open(out_file, "wb") as out:
        out.write(header)
        for h in headers:
            out.write(h)
        for b in blobs:
            out.write(b)

    print(f"Packed {len(entries)} entries -> {out_file} ({cursor} bytes)")


if __name__ == "__main__":
    src = sys.argv[1] if len(sys.argv) > 1 else "basefs_tree"
    dst = sys.argv[2] if len(sys.argv) > 2 else "build/basefs.bin"
    pack_basefs(src, dst)
