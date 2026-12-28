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
"$out/create" --exchange "$origin.img" "$so" "$id" 512 "$origin-back.img" \
   /PROOF.BIN driver.bin /NEW.BIN created.bin
check "$origin-back.img" driver PROOF
check "$origin-back.img" keep KEEP
check "$origin-back.img" created NEW
echo "DRIVER_WRITE_PASS $id $origin"
