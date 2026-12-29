#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# The guest sees one fresh virtual disk, no shared filesystem and no network.
set -euo pipefail
out=$(realpath "$1")
id=$2
sector=$3
physical=${4:-$sector}
case "$sector:$physical" in
    512:512|512:4096|4096:4096) ;;
    *) exit 2 ;;
esac
echo "Guest medium $id logical=$sector physical=$physical"
case "$id" in
    swap) fs= ;;
    ofs|ffs) fs=affs ;;
    qnx4|qnx6|bfs|omfs|udf|reiserfs|bcachefs|nilfs2|hfs|hfsplus|adfs|efs|befs|sysv|hpfs) fs=$id ;;
    *) exit 2 ;;
esac
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
cd "$work"
file=/PROOF.BIN
mode=read
case "$id" in
    bcachefs|nilfs2|reiserfs|omfs|bfs|udf|hfs|sysv|hpfs) mode=write ;;
    hfsplus)
        case "${BOOT_TEST_FORMAT_VARIANT:-default}" in
            default|5j|5jf) mode=journal ;;
            4|5|5f) mode=write ;;
            *) exit 2 ;;
        esac
        ;;
    ofs|ffs)
        # Linux AFFS supports DOS0-5. Directory-cache disks (4 and 5)
        # are explicitly read-only in fs/affs/super.c.
        file=/EFI/BOOT/KERNEL.EFI
        case "$id:${BOOT_TEST_FORMAT_VARIANT:-default}" in
            ofs:default) dos=0; mode=write ;;
            ffs:default) dos=1; mode=write ;;
            ofs:2|ffs:3) dos=$BOOT_TEST_FORMAT_VARIANT; mode=write ;;
            ofs:4|ffs:5) dos=$BOOT_TEST_FORMAT_VARIANT ;;
            *) exit 2 ;;
        esac
        ;;
esac
# Send the same logical and physical geometry to the hosted formatter,
# virtual disk and freestanding reader for a real 512e exchange.
host_sector=$sector
if [[ $sector:$physical == 512:4096 ]]; then host_sector=512e; fi
# An additional portability case moves a 4Kn-formatted volume to a
# 512e Linux device, then reopens it through BOOT at its original 4Kn
# geometry. This is recorded separately from a direct 4Kn Linux mount.
if [[ ${5:-} == transfer ]]; then
    [[ $host_sector == 512e ]]
    host_sector=4096
    echo "Transfer 4Kn provider -> 512e Linux -> 4Kn BOOT"
