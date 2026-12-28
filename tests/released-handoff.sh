#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Real firmware and real independent filesystem payloads; never modifies the
# host ESP, firmware variables, physical disk, or system signing identity.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
out=$1
id=$2
sector=${BOOT_V2_SECTOR:-512}
[[ $sector == 512 || $sector == 4096 ]]
driver=$(echo "$out/$id"/*.so)
test -s "$driver"
module=$(basename "$driver")
test -s src/core/boot_x64.efi
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
ovmf=${BOOT_V2_OVMF_DIR:-/usr/share/OVMF}
test -s "$ovmf/OVMF_CODE_4M.secboot.fd"
test -s "$ovmf/OVMF_VARS_4M.fd"
build_efi(){
    local name=$1
    gcc -std=gnu11 -Wall -Wextra -Werror -fpic -fshort-wchar -mno-red-zone -fno-stack-protector \
        -DEFI_FUNCTION_WRAPPER -I/usr/include/efi -I/usr/include/efi/x86_64 \
        -I/usr/include/efi/protocol -c "tests/common_v2_ovmf_$name.c" -o "$work/$name.o"
    ld -nostdlib -znocombreloc -T /usr/lib/elf_x86_64_efi.lds -shared -Bsymbolic \
        /usr/lib/crt0-efi-x86_64.o "$work/$name.o" -L/usr/lib -lefi -lgnuefi -o "$work/$name.so"
    objcopy -j .text -j .sdata -j .data -j .dynamic -j .dynsym -j .rodata \
        -j .rel -j .rela -j .reloc --target=efi-app-x86_64 "$work/$name.so" "$work/$name.efi"
}
build_efi provision
build_efi handoff
cc -std=c11 -Wall -Wextra -Werror tests/common_v2_esl.c src/core/common_v2_elf.c -o "$work/esl"
openssl req -new -x509 -newkey rsa:2048 -sha256 -nodes -days 2 \
    -subj '/CN=Disposable BOOT Common V2 qualification/' -keyout "$work/key.pem" -out "$work/cert.pem"
owner=d822c2b1-26aa-44a4-9b47-409ca837118f
cert-to-efi-sig-list -g "$owner" "$work/cert.pem" "$work/cert.esl"
cp "$work/cert.esl" "$work/db.esl"
"$work/esl" "$driver" >> "$work/db.esl"
printf 'not ELF but explicitly authenticated\n' > "$work/BAD.so"
"$work/esl" "$work/BAD.so" >> "$work/db.esl"
printf 'revoked test image\n' > "$work/REVOKED.so"
"$work/esl" "$work/REVOKED.so" >> "$work/db.esl"
"$work/esl" "$work/REVOKED.so" > "$work/dbx.esl"
for var in db dbx KEK PK; do
    case "$var" in KEK|PK) esl="$work/cert.esl";; *) esl="$work/$var.esl";; esac
    sign-efi-sig-list -k "$work/key.pem" -c "$work/cert.pem" "$var" "$esl" "$work/$var.auth"
done
sign(){
    sbsign --key "$work/key.pem" --cert "$work/cert.pem" --output "$2" "$1"
    sbverify --cert "$work/cert.pem" "$2"
}
sign "$work/provision.efi" "$work/launcher-signed.efi"
kernel=${BOOT_V2_TEST_KERNEL:-}
if [[ -n $kernel ]]; then
    sign "$kernel" "$work/KERNEL.EFI"
    mkdir -p "$work/ram"/{bin,dev,proc}
    cp "$(command -v busybox)" "$work/ram/bin/busybox"
    ! readelf -lW "$work/ram/bin/busybox" | grep -q INTERP
    ln -s busybox "$work/ram/bin/sh"
    cat > "$work/ram/init" <<'GUEST'
#!/bin/sh
set -eu
b=/bin/busybox
$b mount -t devtmpfs devtmpfs /dev
exec </dev/ttyS0 >/dev/ttyS0 2>&1
trap '/bin/busybox poweroff -f' EXIT
$b mount -t proc proc /proc
$b grep -qw boot_common_v2_trial /proc/cmdline
echo "BOOT_V2_RELEASE=$($b uname -r)"
echo BOOT_COMMON_V2_LINUX_INITRAMFS_PASS
GUEST
    chmod +x "$work/ram/init"
    (cd "$work/ram" && find . -print0 | cpio --null -o -H newc --owner=0:0 --quiet | gzip -n) > "$work/initramfs"
    export BOOT_LARGE_PAYLOAD=1
else
    sign "$work/handoff.efi" "$work/KERNEL.EFI"
fi
sign src/core/boot_x64.efi "$work/BOOTX64.EFI"
esp="$work/esp.img";disk="$work/disk.img"
truncate -s 64M "$esp";mkfs.fat -F32 "$esp"
mmd -i "$esp" ::/EFI ::/EFI/BOOT ::/EFI/InfiltratorOS ::/EFI/InfiltratorOS/BOOT ::/EFI/InfiltratorOS/BOOT/drivers_x64
mcopy -i "$esp" "$work/launcher-signed.efi" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$esp" "$work/BOOTX64.EFI" ::/EFI/InfiltratorOS/BOOT/BOOTX64.EFI
for var in db dbx KEK PK; do mcopy -i "$esp" "$work/$var.auth" "::/$var.auth";done
mcopy -i "$esp" "$driver" "::/EFI/InfiltratorOS/BOOT/drivers_x64/$module"
mcopy -i "$esp" "$work/BAD.so" "$work/REVOKED.so" ::/EFI/InfiltratorOS/BOOT/drivers_x64/
printf 'not trusted\n' > "$work/UNTRUSTED.so"
mcopy -i "$esp" "$work/UNTRUSTED.so" ::/EFI/InfiltratorOS/BOOT/drivers_x64/
path=/KERNEL.EFI
case "$id" in
    cpm) path=/00/KERNEL.EFI ;;
    ofs|ffs|pfs3|sfs|sfs2) path=/EFI/BOOT/KERNEL.EFI ;;
esac
echo "Loading $id kernel from $path"
target=$work/test.img
args=("$path" "$work/KERNEL.EFI")
if [[ -n $kernel ]]; then args+=(/RAMDISK "$work/initramfs"); fi
"$out/create" "$driver" "$id" "$sector" "$target" "${args[@]}"
if [[ -z $kernel ]]; then
    "$out/check" "$driver" "$id" "$target" "$work/KERNEL.EFI" "$path" "$sector"
fi
bytes=$(stat -c %s "$target")
test "$((bytes%sector))" = 0
if [[ $sector == 4096 ]]; then
    # Keep the firmware ESP independent of the native 4Kn data namespace.
    truncate -s 67M "$disk"
    sgdisk --clear --set-alignment=1 --new=1:2048:133119 --typecode=1:ef00 "$disk"
    data_disk="$work/4kn.img"
    data_offset=1
    uuid=$(python3 tests/uefi-4kn.py "$bytes" "$data_disk")
else
    data_disk=$disk
    data_offset=65
    end=$((133120+bytes/512-1))
    truncate -s "$(((end+4096)*512))" "$disk"
    sgdisk --clear --set-alignment=1 --new=1:2048:133119 --typecode=1:ef00 \
           --new=2:133120:"$end" --typecode=2:0700 "$disk"
    uuid=$(sgdisk --info=2 "$disk" | awk '/Partition unique GUID: / {print $4}')
fi
[[ $uuid =~ ^[[:xdigit:]]{8}(-[[:xdigit:]]{4}){3}-[[:xdigit:]]{12}$ ]]
loader=$(printf '%s' "$path" | tr / '\\')
# Bind non-self-identifying layouts only to the disposable GPT partition.
expected_sysv=
case "${BOOT_TEST_SYSV_SELECTOR:-}" in
    19) option=pdp-s5-stateless; expected_sysv=16 ;;
    21) option=xenix-v7-le; expected_sysv=18 ;;
    22) option=xenix-v7-be; expected_sysv=19 ;;
esac
: > "$work/boot.conf"
if [[ $id == sysv ]]; then
    printf 'sysv_layout 01234567-89ab-cdef-0123-456789abcdef xenix-v7-be\n' >> "$work/boot.conf"
fi
if [[ -n $expected_sysv ]]; then
    [[ $id == sysv ]]
    printf 'sysv_layout %s %s\n' "$uuid" "$option" >> "$work/boot.conf"
fi
cat >> "$work/boot.conf" <<CONFIG
timeout 2
log_level 4
startup_diagnostics on
use_nvram false
textonly true
scanfor manual,internal,external
dont_scan_files +,EFI/BOOT/bootx64.efi
showtools about,reboot
default_selection "Released media handoff"
menuentry "Released media handoff" {
    volume $uuid
    loader $loader
CONFIG
if [[ -n $kernel ]]; then
    cat >> "$work/boot.conf" <<'LINUX'
    ostype L
    initrd \RAMDISK
    options "console=ttyS0 rdinit=/init panic=1 boot_common_v2_trial"
LINUX
fi
echo '}' >> "$work/boot.conf"
mcopy -i "$esp" "$work/boot.conf" ::/EFI/InfiltratorOS/BOOT/boot.conf
dd if="$esp" of="$disk" bs=1M seek=1 conv=notrunc status=none
dd if="$target" of="$data_disk" bs=1M seek="$data_offset" conv=sparse,notrunc status=none
cp "$ovmf/OVMF_VARS_4M.fd" "$work/vars.fd"
qemu=(
 qemu-system-x86_64 -machine q35,smm=on,accel=tcg -cpu max -m 1024
 -global driver=cfi.pflash01,property=secure,value=on
 # Debian's Secure Boot OVMF disables the standard memory-attribute
 # protocol by default; explicitly retain the protocol in this test VM.
 -fw_cfg name=opt/org.tianocore/UninstallMemAttrProtocol,string=no
 -display none -monitor none -net none -no-reboot
 -drive "if=pflash,format=raw,readonly=on,file=$ovmf/OVMF_CODE_4M.secboot.fd"
 -drive "if=pflash,format=raw,file=$work/vars.fd"
 -drive "file=$disk,format=raw,if=none,id=disk"
 -device isa-debug-exit,iobase=0xf4,iosize=0x04
 -device nvme,drive=disk,serial=common-v2-test
)
if [[ $sector == 4096 ]]; then
    qemu+=(
        -drive "file=$data_disk,format=raw,if=none,id=data4k"
        -device nvme,serial=storage-4kn,id=native4k
        -device nvme-ns,drive=data4k,bus=native4k,nsid=1,logical_block_size=4096,physical_block_size=4096
    )
fi
run(){
    local phase=$1 limit=$2 status=0
    timeout "$limit" "${qemu[@]}" -serial "file:$work/$phase.log" || status=$?
    echo "$phase exit $status"
    if [[ $phase == boot ]]; then boot_status=$status; else test "$status" = 0; fi
}
run enroll 60
if [[ -n $kernel ]]; then run boot 240; else run boot 80; fi
dd if="$disk" of="$work/after.img" bs=1M skip=1 count=64 status=none
if ! mcopy -i "$work/after.img" ::/EFI/InfiltratorOS/BOOT/BOOT.log "$work/BOOT.log"; then
    tail -n 120 "$work/"{enroll,boot}.log >&2 || true
    echo 'BOOT did not write its log under enrolled OVMF' >&2;exit 1
fi
iconv -f UTF-16LE -t UTF-8 "$work/BOOT.log" > "$work/log.txt"
cat "$work/log.txt"
if [[ -n $expected_sysv ]]; then
    grep -Fq "Common V2 explicit SysV partition variant=$expected_sysv" "$work/log.txt"
    grep -Fq "Common V2 probe status=0 variant=$expected_sysv" "$work/log.txt"
elif grep -Fq 'Common V2 explicit SysV partition' "$work/log.txt"; then
    echo "SysV hint applied to an unrelated partition" >&2
    exit 1
fi
head -n 35 "$work/boot.log"
tail -n 100 "$work/boot.log" || true
grep -aFq 'V2 test Secure Boot active' "$work/boot.log"
grep -Fq "Common V2 authenticated reader: $module" "$work/log.txt"
grep -Fq 'Common V2 module rejected: BAD.so' "$work/log.txt"
grep -Fq 'Common V2 module rejected: REVOKED.so' "$work/log.txt"
grep -Fq 'Common V2 module rejected: UNTRUSTED.so' "$work/log.txt"
if grep -Fq 'Common V2 allocation ' "$work/log.txt"; then echo 'Driver allocation check failed' >&2; exit 1; fi
grep -Fiq "Launching 'KERNEL.EFI'" "$work/log.txt"
if [[ -n $kernel ]]; then
    grep -aFq 'BOOT_COMMON_V2_LINUX_INITRAMFS_PASS' "$work/boot.log"
    test "$boot_status" = 0
    if [[ -n ${BOOT_V2_EXPECT_RELEASE:-} ]]; then
        grep -aFq "BOOT_V2_RELEASE=$BOOT_V2_EXPECT_RELEASE" "$work/boot.log"
    fi
    verdict=INITRAMFS_PASS
else
    grep -aFq 'KERNEL_RECEIVED_UEFI_MEMORY_MAP_AND_EXITED_BOOT_SERVICES' "$work/boot.log"
    test "$boot_status" = 33
    verdict=HANDOFF_PASS
fi
mode=Common-V2
if ! grep -Fq 'Common V2 mounted volume on handle' "$work/log.txt"; then
    case "$id" in fat12|fat16|fat32) mode=firmware-FAT;; *) exit 1;; esac
fi
if [[ $mode == Common-V2 ]]; then
    grep -Eq "Common V2 parent: .*sector=$sector " "$work/log.txt"
fi
cmp -n "$bytes" "$target" "$data_disk" 0 $((data_offset*1024*1024))
echo "$verdict $id $mode verified execution and unchanged $bytes bytes sector=$sector"
