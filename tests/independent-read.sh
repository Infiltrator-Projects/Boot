#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Exercise the reverse direction using an unprivileged formatter. Only
# newly created regular files in a private CI directory are loop-mounted.
set -euo pipefail
export LC_ALL=C
out=$(realpath "$1")
id=$2
work=$(mktemp -d)
cleanup(){
    if mountpoint -q "$work/mnt"; then sudo umount "$work/mnt" || return 1; fi
    rm -rf -- "$work"
}
trap cleanup EXIT
cd "$work"
mkdir mnt
dd if=/dev/urandom of=proof.bin bs=4093 count=19 status=none
"$out/create" "$out/$id/"*.so "$id" 512 "$work/volume.img" /PROOF.BIN "$work/proof.bin"
test -f volume.img && test ! -L volume.img
sha256sum volume.img > before.sha
readonly_mount(){
    local type=$1 opts=$2
    sudo mount -t "$type" -o "loop,ro,nosuid,nodev,noexec$opts" "$work/volume.img" "$work/mnt"
    sudo cmp proof.bin mnt/PROOF.BIN
    sudo umount "$work/mnt"
}
case "$id" in
  ext2|ext3|ext4)
    e2fsck -fn volume.img
    debugfs -R 'dump /PROOF.BIN extracted' volume.img
    cmp proof.bin extracted
    ;;
  ntfs)
    ntfsfix -n volume.img
    ntfscat volume.img /PROOF.BIN > extracted
    cmp proof.bin extracted
    ;;
  fat12|fat16|fat32)
    fsck.fat -n volume.img
    mcopy -i volume.img ::PROOF.BIN extracted
    cmp proof.bin extracted
    ;;
  btrfs)
    btrfs check --readonly volume.img
    mkdir restored
    btrfs restore volume.img restored
    cmp proof.bin restored/PROOF.BIN
    ;;
  hfs)
    export HOME="$work"
    chmod a-w volume.img
    hmount volume.img
    hcopy -r :PROOF.BIN extracted
    humount
    cmp proof.bin extracted
    ;;
  hfsplus) readonly_mount hfsplus "" ;;
  xfs|xfs4) xfs_repair -n -f volume.img; readonly_mount xfs ",norecovery" ;;
  exfat) fsck.exfat -n volume.img; readonly_mount exfat "" ;;
  minix1|minix2|minix3) fsck.minix -f volume.img; readonly_mount minix "" ;;
  bfs|udf) readonly_mount "$id" "" ;;
  *) exit 2 ;;
esac
sha256sum -c before.sha
echo "INDEPENDENT_PASS $id"