elif [[ $# != 4 && $# != 3 ]]; then
    exit 2
fi
"$out/create" "$out/$id/"*.so "$id" "$host_sector" "$PWD/disk.img" "$file" "$out/random.bin"
# On transfer, on-disk widths follow the formatter, not the guest.
format_logical=${host_sector%e}
if [[ $fs == hfs ]]; then
    map=$(od --endian=big -An -tu2 -j 1038 -N2 disk.img)
    test "$((map * 512))" -ge 4096
    echo "HFS volume bitmap offset=$((map * 512))"
elif [[ $fs == omfs ]]; then
    block=$(od --endian=big -An -tu4 -j 276 -N4 disk.img)
    sys=$(od --endian=big -An -tu4 -j 284 -N4 disk.img)
    test "$block" -eq 4096
    test "$sys" -eq "$((format_logical < 2048 ? 2048 : format_logical))"
    echo "OMFS allocation block=$block system block=$sys"
elif [[ $fs == udf ]]; then
    block=$(od --endian=little -An -tu4 -j "$((97 * (format_logical < 2048 ? 2048 : format_logical) + 212))" -N4 disk.img)
    test "$block" -eq "$((format_logical < 2048 ? 2048 : format_logical))"
    echo "UDF logical block size=$block"
elif [[ $fs == hfsplus ]]; then
    attr=$(od -An -tu1 -j1030 -N1 disk.img)
    if [[ $mode == journal ]]; then
        (( attr & 32 ))
        sha256sum disk.img > before
    else
        (( !(attr & 32) ))
    fi
fi
if [[ $fs == affs ]]; then
    test "$(od -An -tx1 -N4 disk.img | tr -d '[:space:]')" = "444f530$dos"
    # Verify the root's native hash table width before invoking Linux.
    blocks=$(( $(stat -c %s disk.img) / sector ))
    root=$(( (blocks + 1) / 2 ))
    buckets=$(od --endian=big -An -tu4 -j "$((root*sector+12))" -N4 disk.img)
    test "$buckets" -eq "$((sector / 4 - 56))"
    echo "AFFS DOS$dos $mode path=$file block=$sector hash=$buckets"
fi
cp "$out/random.bin" expected
image=$(apt-cache depends linux-image-generic | awk '/Depends: linux-image-6[.]8[.]0-[0-9]+-generic$/ {print $2}')
test -n "$image"
ver=${image#linux-image-}
echo "Guest kernel $ver"
# The job runs its virtual disks sequentially. Reuse only the kernel
# and modules, rebuilding the isolated initramfs for each geometry.
cache="$out/kernel-$ver"
if [[ ! -f $cache/ready ]]; then
    mkdir -p "$cache"
    apt-get -o Acquire::Retries=3 download "$image" "linux-modules-$ver" "linux-modules-extra-$ver" busybox-static
    for deb in ./*.deb; do dpkg-deb -x "$deb" "$cache"; done
    if [[ ! -d $cache/lib/modules ]]; then ln -s usr/lib "$cache/lib"; fi
    depmod -b "$cache" "$ver"
    touch "$cache/ready"
fi
ln -s "$cache" packages
mkdir -p root/{bin,sbin,dev,proc,sys,mnt,tmp,lib,usr/bin,usr/sbin}
busybox=$(find "$cache" -name busybox -type f -print -quit)
install -m755 "$busybox" root/bin/busybox
ln -s busybox root/bin/sh
mv expected root/expected
printf "%s\n" "$id" >root/format
printf "%s\n" "$fs" >root/filesystem
printf "%s\n" "$mode" >root/mode
printf "%s\n" "$file" >root/file
printf "%s\n" "$sector" >root/sector
printf "%s\n" "$physical" >root/physical
: >root/load
# HFS+ requests its default charset at mount time, outside the static
# module dependency tree. This initramfs has no userspace module loader.
drivers=(virtio_pci virtio_blk crc32c_generic sha256_generic)
case "$id" in
    hfsplus) drivers+=(nls_utf8) ;;
esac
if [[ -n $fs ]]; then drivers+=("$fs"); fi
for driver in "${drivers[@]}"; do
    modprobe -C "$work/root/tmp" --show-depends -d "$work/packages" -S "$ver" "$driver" >> modules
done
awk '$1=="insmod"&&!seen[$2]++{print $2}' modules > files
i=0
while read -r path; do
    i=$((i+1))
    case "$path" in
        *.zst) zstd -qdc "$path" > "root/lib/$i.ko";;
        *.xz) xz -dc "$path" > "root/lib/$i.ko";;
        *.ko) cp "$path" "root/lib/$i.ko";;
        *) exit 1;;
    esac
    echo "/bin/busybox insmod /lib/$i.ko" >>root/load
done <files
cat > root/init <<'INIT'
#!/bin/sh
set -eu
export PATH=/bin:/sbin:/usr/bin:/usr/sbin
/bin/busybox --install -s
mount -t devtmpfs devtmpfs /dev
mount -t proc proc /proc
mount -t sysfs sysfs /sys
exec >/dev/console 2>&1
trap 'dmesg | tail -80; dmesg | grep -Ei "oldfs|sysv|superblock|I/O error" || true; poweroff -f' EXIT
uname -r
. /load
for n in $(seq 1 30); do test -b /dev/vda && break; sleep 1; done
size=$(cat /sys/block/vda/queue/logical_block_size)
test "$size" -eq "$(cat /sector)"
physical=$(cat /sys/block/vda/queue/physical_block_size)
test "$physical" -eq "$(cat /physical)"
echo "GUEST_GEOMETRY logical=$size physical=$physical"
id=$(cat /format)
fs=$(cat /filesystem)
mode=$(cat /mode)
file=$(cat /file)
if grep -qw cold_readback /proc/cmdline; then
    test "$id" = sysv
    mount -t sysv -o ro /dev/vda /mnt
    cmp /expected "/mnt$file"
    cmp /expected /mnt/FROMOS.BIN
    umount /mnt
    echo "COLD_READBACK_PASS $id $size"
    trap - EXIT
    poweroff -f
    exit 0
fi
case "$id" in
    swap)
        swapon /dev/vda
        grep '^/dev/vda' /proc/swaps
        swapoff /dev/vda
        if grep '^/dev/vda' /proc/swaps; then exit 1; fi
        mkswap /dev/vda
        swapon /dev/vda
        grep '^/dev/vda' /proc/swaps
        swapoff /dev/vda
        echo "KERNEL_SWAP_PASS $id $size"
        ;;
    *)
        opts=ro
        write_opts=rw
        case "$id" in
            ofs|ffs)
                # Both Amiga formatters match the logical sector size on
                # fresh media. A 4Kn device cannot serve a 512-byte probe.
                opts="ro,bs=$size"
                write_opts="rw,bs=$size"
                ;;
            bcachefs) opts=ro,nochanges ;;
            nilfs2) opts=ro,norecovery ;;
        esac
        mount -t "$fs" -o "$opts" /dev/vda /mnt
        ls -la /mnt
        cmp /expected "/mnt$file"
        umount /mnt
        echo "KERNEL_READ_PASS $id $size"
        case "$mode" in
            journal)
                # Linux intentionally downgrades journalled HFS+ mounts.
                # Require a real downgrade, and compare all bytes on exit.
                mount -t "$fs" -o rw /dev/vda /mnt
                grep -E '^/dev/vda /mnt hfsplus ro(,| )' /proc/mounts
                cmp /expected "/mnt$file"
                umount /mnt
                echo "KERNEL_JOURNAL_RO_PASS $id $size"
                ;;
            write)
                echo "Guest mounting $id writable"
                mount -t "$fs" -o "$write_opts" /dev/vda /mnt
                echo "Guest creating $id /FROMOS.BIN"
                cp /expected /mnt/FROMOS.BIN
                echo "Guest syncing $id"
                if [ "$id" = hfs ]; then
                    sync &
                    worker=$!
                    for n in $(seq 1 20); do
                        kill -0 "$worker" 2>/dev/null || break
                        sleep 1
                    done
                    if kill -0 "$worker" 2>/dev/null; then
                        echo "HFS sync timed out inside the guest"
                        for task in /proc/[0-9]*; do
                            [ -r "$task/status" ] || continue
                            if grep -q '^State:.*D ' "$task/status" || [ "$task" = "/proc/$worker" ]; then
                                cat "$task/comm" "$task/wchan" "$task/stack" || true
                            fi
                        done
                        exit 1
                    fi
                    wait "$worker"
                else
                    sync
                fi
                echo "Guest closing $id"
                umount /mnt
                echo "KERNEL_CLOSED $id $size"
                echo "Guest checking $id read-only"
                mount -t "$fs" -o "$opts" /dev/vda /mnt
                cmp /expected "/mnt$file"
                cmp /expected /mnt/FROMOS.BIN
                umount /mnt
                echo "KERNEL_WRITE_PASS $id $size"
                ;;
        esac
        ;;
esac
trap - EXIT
poweroff -f
INIT
chmod +x root/init
(cd root && find . -print0 | cpio --null -o --format=newc --quiet | gzip -1 > ../initrd.gz)
run_guest(){
    timeout -k 5 180 qemu-system-x86_64 -machine accel=tcg -cpu max -m 1536 -smp 2 \
    -no-reboot -nodefaults -display none -serial stdio -net none \
    -kernel "packages/boot/vmlinuz-$ver" -initrd initrd.gz \
    -append "console=ttyS0 panic=-1 quiet ${1:-}" \
    -drive "file=$work/disk.img,if=none,format=raw,id=d1" \
    -device "virtio-blk-pci,drive=d1,logical_block_size=$sector,physical_block_size=$physical"
}
run_guest | tee serial.log
grep -F "GUEST_GEOMETRY logical=$sector physical=$physical" serial.log
case "$id" in
    swap)
        grep -F "KERNEL_SWAP_PASS $id $sector" serial.log
        "$out/create" --exchange disk.img "$out/$id/"*.so "$id" "$host_sector" reread.img /unused "$out/random.bin"
        ;;
    *)
        grep -F "KERNEL_READ_PASS $id $sector" serial.log
        if [[ $mode == journal ]]; then
            grep -F "KERNEL_JOURNAL_RO_PASS $id $sector" serial.log
            sha256sum -c before
        fi
        if [[ $mode == write ]]; then
            if ! grep -F "KERNEL_WRITE_PASS $id $sector" serial.log; then
                # Preserve the initial error. Distinguish a kernel remount
                # failure from damage that persists after a power cycle.
                if [[ $id == sysv ]] && grep -Fq "KERNEL_CLOSED $id $sector" serial.log; then
                    echo "Checking the closed disk with BOOT and a fresh Linux guest"
                    od -Ax -tx1 -j 512 -N 640 disk.img
                    for path in "$file" /FROMOS.BIN; do
                        if "$out/check" "$out/$id/"*.so "$id" disk.img "$out/random.bin" "$path" "$host_sector"; then
                            echo "CLOSED_DISK_READ_PASS $path"
                        fi
                    done
                    sha256sum disk.img > closed.sha256
                    run_guest cold_readback | tee cold.log
                    sha256sum -c closed.sha256
                fi
                exit 1
            fi
            "$out/check" "$out/$id/"*.so "$id" disk.img "$out/random.bin" /FROMOS.BIN "$host_sector"
        fi
        "$out/check" "$out/$id/"*.so "$id" disk.img "$out/random.bin" "$file" "$host_sector"
        ;;
esac
if [[ ${5:-} == transfer ]]; then
    echo "GUEST_TRANSFER_PASS $id 4Kn -> 512e -> 4Kn variant=${BOOT_TEST_SYSV_SELECTOR:-${BOOT_TEST_FORMAT_VARIANT:-default}}"
    exit 0
fi
echo "GUEST_EXCHANGE_PASS $id variant=${BOOT_TEST_SYSV_SELECTOR:-${BOOT_TEST_FORMAT_VARIANT:-default}} mode=$mode logical=$sector physical=$physical"
