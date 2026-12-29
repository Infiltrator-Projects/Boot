#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Host kernel round trip. All destructive operations target disposable files
# created in the current job. Never accept a device name from the caller.
set -euo pipefail
export LC_ALL=C
out=$(realpath "$1")
id=$2
origin=$3
profile=${4:-default}
case "$id:$profile" in
    minix[12]:14|minix[12]:30|*:default) ;;
    *) exit 2 ;;
esac
echo "Native round trip $id profile=$profile origin=$origin"
tools=$(realpath "$(dirname "$0")")
cd "$out/media"
mkdir mnt
uname -a
loop=
cleanup(){
    if mountpoint -q mnt; then sudo umount "$PWD/mnt" || return 1; fi
    if [[ -n $loop ]]; then sudo losetup -d "$loop"; loop=; fi
}
trap cleanup EXIT
trap 'sudo dmesg | tail -30 || true' ERR
type=$id
opts=
size=512M
case "$id" in
    ext2|ext3|ext4) mkfs=("mkfs.$id" -F); check=(e2fsck -fn) ;;
    btrfs) mkfs=(mkfs.btrfs -f); check=(btrfs check --readonly) ;;
    f2fs) mkfs=(mkfs.f2fs -f); check=(fsck.f2fs -f --dry-run) ;;
    nilfs2) mkfs=(mkfs.nilfs2 -f); check=(nilfs-tune -l); opts=,nogc ;;
    ocfs2) mkfs=(mkfs.ocfs2 -F -M local -N 1 -b 4096 -C 4096); check=(fsck.ocfs2 -fn); opts=,heartbeat=none ;;
    gfs2) mkfs=(mkfs.gfs2 -O -p lock_nolock -j 1 -J 8 -b 4096); check=(fsck.gfs2 -n); opts=,lockproto=lock_nolock ;;
    xfs4) type=xfs; mkfs=(mkfs.xfs -f -m crc=0); check=(xfs_repair -n -f) ;;
    xfs) mkfs=(mkfs.xfs -f); check=(xfs_repair -n -f) ;;
    jfs) mkfs=(mkfs.jfs -q); check=(fsck.jfs -n) ;;
    minix[123])
        type=minix; size=16M; mkfs=(mkfs.minix "-${id:5}"); check=(fsck.minix -f)
        if [[ $profile != default ]]; then mkfs+=(-n "$profile"); fi
        ;;
    exfat) mkfs=(mkfs.exfat); check=(fsck.exfat -n) ;;
    fat12|fat16|fat32) type=vfat; mkfs=(mkfs.fat -F "${id:3}"); check=(fsck.fat -n)
        case "$id" in fat12) size=1440K ;; fat16) size=32M ;; esac ;;
    ntfs) type=ntfs3; mkfs=(mkfs.ntfs -F -Q); check=(ntfsfix -n) ;;
    *) exit 2 ;;
esac
mount_image(){
    test -f "$1" && test ! -L "$1"
    loop=$(sudo losetup --find --show --sector-size 512 "$PWD/$1")
    if [[ $type == nilfs2 ]]; then
        # nogc belongs to mount.nilfs2, which strips it before calling mount(2).
        sudo mount -t "$type" -o "rw,nodev,nosuid,noexec$opts" "$loop" "$PWD/mnt"
    else
        sudo mount -i -t "$type" -o "rw,nodev,nosuid,noexec$opts" "$loop" "$PWD/mnt"
    fi
    findmnt -n -o FSTYPE,OPTIONS "$PWD/mnt"
}
if [[ $origin == native ]]; then
    (set -C; : >native.img)
    truncate -s "$size" native.img
    "${mkfs[@]}" native.img
fi
check_width(){
    if [[ $profile == default ]]; then return 0; fi
    local magic
    magic=$(od -An -tx2 -j1040 -N2 "$1" | tr -d '[:space:]')
    case "$id:$profile:$magic" in
        minix1:14:137f|minix1:30:138f|minix2:14:2468|minix2:30:2478) ;;
        *) echo "Wrong MINIX name width $id $profile $magic"; return 1 ;;
    esac
}
check_width "$origin.img"
mount_image "$origin.img"
if [[ $origin == provider ]]; then
    sudo cmp proof.bin mnt/PROOF.BIN
    echo "OS_PROVIDER_READ_PASS $id"
else
    sudo cp proof.bin mnt/PROOF.BIN
fi
sudo cp replacement.bin mnt/PROOF.BIN
sudo cp keep.bin mnt/KEEP.BIN
if [[ $id == jfs ]]; then
    # Verify identity across the inode extent switch, including a file
    # not modified by the provider. These numbers are guest fixture data.
    sudo chown 1234:5678 mnt/KEEP.BIN
    sudo chmod 0640 mnt/KEEP.BIN
    sudo stat -c '%i %u %g %a %s %Y' mnt/KEEP.BIN > "$origin-neighbour"
fi
sudo sync -f "$PWD/mnt"
cleanup
mount_image "$origin.img"
sudo cmp replacement.bin mnt/PROOF.BIN
sudo cmp keep.bin mnt/KEEP.BIN
cleanup
echo "OS_WRITE_PASS $id $origin"
bash "$tools/exchange.sh" "$out" "$id" "$origin"
if [[ $id == jfs ]]; then
    bash "$tools/jfs-exchange.sh" "$out" "$origin"
fi
mount_image "$origin-back.img"
if [[ $id == jfs ]]; then
    sudo stat -c '%i %u %g %a %s %Y' mnt/KEEP.BIN | cmp "$origin-neighbour" -
fi
sudo cmp driver.bin mnt/PROOF.BIN
sudo cmp keep.bin mnt/KEEP.BIN
sudo cmp created.bin mnt/NEW.BIN
sudo rm mnt/NEW.BIN
cleanup
mount_image "$origin-back.img"
sudo test ! -e mnt/NEW.BIN
sudo cmp keep.bin mnt/KEEP.BIN
sudo cmp driver.bin mnt/PROOF.BIN
cleanup
check_width "$origin-back.img"
"${check[@]}" "$origin-back.img"
echo "KERNEL_ROUNDTRIP_PASS $id $origin profile=$profile"
