#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
out=$(realpath "$1")
id=$2
mkdir "$out/media"
cd "$out/media"
for file in proof keep replacement driver created; do
    dd if=/dev/urandom of="$file.bin" bs=4093 count=7 status=none
done
"$out/create" "$out/$id/"*.so "$id" 512 provider.img /PROOF.BIN proof.bin
