#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Create one disposable GPT disk with a 4 KiB logical sector and one test partition."""
import pathlib
import struct
import sys
import uuid
import zlib

sector = 4096
size = int(sys.argv[1])
if size <= 0 or size % sector:
    raise ValueError("A whole number of native sectors is required")
first = 256
last = first + size // sector - 1
backup = last + 256
disk = uuid.uuid4()
partition = uuid.uuid4()
basic_data = uuid.UUID("ebd0a0a2-b9e5-4433-87c0-68b6b72699c7")
entries = bytearray(128 * 128)
struct.pack_into("<16s16sQQQ72s", entries, 0, basic_data.bytes_le, partition.bytes_le,
                 first, last, 0, "BOOT test volume".encode("utf-16le"))
mbr = bytearray(sector)
struct.pack_into("<B3sB3sII", mbr, 446, 0, bytes([0, 2, 0]), 0xEE, bytes([255]*3),
                 1, min(backup, 0xFFFFFFFF))
mbr[510:512] = bytes([85, 170])


def header(current, other, array):
    raw = bytearray(sector)
    struct.pack_into("<8sIIIIQQQQ16sQIII", raw, 0, b"EFI PART", 0x10000, 92, 0, 0,
                     current, other, 6, backup - 5, disk.bytes_le, array,
                     128, 128, zlib.crc32(entries))
    struct.pack_into("<I", raw, 16, zlib.crc32(raw[:92]))
    return raw


with pathlib.Path(sys.argv[2]).open("xb") as out:
    out.write(mbr)
    out.write(header(1, backup, 2))
    out.write(entries)
    out.seek((backup - 4) * sector)
    out.write(entries)
    out.write(header(backup, 1, backup - 4))
print(str(partition).upper())
