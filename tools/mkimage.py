#!/usr/bin/env python3
"""Build a bootable 512 MiB MBR + FAT32 image for SpheraOS/32.

Layout:
  LBA 0             : MBR boot sector (boot.bin + partition 1 entry at 0x1BE)
  LBA 8..15         : stage2.bin
  LBA 16..524287    : kernel.bin (up to ~256 MiB)
  LBA 524288..end   : 256 MiB FAT32 partition (type 0x0C, 2 FATs + data)
"""

import argparse
import os
import shutil
import struct
import subprocess
import sys

IMAGE_SIZE = 512 * 1024 * 1024
PART_LBA = 524288  # 256 MiB offset
STAGE2_LBA = 8
STAGE2_MAX_SECTORS = 8
KERNEL_LBA = 16
KERNEL_MAX_SECTORS = PART_LBA - KERNEL_LBA
PART_RESERVED_SECTORS = 32
SECTOR = 512


def find_tool(names, extra):
    for name in names:
        p = shutil.which(name)
        if p:
            return p
    for p in extra:
        if os.path.isfile(p):
            return p
    raise SystemExit("tool not found: " + ", ".join(names))


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--boot", default=os.path.join("build", "boot.bin"))
    ap.add_argument("--stage2", default=os.path.join("build", "stage2.bin"))
    ap.add_argument("--kernel", default=os.path.join("build", "kernel.bin"))
    ap.add_argument("--out", default=os.path.join("build", "sphera.img"))
    ap.add_argument("--seed-dir", default="fs")
    ap.add_argument("--program-dir", default=os.path.join("build", "programs"),
                    help="directory with built .sph files copied into /GAMES")
    args = ap.parse_args()

    msys = os.environ.get("MSYS2_ROOT", r"C:\msys64")
    mkfs = find_tool(
        ["mkfs.fat", "mkfs.vfat"],
        [
            os.path.join(msys, "usr", "bin", "mkfs.fat.exe"),
            os.path.join(msys, "usr", "bin", "mkfs.vfat.exe"),
        ],
    )
    mcopy = find_tool(
        ["mcopy"],
        [
            os.path.join(msys, "ucrt64", "bin", "mcopy.exe"),
            os.path.join(msys, "usr", "bin", "mcopy.exe"),
        ],
    )
    mmd = find_tool(
        ["mmd"],
        [
            os.path.join(msys, "ucrt64", "bin", "mmd.exe"),
            os.path.join(msys, "usr", "bin", "mmd.exe"),
        ],
    )

    with open(args.boot, "rb") as f:
        boot = bytearray(f.read())
    if len(boot) != SECTOR:
        raise SystemExit("boot.bin must be exactly 512 bytes")
    if boot[0:3] != b"\xEB\x58\x90":
        raise SystemExit("boot.bin does not start with the expected jump")
    if boot[0x1BE:0x1FE] != b"\x00" * 64:
        raise SystemExit("boot.bin overlaps MBR partition table at 0x1BE")

    with open(args.stage2, "rb") as f:
        stage2 = f.read()
    if len(stage2) > STAGE2_MAX_SECTORS * SECTOR:
        raise SystemExit("stage2.bin exceeds %d bytes" % (STAGE2_MAX_SECTORS * SECTOR))

    with open(args.kernel, "rb") as f:
        kernel = f.read()
    if len(kernel) > KERNEL_MAX_SECTORS * SECTOR:
        raise SystemExit(
            "kernel.bin is %d bytes, maximum is %d"
            % (len(kernel), KERNEL_MAX_SECTORS * SECTOR)
        )

    total_sectors = IMAGE_SIZE // SECTOR
    part_sectors = total_sectors - PART_LBA
    part_img = args.out + ".part"

    os.makedirs(os.path.dirname(args.out) or ".", exist_ok=True)
    with open(part_img, "wb") as f:
        f.truncate(part_sectors * SECTOR)

    subprocess.check_call(
        [
            mkfs,
            "-F", "32",
            "-R", str(PART_RESERVED_SECTORS),
            "-s", "8",
            "-n", "SPHERA",
            part_img,
        ]
    )

    # Seed the FAT32 partition with files and directories (devices/, games/, sys/).
    env = os.environ.copy()
    env["MTOOLS_SKIP_CHECK"] = "1"

    def make_dir(dst):
        try:
            subprocess.run(
                [mmd, "-i", part_img, dst],
                env=env,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.DEVNULL,
                timeout=10,
            )
        except Exception:
            pass

    def seed_tree(src_dir, dst_dir):
        make_dir(dst_dir)
        for name in sorted(os.listdir(src_dir)):
            src = os.path.join(src_dir, name)
            dst = dst_dir + "/" + name.upper()
            if os.path.isdir(src):
                seed_tree(src, dst)
            elif os.path.isfile(src):
                subprocess.check_call(
                    [mcopy, "-o", "-i", part_img, src, dst], env=env
                )

    if os.path.isdir(args.seed_dir):
        for name in sorted(os.listdir(args.seed_dir)):
            src = os.path.join(args.seed_dir, name)
            dst = "::/" + name.upper()
            if os.path.isdir(src):
                seed_tree(src, dst)
            elif os.path.isfile(src):
                subprocess.check_call(
                    [mcopy, "-o", "-i", part_img, src, dst], env=env
                )

    # Copy built .sph programs into /GAMES.
    if os.path.isdir(args.program_dir):
        make_dir("::/GAMES")
        for name in sorted(os.listdir(args.program_dir)):
            src = os.path.join(args.program_dir, name)
            if not os.path.isfile(src) or not name.lower().endswith(".sph"):
                continue
            dst = "::/GAMES/" + name.upper()
            subprocess.check_call([mcopy, "-o", "-i", part_img, src, dst], env=env)

    # Write MBR partition 1 entry (bootable FAT32 LBA, type 0x0C) at 0x1BE.
    struct.pack_into(
        "<BBBBBBBBII",
        boot,
        0x1BE,
        0x80,              # bootable
        0xFE, 0xFF, 0xFF,  # CHS start (LBA mode)
        0x0C,              # FAT32 LBA
        0xFE, 0xFF, 0xFF,  # CHS end
        PART_LBA,
        part_sectors,
    )

    with open(args.out, "wb") as f:
        f.truncate(IMAGE_SIZE)
        f.seek(0)
        f.write(boot)
        f.seek(STAGE2_LBA * SECTOR)
        f.write(stage2)
        f.seek(KERNEL_LBA * SECTOR)
        f.write(kernel)
        f.seek(PART_LBA * SECTOR)
        with open(part_img, "rb") as pf:
            while True:
                chunk = pf.read(4 * 1024 * 1024)
                if not chunk:
                    break
                f.write(chunk)

    os.remove(part_img)

    print("image : %s (%.0f MiB)" % (args.out, IMAGE_SIZE / 1048576))
    print("boot  : %d bytes, kernel: %d bytes (%d sectors, at LBA %d, max %.1f MiB)"
          % (len(boot), len(kernel), (len(kernel) + 511) // 512, KERNEL_LBA,
             (KERNEL_MAX_SECTORS * SECTOR) / 1048576))
    print("fat32 : MBR part 1 at LBA %d (%d sectors, label=SPHERA)"
          % (PART_LBA, part_sectors))


if __name__ == "__main__":
    main()