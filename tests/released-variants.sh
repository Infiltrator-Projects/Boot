#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The default pass already covers DOS0, DOS1, PFS1 and VMFS3.
media_variants() {
    variants=()
    case "$1" in
        ofs) variants=(2 4 6) ;;
        ffs) variants=(3 5 7) ;;
        pfs3) variants=(2) ;;
        vmfs) variants=(5) ;;
        cpm) variants=(2 5 6) ;;
        minix1|minix2) variants=(30) ;;
        hfsplus) variants=(4 5 5j 5f 5jf) ;;
        qnx6)
            variants=(2)
            # The native writer requires a block at least one sector wide.
            if [[ ${2:-512} == 512 ]]; then variants+=(4 5 6 7 8 9); fi
            ;;
    esac
}
if [[ "${BASH_SOURCE[0]}" == "$0" ]]; then
    set -euo pipefail
    id=${2:?expected a filesystem ID}
    media_variants "$id" "${BOOT_V2_SECTOR:-512}"
    failed=0
    if [[ -n ${BOOT_SYSV_GROUP:-} ]]; then
        [[ $id == sysv && $BOOT_SYSV_GROUP =~ ^[0-3]$ ]]
        for ((n=1+8*BOOT_SYSV_GROUP; n<=8+8*BOOT_SYSV_GROUP; n++)); do
            echo "UEFI sysv selector=$n sector=${BOOT_V2_SECTOR:-512}"
            if ! BOOT_TEST_SYSV_SELECTOR=$n bash tests/released-handoff.sh "$@"; then
                echo "::error::UEFI sysv failure selector=$n sector=${BOOT_V2_SECTOR:-512}"
                failed=1
            fi
        done
        exit "$failed"
    fi
    env -u BOOT_TEST_FORMAT_VARIANT bash tests/released-handoff.sh "$@" || failed=1
    for variant in "${variants[@]}"; do
        echo "UEFI $id variant=$variant sector=${BOOT_V2_SECTOR:-512}"
        if ! BOOT_TEST_FORMAT_VARIANT=$variant bash tests/released-handoff.sh "$@"; then
            echo "::error::UEFI failure for $id variant=$variant sector=${BOOT_V2_SECTOR:-512}"
            failed=1
        fi
    done
    exit "$failed"
fi
