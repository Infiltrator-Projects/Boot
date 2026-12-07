#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Real firmware and real independent filesystem payloads; never modifies the
# host ESP, firmware variables, physical disk, or system signing identity.
set -euo pipefail
export LC_ALL=C
cd "$(dirname "$0")/.."
ext4=${EXT4_FIRMWARE:?real EXT4 firmware module}
ntfs=${NTFS_FIRMWARE:?real NTFS firmware module}
test -s src/core/boot_x64.efi
kernel=${BOOT_V2_TEST_KERNEL:-}
overlap=${BOOT_V2_TEST_OVERLAP:-}
native_ext4=${BOOT_V2_TEST_NATIVE_EXT4:-0}
extra=${BOOT_V2_EXTRA_FIRMWARE:-}
extra_id=${BOOT_V2_EXTRA_ID:-}
maker=${BOOT_V2_EXTRA_MAKER:-}
if [[ -n "$extra" ]]; then
    [[ -s "$extra" && -f "$maker" && "$extra_id" =~ ^[A-Za-z0-9_-]+$ && ${#extra_id} -le 32 ]] || exit 2
    [[ "$native_ext4" == 0 && -z "$overlap" ]] || exit 2
fi
[[ "$native_ext4" == 0 || "$native_ext4" == 1 ]] || exit 2
if [[ -n "$overlap" && ( -n "$kernel" || "$native_ext4" == 1 ) ]]; then exit 2; fi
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
build_efi child
cc -std=c11 -Wall -Wextra -Werror tests/common_v2_esl.c src/core/common_v2_elf.c -o "$work/esl"
openssl req -new -x509 -newkey rsa:2048 -sha256 -nodes -days 2 \
    -subj '/CN=Disposable BOOT Common V2 qualification/' -keyout "$work/key.pem" -out "$work/cert.pem"
owner=d822c2b1-26aa-44a4-9b47-409ca837118f
cert-to-efi-sig-list -g "$owner" "$work/cert.pem" "$work/cert.esl"
cp "$work/cert.esl" "$work/db.esl"
"$work/esl" "$ext4" >> "$work/db.esl"
"$work/esl" "$ntfs" >> "$work/db.esl"
if [[ -n "$extra" ]]; then "$work/esl" "$extra" >> "$work/db.esl"; fi
if [[ -n "$overlap" ]]; then
    "$work/esl" "$overlap" >> "$work/db.esl"
fi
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
sign "$work/child.efi" "$work/v2child.efi"
sign src/core/boot_x64.efi "$work/BOOTX64.EFI"
sign src/drivers_x64/ext4_x64.efi "$work/ext4_x64.efi"
esp="$work/esp.img";disk="$work/disk.img"
truncate -s 64M "$esp";mkfs.fat -F32 "$esp"
mmd -i "$esp" ::/EFI ::/EFI/BOOT ::/EFI/InfiltratorOS ::/EFI/InfiltratorOS/BOOT ::/EFI/InfiltratorOS/BOOT/drivers_x64
mcopy -i "$esp" "$work/launcher-signed.efi" ::/EFI/BOOT/BOOTX64.EFI
mcopy -i "$esp" "$work/BOOTX64.EFI" ::/EFI/InfiltratorOS/BOOT/BOOTX64.EFI
for var in db dbx KEK PK; do mcopy -i "$esp" "$work/$var.auth" "::/$var.auth";done
mcopy -i "$esp" "$ext4" ::/EFI/InfiltratorOS/BOOT/drivers_x64/EXT4.so
mcopy -i "$esp" "$ntfs" ::/EFI/InfiltratorOS/BOOT/drivers_x64/NTFS.so
if [[ -n "$extra" ]]; then
    mcopy -i "$esp" "$extra" "::/EFI/InfiltratorOS/BOOT/drivers_x64/$extra_id.so"
fi
if [[ -n "$overlap" ]]; then
    mcopy -i "$esp" "$overlap" ::/EFI/InfiltratorOS/BOOT/drivers_x64/OVERLAP.so
fi
mcopy -i "$esp" "$work/BAD.so" "$work/REVOKED.so" ::/EFI/InfiltratorOS/BOOT/drivers_x64/
if [[ "$native_ext4" == 0 ]]; then
    mcopy -i "$esp" "$work/ext4_x64.efi" ::/EFI/InfiltratorOS/BOOT/drivers_x64/
fi
printf 'not trusted\n' > "$work/UNTRUSTED.so"
mcopy -i "$esp" "$work/UNTRUSTED.so" ::/EFI/InfiltratorOS/BOOT/drivers_x64/
cat > "$work/boot.conf" <<'CONFIG'
timeout 3
log_level 4
startup_diagnostics on
use_nvram false
textonly true
scanfor internal,external
dont_scan_files +,EFI/BOOT/bootx64.efi
showtools about,reboot
default_selection v2child
CONFIG
if [[ -n "$overlap" ]]; then
    sed -i 's/^timeout 3$/timeout 0/' "$work/boot.conf"
fi
mcopy -i "$esp" "$work/boot.conf" ::/EFI/InfiltratorOS/BOOT/boot.conf
# Coexistence mode tests the legacy EXT4 driver alongside native NTFS.
# Native EXT4 mode omits only the test ESP copy of the EFI driver and
# places the executable and its proof exclusively on the EXT4 volume.
mkdir "$work/tree"
printf 'existing EFI reader\n' > "$work/tree/efi-proof.txt"
extimg="$work/ext.img";truncate -s 64M "$extimg"
features=has_journal,ext_attr,resize_inode,dir_index,filetype,extent,64bit,flex_bg
features+=,sparse_super,large_file,huge_file,dir_nlink,extra_isize,metadata_csum
ntimg="$work/target.img"
if [[ -z "$extra" ]]; then
    truncate -s 64M "$ntimg"
    mkntfs -F -Q -s 512 -c 4096 -L NTFSV2 "$ntimg"
fi
printf 'Common V2 native media proof\n' > "$work/proof.txt"
if [[ -n "$extra" ]]; then
    : # The independent fixture generator receives every file below.
elif [[ "$native_ext4" == 1 ]]; then
    cp "$work/proof.txt" "$work/v2child.efi" "$work/tree/"
else
    ntfscp -f "$ntimg" "$work/proof.txt" /proof.txt
    ntfscp -f "$ntimg" "$work/v2child.efi" /v2child.efi
fi
if [[ -n "$kernel" ]]; then
    # A real EFI-stub kernel and separate initramfs, present only on the selected filesystem.
    sign "$kernel" "$work/vmlinuz.efi"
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
echo BOOT_COMMON_V2_LINUX_INITRAMFS_PASS
GUEST
    chmod +x "$work/ram/init"
    (cd "$work/ram" && find . -print0 | cpio --null -o -H newc --owner=0:0 --quiet | gzip -n) > "$work/initramfs"
    if [[ -n "$extra" ]]; then
        :
    elif [[ "$native_ext4" == 1 ]]; then
        cp "$work/vmlinuz.efi" "$work/initramfs" "$work/tree/"
    else
        ntfscp -f "$ntimg" "$work/vmlinuz.efi" /vmlinuz.efi
        ntfscp -f "$ntimg" "$work/initramfs" /initramfs
    fi
fi
if [[ -n "$extra" ]]; then
    files=(v2child.efi "$work/v2child.efi" proof.txt "$work/proof.txt")
    if [[ -n "$kernel" ]]; then
        files+=(vmlinuz.efi "$work/vmlinuz.efi" initramfs "$work/initramfs")
    fi
    bash "$maker" "$ntimg" "${files[@]}"
    test "$(stat -c %s "$ntimg")" = 67108864
fi
mkfs.ext4 -q -F -b 4096 -O "none,$features" -L EFIEXT4 -d "$work/tree" "$extimg"
truncate -s 200M "$disk"
sgdisk --clear --new=1:2048:+64M --typecode=1:ef00 --new=2:133120:+64M \
    --typecode=2:8300 --new=3:264192:+64M --typecode=3:0700 "$disk"
if [[ -n "$kernel" ]]; then
    part=3
    if [[ "$native_ext4" == 1 ]]; then part=2; fi
    uuid=$(sgdisk --info="$part" "$disk" | awk '/Partition unique GUID: / {print $4}')
    [[ $uuid =~ ^[[:xdigit:]]{8}(-[[:xdigit:]]{4}){3}-[[:xdigit:]]{12}$ ]]
    # Replace, rather than rely on precedence of duplicated configuration.
    sed -i '/^scanfor /d; /^default_selection /d' "$work/boot.conf"
    cat >> "$work/boot.conf" <<CONFIG
scanfor manual,internal,external
default_selection "Common V2 Linux trial"
menuentry "Common V2 Linux trial" {
    volume $uuid
    loader \vmlinuz.efi
    initrd \initramfs
    ostype L
    options "console=ttyS0 rdinit=/init panic=1 boot_common_v2_trial"
}
CONFIG
    mcopy -o -i "$esp" "$work/boot.conf" ::/EFI/InfiltratorOS/BOOT/boot.conf
fi
dd if="$esp" of="$disk" bs=1M seek=1 conv=notrunc status=none
dd if="$extimg" of="$disk" bs=1M seek=65 conv=notrunc status=none
dd if="$ntimg" of="$disk" bs=1M seek=129 conv=notrunc status=none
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
 -device nvme,drive=disk,serial=common-v2-test
)
run(){
    local phase=$1 limit=$2 status=0
    timeout "$limit" "${qemu[@]}" -serial "file:$work/$phase.log" || status=$?
    if [[ "$status" != 0 && "$status" != 124 ]]; then
        tail -n 100 "$work/$phase.log" >&2 || true
        exit 1
    fi
}
run enroll 45
if [[ -n "$kernel" ]]; then run boot 180; else run boot 65; fi
dd if="$disk" of="$work/after.img" bs=1M skip=1 count=64 status=none
if ! mcopy -i "$work/after.img" ::/EFI/InfiltratorOS/BOOT/BOOT.log "$work/BOOT.log"; then
    tail -n 120 "$work/"{enroll,boot}.log >&2 || true
    echo 'BOOT did not write its log under enrolled OVMF' >&2;exit 1
fi
iconv -f UTF-16LE -t UTF-8 "$work/BOOT.log" > "$work/log.txt"
cat "$work/log.txt"
tail -n 100 "$work/boot.log" || true
grep -aFq 'V2 test Secure Boot active' "$work/boot.log"
grep -Fq 'Common V2 authenticated reader: EXT4.so' "$work/log.txt"
grep -Fq 'Common V2 authenticated reader: NTFS.so' "$work/log.txt"
grep -Fq 'Common V2 module rejected: BAD.so' "$work/log.txt"
grep -Fq 'Common V2 module rejected: REVOKED.so' "$work/log.txt"
grep -Fq 'Common V2 module rejected: UNTRUSTED.so' "$work/log.txt"
if [[ "$native_ext4" == 1 ]]; then
    ! grep -Fiq "Launching 'ext4_x64.efi'" "$work/log.txt"
else
    grep -Fiq "Launching 'ext4_x64.efi'" "$work/log.txt"
fi
grep -Fq 'EFIEXT4' "$work/log.txt"
grep -Fq 'Entering main loop' "$work/log.txt"
if [[ -n "$overlap" ]]; then
    grep -Fq 'Common V2 authenticated reader: OVERLAP.so' "$work/log.txt"
    grep -Fq 'Common V2 ambiguous filesystem ownership' "$work/log.txt"
    ! grep -Fq 'Common V2 mounted volume on handle' "$work/log.txt"
    ! grep -Fiq "Launching 'v2child.efi'" "$work/log.txt"
    ! grep -aFq 'BOOT_V2_CHILD_READ_AND_RETURN_PASS' "$work/vars.fd"
else
    expected_mounts=1
    if [[ "$native_ext4" == 1 ]]; then expected_mounts=2; fi
    test "$(grep -Fc 'Common V2 mounted volume on handle' "$work/log.txt")" = "$expected_mounts"
    if [[ -n "$extra" ]]; then
        grep -Fq "Common V2 authenticated reader: $extra_id.so" "$work/log.txt"
    else
        grep -Fq 'NTFSV2' "$work/log.txt"
    fi
fi
if [[ -n "$overlap" ]]; then
    echo 'Overlapping providers rejected without mounting or launching'
elif [[ -n "$kernel" ]]; then
    grep -Fiq "Launching 'vmlinuz.efi'" "$work/log.txt"
    grep -Fq 'BOOT_COMMON_V2_LINUX_INITRAMFS_PASS' "$work/boot.log"
else
    grep -Fiq "Launching 'v2child.efi'" "$work/log.txt"
    grep -aFq 'BOOT_V2_CHILD_READ_AND_RETURN_PASS' "$work/vars.fd"
fi
dd if="$disk" of="$work/after-ext.img" bs=1M skip=65 count=64 status=none
dd if="$disk" of="$work/after-ntfs.img" bs=1M skip=129 count=64 status=none
cmp "$extimg" "$work/after-ext.img"
cmp "$ntimg" "$work/after-ntfs.img"
if [[ -n "$overlap" ]]; then
    echo 'BOOT OVMF Secure Boot ambiguous ownership rejection and unchanged media PASS'
elif [[ "$native_ext4" == 1 ]]; then
    echo 'BOOT OVMF Secure Boot native EXT4 execution, independent NTFS mount and unchanged media PASS'
elif [[ -n "$extra" ]]; then
    echo "BOOT OVMF Secure Boot native $extra_id execution, legacy EFI coexistence and unchanged media PASS"
else
    echo 'BOOT OVMF Secure Boot enrolled raw modules, EFI coexistence, NTFS execution and unchanged media PASS'
fi
