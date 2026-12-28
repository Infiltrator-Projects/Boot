#!/bin/sh
# SPDX-License-Identifier: GPL-3.0-or-later
# Run only inside the disposable FreeBSD guest. The only disk attached
# by this test is an anonymous vnode backed by the exchange fixture.
set -eu
cd media
case "$1" in native|provider) origin=$1 ;; *) exit 2 ;; esac
case "$2" in write) file=$origin.img ;; verify) file=$origin-back.img ;; *) exit 2 ;; esac
test -f "$file" && test ! -L "$file"
if ! kldstat -q -m zfs; then kldload zfs; fi
zfs version
pool=QA
if zpool list -H "$pool" >/dev/null 2>&1; then exit 2; fi
root=$(mktemp -d /tmp/volume.XXXXXX)
md=$(mdconfig -a -t vnode -f "$PWD/$file")
dev=/dev/$md
active=0
cleanup(){
    if test "$active" = 1; then zpool export "$pool"; fi
    mdconfig -d -u "${md#md}"
    rmdir "$root/$pool" 2>/dev/null || true
    rmdir "$root"
}
trap cleanup EXIT
if test "$origin" = native && test "$2" = write; then
    zpool create -R "$root" -o ashift=12 -O recordsize=64K "$pool" "$dev"
    active=1
    zpool status -P "$pool"
    zpool export "$pool"
    active=0
fi
nested=EXCHANGE/the-original-operating-system-wrote-this-long-filename-to-a-native-zap.bin
for pass in 1 2; do
    if ! zpool import -d "$dev" -R "$root" -f "$pool"; then
        zdb -l "$dev" || true
        exit 1
    fi
    active=1
    zpool status -P "$pool"
    zfs list "$pool"
    test "$(zfs get -H -o value mounted "$pool")" = yes
    mnt=$(zfs get -H -o value mountpoint "$pool")
    case "$mnt" in "$root"/*) ;; *) exit 1 ;; esac
    if test "$2" = write; then
        if test "$pass" = 1; then
            if test "$origin" = provider; then cmp proof.bin "$mnt/PROOF.BIN"
            else cp proof.bin "$mnt/PROOF.BIN"; fi
            cp replacement.bin "$mnt/PROOF.BIN"
            cp keep.bin "$mnt/KEEP.BIN"
            mkdir "$mnt/EXCHANGE"
            cp created.bin "$mnt/$nested"
            dd if=driver.bin of="$mnt/EXCHANGE/sparse.bin" bs=65536 seek=3 2>/dev/null
            truncate -s 196608 sparse-ref.bin
            cat driver.bin >> sparse-ref.bin
        fi
        cmp replacement.bin "$mnt/PROOF.BIN"
    else
        cmp driver.bin "$mnt/PROOF.BIN"
        if test "$pass" = 1; then cmp created.bin "$mnt/NEW.BIN"; rm "$mnt/NEW.BIN"
        else test ! -e "$mnt/NEW.BIN"; fi
    fi
    cmp keep.bin "$mnt/KEEP.BIN"
    cmp created.bin "$mnt/$nested"
    cmp sparse-ref.bin "$mnt/EXCHANGE/sparse.bin"
    zpool scrub -w "$pool"
    test "$(zpool get -H -o value health "$pool")" = ONLINE
    zpool status "$pool" | grep -F 'with 0 errors'
    zpool export "$pool"
    active=0
done
echo "FREEBSD_PASS zfs $origin $2"
