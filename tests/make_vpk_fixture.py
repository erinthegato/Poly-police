#!/usr/bin/env python3
"""Writes two small test VPKs for tests/test_vpk.cpp: one for PPOL00027, one for another game."""
import struct
import sys
import zipfile


def sfo(title_id):
    keys = [b"TITLE_ID\0", b"TITLE\0"]
    vals = [title_id.encode() + b"\0", b"Test\0"]
    key_table = b"".join(keys)
    while len(key_table) % 4:
        key_table += b"\0"
    data = b""
    entries = b""
    koff = 0
    for k, v in zip(keys, vals):
        size = (len(v) + 3) & ~3
        entries += struct.pack("<HHIII", koff, 0x0204, len(v), size, len(data))
        data += v + b"\0" * (size - len(v))
        koff += len(k)
    header_size = 20 + len(entries)
    return struct.pack("<4sIIII", b"\0PSF", 0x101, header_size, header_size + len(key_table), len(keys)) + entries + key_table + data


def vpk(path, title_id):
    with zipfile.ZipFile(path, "w") as z:
        z.writestr("sce_sys/param.sfo", sfo(title_id), compress_type=zipfile.ZIP_STORED)
        z.writestr("eboot.bin", b"EBOOT" * 1000, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("shaders/world_f.cg", b"// shader\n" * 500, compress_type=zipfile.ZIP_DEFLATED)
        z.writestr("music/", b"")   # a folder entry
        z.writestr("music/main.adp", bytes(range(256)) * 100, compress_type=zipfile.ZIP_DEFLATED)


vpk(sys.argv[1], "PPOL00027")
vpk(sys.argv[2], "OTHR00001")
