# SPDX-License-Identifier: GPL-3.0-or-later
"""Append the fixed VHD footer to the disposable partitioned image."""
import os
import struct
import sys
import time
import uuid

source, dest = sys.argv[1:]
size = os.path.getsize(source)
assert size % 512 == 0
sectors = min(size // 512, 65535 * 16 * 255)
if sectors >= 65535 * 16 * 63:
    heads, track = 16, 255
else:
    track = 17
    heads = max(4, (sectors // track + 1023) // 1024)
    if heads > 16 or sectors // track >= heads * 1024:
        track, heads = 31, 16
    if sectors // track >= heads * 1024:
        track = 63
cylinders = sectors // (heads * track)
footer = bytearray(512)
struct.pack_into('>8sIIQ I4sI4s QQHBBII16s', footer, 0,
                 b'conectix', 2, 0x10000, 2**64-1,
                 int(time.time())-946684800, b'qa  ', 0x10000, b'Wi2k',
                 size, size, cylinders, heads, track, 2, 0, uuid.uuid4().bytes)
struct.pack_into('>I', footer, 64, ~sum(footer) & 0xffffffff)
with open(source, 'ab') as image:
    image.write(footer)
os.rename(source, dest)
