#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
set -euo pipefail
cd "$(dirname "$0")/../.."
out=$(realpath "$1")
id=$2
if ! grep -q "^${id}[[:space:]]" tests/native/exchange.tsv; then
    exec bash tests/released-readers.sh "$out" "$id"
fi
read -r name repo sha lib < <(awk -v id="$id" '$1==id' tests/native/exchange.tsv)
test "$name" = "$id"
test "$(git -C candidate rev-parse HEAD)" = "$sha"
test "$(git -C .driver-common rev-parse HEAD)" = "$lib"
echo "Building $repo $sha using $lib"
cmake -S candidate -B candidate/build -DCMAKE_BUILD_TYPE=Release -DBUILD_TESTING=OFF \
    -DFETCHCONTENT_SOURCE_DIR_INFILTRATR_COMMON="$PWD/.driver-common"
target="$id-driver"
so="candidate/build/${id^^}.so"
case "$id" in
    ufs2) target=ufs-driver ;;
    exfat) target=exfat-unified; so=candidate/build/exFAT.so ;;
esac
cmake --build candidate/build --target "$target" -j2
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$COMMON_INCLUDE_DIR" tests/released_media.c -o "$out/create" -ldl
cc -std=c11 -O2 -Wall -Wextra -Werror -fno-tree-loop-distribute-patterns -I"$COMMON_INCLUDE_DIR" \
    tests/common_v2_media_test.c src/core/common_v2_{elf,module,memory}.c -o "$out/check"
mkdir "$out/$id"
sha256sum "$so"
"$out/check" "$so" "$id"
cp "$so" "$out/$id/"
