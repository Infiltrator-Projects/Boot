#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
set -eu
uname -a
if test "$1" = zfs; then exec sh tests/native/zfs.sh "$2" "$3"; fi
cd media
case "$1" in ufs1) version=1 ;; ufs2) version=2 ;; *) exit 2 ;; esac
case "$2" in provider|native) origin=$2 ;; *) exit 2 ;; esac
case "$3" in write) img=$origin.img ;; verify) img=$origin-back.img ;; *) exit 2 ;; esac
test -f "$img" && test ! -L "$img"
mkdir mnt
md=$(mdconfig -a -t vnode -f "$PWD/$img")
mounted=0
cleanup(){
    if test "$mounted" = 1; then umount "$PWD/mnt"; fi
    mdconfig -d -u "${md#md}"
    rmdir mnt
}
trap cleanup EXIT
dev=/dev/$md
if test "$origin" = native && test "$3" = write; then newfs -O "$version" "$dev"; fi
for pass in 1 2; do
    if ! mount -t ufs -o rw,nosuid,noexec "$dev" "$PWD/mnt"; then
        dmesg | tail -30
        fsck_ffs -f -n "$dev" || true
        exit 1
    fi
    mounted=1
    if test "$3" = write; then
        if test "$pass" = 1; then
            if test "$origin" = provider; then cmp proof.bin mnt/PROOF.BIN
            else cp proof.bin mnt/PROOF.BIN; fi
            cp replacement.bin mnt/PROOF.BIN
            cp keep.bin mnt/KEEP.BIN
        fi
        cmp replacement.bin mnt/PROOF.BIN
    else
        cmp driver.bin mnt/PROOF.BIN
        if test "$pass" = 1; then cmp created.bin mnt/NEW.BIN; rm mnt/NEW.BIN
        else test ! -e mnt/NEW.BIN; fi
    fi
    cmp keep.bin mnt/KEEP.BIN
    umount "$PWD/mnt"
    mounted=0
done
fsck_ffs -f -n "$dev" >/tmp/check.log 2>&1 || { cat /tmp/check.log; exit 1; }
cat /tmp/check.log
if grep -Ei 'INCORRECT|UNEXPECTED|BAD SUPER|SALVAGE|FIX\?|REBUILD\?|ADJUST\?|CORRECT\?|MISSING|UNALLOCATED|ALLOCATED INODE.*UNREFERENCED' /tmp/check.log; then exit 1; fi
echo "FREEBSD_PASS $1 $2 $3"
