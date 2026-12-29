#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Reopen Linux's clean 4 KiB JFS blocks with 4 KiB host I/O. Negative
# cases start from the very same image that just passed a full exchange.
set -euo pipefail
out=$(realpath "$1")
case "$2" in native|provider) src=$2.img ;; *) exit 2 ;; esac
cd "$out/media"
test -f "$src" && test ! -L "$src"
module=$out/jfs/JFS.so
case_dir=$(mktemp -d)
trap 'rm -rf -- "$case_dir"' EXIT
exchange() {
    "$out/create" --exchange "$1" "$module" jfs 4096 "$2" \
        /PROOF.BIN driver.bin /NEW.BIN created.bin
}
target=$case_dir/wide.img
exchange "$src" "$target"
for pair in PROOF:driver KEEP:keep NEW:created; do
    "$out/check" "$module" jfs "$target" "${pair#*:}.bin" "/${pair%:*}.BIN" 4096
done
fsck.jfs -fn "$target" 2>&1 | tee "$case_dir/fsck"
grep -Fq 'Filesystem is clean.' "$case_dir/fsck"
for kind in journal bitmap; do
    bad=$case_dir/$kind.img
    cp --sparse=always "$src" "$bad"
    python3 - "$kind" "$bad" <<'PY'
import struct
import sys

kind, path = sys.argv[1:]
with open(path, 'r+b') as f:
    f.seek(8 * 4096)
    sb = f.read(512)
    if sb[:4] != b'JFS1' or struct.unpack_from('<I', sb, 16)[0] != 4096:
        raise ValueError("unexpected JFS fixture")
    if kind == 'journal':
        block = struct.unpack_from('<I', sb, 76)[0] + 1
        f.seek(block * 4096 + 28)
        if f.read(4) != struct.pack('<I', 1):
            raise ValueError("expected a clean log")
        f.seek(-4, 1)
        f.write(bytes(4))
    else:
        # Flip one persistent allocation bit, leaving the working copy intact.
        f.seek(20 * 4096 + 3072)
        old = f.read(1)
        f.seek(-1, 1)
        f.write(bytes([old[0] ^ 1]))
PY
    if exchange "$bad" "$bad.copy" > "$bad.log" 2>&1; then
        echo "::error::JFS accepted inconsistent $kind"
        exit 1
    fi
    cat "$bad.log"
    if [[ $kind == journal ]]; then expected=-8; else expected=-3; fi
    grep -Fq "FAILED:mount:$expected:0" "$bad.log"
    cmp "$bad" "$bad.copy"
    echo "JFS_REFUSAL_UNCHANGED $2 $kind"
done
