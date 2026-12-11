#!/usr/bin/env python3
"""Ensure non-zero PE TimeDateStamp and compute/write OptionalHeader CheckSum."""
import struct
import sys
import time


def pe_checksum(data: bytes, csum_off: int) -> int:
    total = 0
    size = len(data)
    i = 0
    while i + 1 < size:
        if i == csum_off or i == csum_off + 2:
            i += 2
            continue
        w = data[i] | (data[i + 1] << 8)
        total += w
        if total > 0xFFFFFFFF:
            total = (total & 0xFFFFFFFF) + (total >> 32)
        i += 2
    if i < size:
        total += data[i]
        if total > 0xFFFFFFFF:
            total = (total & 0xFFFFFFFF) + (total >> 32)
    while total >> 16:
        total = (total & 0xFFFF) + (total >> 16)
    return (total + size) & 0xFFFFFFFF


def stamp_pe(exe_path: str) -> None:
    with open(exe_path, "rb") as f:
        buf = bytearray(f.read())

    if len(buf) < 0x100 or buf[0:2] != b"MZ":
        raise RuntimeError(f"Not a valid MZ executable: {exe_path}")
    pe_off = struct.unpack_from("<I", buf, 0x3C)[0]
    if pe_off + 0x98 > len(buf) or buf[pe_off:pe_off + 4] != b"PE\x00\x00":
        raise RuntimeError(f"Not a valid PE header: {exe_path}")

    old_ts = struct.unpack_from("<I", buf, pe_off + 8)[0]
    if old_ts == 0:
        now_ts = int(time.time()) or 0x69000000
        struct.pack_into("<I", buf, pe_off + 8, now_ts)

    opt_off = pe_off + 24
    magic = struct.unpack_from("<H", buf, opt_off)[0]
    if magic not in (0x010B, 0x020B):
        raise RuntimeError(f"Unsupported PE OptionalHeader magic 0x{magic:04X}")

    sym_off, nsyms = struct.unpack_from("<II", buf, pe_off + 12)
    chars = struct.unpack_from("<H", buf, pe_off + 22)[0]
    dbg_off = opt_off + (96 if magic == 0x010B else 112) + 6 * 8
    dbg_rva, dbg_sz = struct.unpack_from("<II", buf, dbg_off)
    if (sym_off != 0 or nsyms != 0 or dbg_rva != 0 or dbg_sz != 0) and (chars & 0x0200):
        chars &= ~0x0200
        struct.pack_into("<H", buf, pe_off + 22, chars)

    csum_off = opt_off + 64
    new_csum = pe_checksum(bytes(buf), csum_off)
    struct.pack_into("<I", buf, csum_off, new_csum)

    with open(exe_path, "wb") as f:
        f.write(buf)


def main() -> int:
    if len(sys.argv) != 2:
        sys.stderr.write("Usage: stamp_pe_checksum.py <exe_path>\n")
        return 1
    stamp_pe(sys.argv[1])
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
