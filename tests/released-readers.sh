#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Verify published module identities before running anything in a disposable VM.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
source tests/released-variants.sh
common=${COMMON_INCLUDE_DIR:?set COMMON_INCLUDE_DIR}
out=${1:?supply an empty output directory}
test -d "$out"
test -z "$(ls -A "$out")"
shift
cc -std=c11 -O2 -Wall -Wextra -Werror -I"$common" tests/released_media.c -o "$out/create" -ldl
cc -std=c11 -O2 -Wall -Wextra -Werror -fno-tree-loop-distribute-patterns -I"$common" \
    tests/common_v2_media_test.c src/core/common_v2_{elf,module,memory}.c -o "$out/check"
dd if=/dev/urandom of="$out/random.bin" bs=65536 count=1 status=none
test "$(wc -l < tests/qualified-releases.tsv)" -eq 48
if [[ $# == 0 ]]; then mapfile -t ids < <(cut -f2 tests/qualified-releases.tsv); else ids=("$@"); fi
for id in "${ids[@]}"; do
    [[ $id =~ ^[a-z0-9]+$ ]]
    test "$(awk -v id="$id" '$2==id{n++}END{print n+0}' tests/qualified-releases.tsv)" = 1
    read -r repo id tag sha asset revision binary < <(awk -v id="$id" '$2==id' tests/qualified-releases.tsv)
    [[ $repo =~ ^Filesystem-[a-zA-Z0-9-]+$ && $asset =~ ^[a-zA-Z0-9_.+~-]+\.deb$ && $tag =~ ^v[0-9.]+$ ]]
    here=$out/$id
    mkdir "$here"
    echo "$repo $tag $revision $binary"
    if [[ -n ${ARCHIVE_CACHE:-} ]]; then
        cp "$ARCHIVE_CACHE/$repo/asset.deb" "$here/package.deb"
    else
        curl -fsSL --retry 4 --max-time 120 --proto '=https' --proto-redir '=https' \
            "https://github.com/Infiltrator-Projects/$repo/releases/download/$tag/$asset" -o "$here/package.deb"
    fi
    echo "$sha  $here/package.deb" | sha256sum -c -
    source_sha=$(dpkg-deb -f "$here/package.deb" X-Infiltrator-Source-Revision)
    [[ -z $source_sha || $source_sha == "$revision" ]]
    dpkg-deb -x "$here/package.deb" "$here/package"
    directory="$here/package/System/Libraries/Filesystems"
    # The pinned historical test corpus predates the library hierarchy.
    if [[ ! -d "$directory" ]]; then directory="$here/package/System/Filesystems"; fi
    mapfile -t drivers < <(find "$directory" -maxdepth 1 -name '*.so')
    [[ ${#drivers[@]} == 1 && -f ${drivers[0]} && ! -L ${drivers[0]} ]]
    driver=${drivers[0]}
    echo "$binary  $driver" | sha256sum -c -
    cp "$driver" "$here/"
    "$out/check" "$driver" "$id"
    path=/KERNEL.EFI
    if [[ $id == cpm ]]; then path=/00/KERNEL.EFI; fi
    for sector in 512 512e 4096; do
        img=$here/volume.img
        "$out/create" "$driver" "$id" "$sector" "$img" "$path" "$out/random.bin"
        if [[ $id != swap && $id != swap0 ]]; then
            "$out/check" "$driver" "$id" "$img" "$out/random.bin" "$path" "$sector"
        fi
        rm "$img"
        media_variants "$id" "${sector%e}"
        for variant in "${variants[@]}"; do
            echo "$id variant=$variant sector=$sector"
            BOOT_TEST_FORMAT_VARIANT=$variant "$out/create" "$driver" "$id" "$sector" "$img" "$path" "$out/random.bin"
            BOOT_TEST_FORMAT_VARIANT=$variant "$out/check" "$driver" "$id" "$img" "$out/random.bin" "$path" "$sector"
            rm "$img"
        done
        case "$id" in
            ofs|ffs|pfs3|sfs|sfs2)
                for mode in default "${variants[@]}"; do
                    nested=/EFI/BOOT/KERNEL.EFI
                    opts=()
                    if [[ $mode != default ]]; then opts+=("BOOT_TEST_FORMAT_VARIANT=$mode"); fi
                    env "${opts[@]}" "$out/create" "$driver" "$id" "$sector" "$img" "$nested" "$out/random.bin"
                    env "${opts[@]}" "$out/check" "$driver" "$id" "$img" "$out/random.bin" "$nested" "$sector"
                    rm "$img"
                    echo "NESTED_BOOT_READ_PASS $id $mode $sector"
                done
                ;;
        esac
        if [[ $id == sysv ]]; then
            for selector in {1..32}; do
                echo "SYSV selector=$selector sector=$sector"
                BOOT_TEST_SYSV_SELECTOR=$selector "$out/create" "$driver" "$id" "$sector" "$img" "$path" "$out/random.bin"
                BOOT_TEST_SYSV_SELECTOR=$selector "$out/check" "$driver" "$id" "$img" "$out/random.bin" "$path" "$sector"
                rm "$img"
            done
        fi
    done
done
