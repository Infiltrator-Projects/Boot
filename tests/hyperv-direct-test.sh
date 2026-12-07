#!/usr/bin/env bash
# Direct test of pinned candidate; leaves boot order and firmware variables alone.
set -euo pipefail
[[ $EUID == 0 ]] || { echo "Run with sudo"; exit 1; }
rev=8e08bd5c424a51f1c631f63fbd1d5b116c71fe56
common=225e640ebed5351b1481bfbeef1a6144ca5146e7
esp=/boot/efi
dest=$esp/EFI/InfiltratorOS/BOOT
boot=$dest/BOOTX64.EFI
mod=$dest/drivers_x64/NTFS.so
for c in git gcc make ld objcopy readelf python3 openssl mokutil sbsign sbverify findmnt install; do
    command -v "$c" >/dev/null || { echo "Missing $c"; exit 1; }
done
mountpoint -q "$esp"; test -s "$boot"; test -s /System/Filesystems/NTFS.so
test -d "$dest/drivers_x64"; test -r /usr/include/efi/efi.h
mokutil --sb-state | grep -qi '^SecureBoot enabled'
work=$(mktemp -d)
trap 'rm -rf "$work"' EXIT
# Locate the key that signed the currently installed BOOT, not an arbitrary key.
cert= key=
while IFS= read -r -d '' candidate; do
    k="${candidate%.*}.key"
    [[ -r "$k" ]] || continue
    if ! openssl x509 -in "$candidate" -out "$work/candidate.pem" 2>/dev/null &&
       ! openssl x509 -inform DER -in "$candidate" -out "$work/candidate.pem" 2>/dev/null; then continue; fi
    openssl x509 -in "$work/candidate.pem" -outform DER -out "$work/candidate.der" 2>/dev/null || continue
    sbverify --cert "$work/candidate.pem" "$boot" >/dev/null 2>&1 || continue
    mokutil --test-key "$work/candidate.der" 2>&1 | grep -Eqi 'is (already )?enrolled([[:space:]]|$)' || continue
    openssl x509 -in "$work/candidate.pem" -pubkey -noout > "$work/cert.pub"
    openssl pkey -in "$k" -passin pass: -pubout > "$work/key.pub" 2>/dev/null || continue
    cmp -s "$work/cert.pub" "$work/key.pub" || continue
    cp "$work/candidate.pem" "$work/selected.pem"
    cert=$work/selected.pem; key=$k; break
done < <(find /etc /root -xdev -maxdepth 7 -type f \( -iname '*.cer' -o -iname '*.crt' -o -iname '*.pem' \) -print0 2>/dev/null)
[[ -n "$cert" && -n "$key" ]] || { echo "Cannot locate enrolled signing identity; ESP unchanged"; exit 1; }
echo "Existing BOOT signing identity verified."
fetch(){
    git init -q "$2"
    git -C "$2" remote add origin "$1"
    git -C "$2" fetch --quiet --depth 1 origin "$3"
    git -C "$2" checkout --quiet --detach FETCH_HEAD
    [[ $(git -C "$2" rev-parse HEAD) == "$3" ]]
}
fetch https://github.com/Infiltrator-Projects/Boot.git "$work/Boot" "$rev"
fetch https://github.com/Infiltrator-Projects/Libraries.git "$work/Libraries" "$common"
[[ $(git hash-object "$work/Libraries/include/infiltratr/filesystem_module_v2.h") == 90730b68a53ecf6a6e304c789501f29c17c728c7 ]]
cd "$work/Boot"
make -j"$(nproc)" COMMON_V2_INCLUDE="$work/Libraries/include" CFLAGS="-O2 -march=native -mtune=native -mgeneral-regs-only -fno-stack-protector -fshort-wchar -fno-strict-aliasing -fno-tree-loop-distribute-patterns -Wall" gnuefi > "$work/build.log" 2>&1 || { tail -n 80 "$work/build.log"; exit 1; }
sbsign --key "$key" --cert "$cert" --output "$work/BOOTX64.EFI" src/core/boot_x64.efi
sbverify --cert "$cert" "$work/BOOTX64.EFI"
python3 packaging/sign-filesystem-module.py /System/Filesystems/NTFS.so "$work/NTFS.so" --key "$key" --cert "$cert"
backup=$(mktemp -d /root/boot-v2-backup.XXXXXX)
cp "$boot" "$backup/BOOTX64.EFI"
if [[ -f "$mod" ]]; then cp "$mod" "$backup/NTFS.so"; fi
echo "Recovery copies: $backup"
# Stage both new files on the ESP before replacing either.
install -m 0644 "$work/BOOTX64.EFI" "$dest/BOOTX64.EFI.test-new"
install -m 0644 "$work/NTFS.so" "$dest/drivers_x64/NTFS.so.test-new"
cmp "$work/BOOTX64.EFI" "$dest/BOOTX64.EFI.test-new"
cmp "$work/NTFS.so" "$dest/drivers_x64/NTFS.so.test-new"
mv -f "$dest/drivers_x64/NTFS.so.test-new" "$mod"
if ! mv -f "$dest/BOOTX64.EFI.test-new" "$boot"; then
    if [[ -f "$backup/NTFS.so" ]]; then cp "$backup/NTFS.so" "$mod"; else rm -f "$mod"; fi
    exit 1
fi
sync
echo "Candidate installed; Secure Boot and existing EFI drivers unchanged."
echo "Reboot manually to test. Ubuntu's independent firmware boot entry remains available."
