#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# Build a small EFI stub from Infiltrator-Projects/Kernel for disposable VMs.
# No modules, installation, signing key reuse or host boot changes.
set -euo pipefail
cd "$1"
export ARCH=x86_64
export KBUILD_BUILD_USER=qualification KBUILD_BUILD_HOST=boot
export LOCALVERSION=-infiltratoros-fs-trial
make tinyconfig
opts=(64BIT PRINTK BUG MULTIUSER POSIX_TIMERS FUTEX SHMEM TMPFS SYSFS PROC_FS
      TTY SERIAL_8250 SERIAL_8250_CONSOLE UNIX98_PTYS
      PCI PCI_DIRECT ACPI EFI EFI_STUB BLK_DEV_INITRD RD_GZIP
      BINFMT_ELF BINFMT_SCRIPT DEVTMPFS DEVTMPFS_MOUNT BLOCK
      X86_LOCAL_APIC X86_IO_APIC X86_X2APIC HIGH_RES_TIMERS
      FILE_LOCKING)
for symbol in "${opts[@]}"; do scripts/config --enable "$symbol"; done
scripts/config --disable LOCALVERSION_AUTO
make olddefconfig
for symbol in 64BIT PRINTK TTY SERIAL_8250_CONSOLE EFI_STUB ACPI BLK_DEV_INITRD RD_GZIP BINFMT_ELF BINFMT_SCRIPT DEVTMPFS PROC_FS; do
    grep -qx "CONFIG_$symbol=y" .config || { echo "::error::Missing CONFIG_$symbol"; exit 1; }
done
make -s -j"$(nproc)" bzImage
mkdir -p "$2"
cp arch/x86/boot/bzImage "$2/kernel.efi"
cp .config "$2/kernel.config"
make -s kernelrelease | tee "$2/kernel.release"
git rev-parse HEAD > "$2/kernel.source"
(cd "$2" && sha256sum kernel.efi kernel.config kernel.source kernel.release | tee SHA256SUMS)
