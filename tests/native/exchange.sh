#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# First verify the native writer's output via the BOOT ELF loader.
# Each write operates on an independent copy, even after a failed test.
set -euo pipefail
out=$(realpath "$1")
id=$2
origin=$3
cd "$out/media"
so=("$out/$id/"*.so)
check() { "$out/check" "$so" "$id" "$1" "$2.bin" "/$3.BIN" 512; }
check "$origin.img" replacement PROOF
check "$origin.img" keep KEEP
if test "$id" = zfs; then
    for sector in 512 4096; do
        for pair in PROOF.BIN:replacement KEEP.BIN:keep EXCHANGE/the-original-operating-system-wrote-this-long-filename-to-a-native-zap.bin:created EXCHANGE/sparse.bin:sparse-ref; do
            "$out/check" "$so" "$id" "$origin.img" "${pair#*:}.bin" "/${pair%:*}" "$sector"
        done
    done
fi
echo "OS_READ_PASS $id $origin"
if "$out/create" --exchange "$origin.img" "$so" "$id" 512 "$origin-back.img" \
     /PROOF.BIN driver.bin /NEW.BIN created.bin; then
    :
else
    status=$?
    # The exchange utility seeds an independent destination before opening
    # the writer. Distinguish refusal without writes from a partial update.
    if [[ -f "$origin-back.img" ]] && cmp -s "$origin.img" "$origin-back.img"; then
        echo "EXCHANGE_UNCHANGED $id $origin"
    else
        echo "::error::Exchange failed with a missing or changed copy for $id $origin"
    fi
    # These are freshly generated CI images. Inspect allocation metadata
    # only, never file contents. Do not let diagnostics mask the exit code.
    case "$id" in
        xfs|xfs4|jfs|ocfs2|nilfs2|f2fs)
            python3 - "$id" "$origin.img" <<'PY' || echo "Metadata unavailable"
import struct
import sys

kind, path = sys.argv[1:]
with open(path, "rb") as disk:
    def show(label, offset, length):
        disk.seek(offset)
        data = disk.read(length)
        if len(data) != length:
            raise ValueError(f"short read at {offset}")
        print(f"{label} offset={offset} {data.hex()}")
        return data

    if kind in ("xfs", "xfs4"):
        sb = show("primary", 0, 264)
        block = struct.unpack_from(">I", sb, 4)[0]
        root = struct.unpack_from(">Q", sb, 56)[0]
        span = struct.unpack_from(">I", sb, 84)[0]
        sector, inode = struct.unpack_from(">HH", sb, 102)
        if block != 4096 or sector != 512 or inode not in (256, 512):
            raise ValueError("unexpected XFS geometry")
        for group in range(4):
            base = group * span * block
            if group:
                show(f"replica{group}", base, 264)
            show(f"agf{group}", base + sector, 96)
            show(f"agi{group}", base + 2 * sector, 40)
            show(f"agfl{group}", base + 3 * sector, 96)
            for index in range(1, 4):
                show(f"tree{group}.{index}", base + index * block, 96)
        for slot in (0, 1, 2, 3, 4, 5):
            show(f"inode{root + slot}", (root + slot) * inode, min(240, inode))
    elif kind == "jfs":
        for page in (8, 15):
            show(f"super{page}", page * 4096, 192)
    elif kind == "ocfs2":
        show("super", 8192, 352)
    elif kind == "nilfs2":
        show("super", 1024, 256)
    elif kind == "f2fs":
        sb = show("super", 1024, 112)
        start = struct.unpack_from("<I", sb, 76)[0]
        for page in (start, start + 512):
            show(f"checkpoint{page}", page * 4096, 192)
PY
            ;;
    esac
    exit "$status"
fi
check "$origin-back.img" driver PROOF
check "$origin-back.img" keep KEEP
check "$origin-back.img" created NEW
echo "DRIVER_WRITE_PASS $id $origin"
