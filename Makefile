# Top-level GNU-EFI build graph. The standard gnuefi target delegates
# library and EFI-driver builds to subdirectories; it does not install to
# an ESP or modify NVRAM. Native installation is owned by the .run script.

BOOT_SBAT_CSV ?= packaging/boot-sbat.csv

.PHONY: all gnuefi clean
all: gnuefi
# Build the support archives before linking the application. Filesystem
# drivers are separate firmware images compiled afterwards, so building BOOT
# successfully does not by itself produce the release's driver set.
gnuefi:
	+$(MAKE) MAKEWITH=GNUEFI -C src/graphics
	+$(MAKE) MAKEWITH=GNUEFI -C src/security
	+$(MAKE) MAKEWITH=GNUEFI -C src/compression
	+$(MAKE) MAKEWITH=GNUEFI -C src/efi
	+$(MAKE) MAKEWITH=GNUEFI BOOT_SBAT_CSV="$(abspath $(BOOT_SBAT_CSV))" -C src/core
	+$(MAKE) MAKEWITH=GNUEFI BOOT_SBAT_CSV="$(abspath $(BOOT_SBAT_CSV))" -C src/filesystems all_gnuefi

clean:
	+$(MAKE) MAKEWITH=GNUEFI -C src/filesystems clean
	+$(MAKE) MAKEWITH=GNUEFI -C src/core clean
	+$(MAKE) MAKEWITH=GNUEFI -C src/efi clean
	+$(MAKE) MAKEWITH=GNUEFI -C src/compression clean
	+$(MAKE) MAKEWITH=GNUEFI -C src/security clean
	+$(MAKE) MAKEWITH=GNUEFI -C src/graphics clean
	rm -f src/include/*~
	rm -rf src/drivers_x64 src/drivers_ia32 src/drivers_aa64
