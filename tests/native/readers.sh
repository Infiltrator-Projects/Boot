#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Verify published module identities before running anything in a disposable VM.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/../.."
common=${COMMON_INCLUDE_DIR:?set COMMON_INCLUDE_DIR}
out=${1:?supply an empty output directory}
test -d "$out"
test -z "$(ls -A "$out")"
id=$2
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$common" tests/released_media.c -o "$out/create" -ldl
cc -std=c11 -O2 -Wall -Wextra -Werror -fno-tree-loop-distribute-patterns -I"$common" \
    tests/common_v2_media_test.c src/core/common_v2_{elf,module,memory}.c -o "$out/check"
git -C candidate rev-parse HEAD
make -C candidate -j2 check
mkdir "$out/$id"
so=$(find candidate/build -maxdepth 1 -name '*.so')
test -f "$so"
cp "$so" "$out/$id/"
sha256sum "$so"
"$out/check" "$so" "$id"
