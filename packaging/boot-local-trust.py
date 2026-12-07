#!/usr/bin/env python3
"""Generate a BOOT build-time digest list from explicitly selected raw ELF files."""
import hashlib
from pathlib import Path
import struct
import sys

out=Path(sys.argv[1])
digests=[]
for filename in sys.argv[2:]:
    p=Path(filename)
    data=p.read_bytes()
    if not 64<=len(data)<=64*1024*1024 or data[:6]!=b"\x7fELF\x02\x01" or struct.unpack_from("<HH",data,16)!=(3,62):
        raise SystemExit(f"Not AMD64 ELF ET_DYN: {p}")
    digest=hashlib.sha256(data).digest()
    if digest not in digests:digests.append(digest)
    print(f"{p.name}: {digest.hex()}")
lines=["#ifndef BOOT_COMMON_V2_LOCAL_TRUST_H","#define BOOT_COMMON_V2_LOCAL_TRUST_H",f"#define BOOT_LOCAL_DIGEST_COUNT {len(digests)}"]
if digests:
    lines.append("static const uint8_t boot_local_digests[][32]={")
    lines.extend("    {"+",".join(f"0x{x:02x}" for x in d)+"}," for d in digests)
    lines.append("};")
lines.append("#endif")
out.write_text("\n".join(lines)+"\n")
