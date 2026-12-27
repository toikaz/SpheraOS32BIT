import sys
import struct

if len(sys.argv) < 3:
    print("Usage: python mksph.py input.bin OUTPUT.SPH [mem_size_bytes]")
    sys.exit(1)

inp, outp = sys.argv[1], sys.argv[2]
with open(inp, "rb") as f:
    data = bytearray(f.read())

if data[:4] != b"SHP1":
    print("Error: missing SHP1 (0x31504853) header at offset 0")
    sys.exit(1)

img_size = len(data)
mem_size = int(sys.argv[3], 0) if len(sys.argv) > 3 else struct.unpack_from("<I", data, 20)[0]
if mem_size < img_size:
    mem_size = img_size

struct.pack_into("<I", data, 16, img_size)
struct.pack_into("<I", data, 20, mem_size)
struct.pack_into("<I", data, 28, 0)

# Byte-by-byte additive checksum over image (skipping bytes 28..31)
chksum = (sum(data[:28]) + sum(data[32:])) & 0xFFFFFFFF
struct.pack_into("<I", data, 28, chksum)

with open(outp, "wb") as f:
    f.write(data)

print(f"Wrote {outp}: img={img_size} bytes, mem={mem_size} bytes, chksum=0x{chksum:08x}")