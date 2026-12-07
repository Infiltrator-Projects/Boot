# BOOT

## Repository layout

The root contains only `.github/`, `src/`, `resources/`, `packaging/`, `docs/`, `tests/`, `Makefile` and `README.md`. Source units are grouped by purpose under `src/`: `core`, `efi`, `filesystems`, `graphics`, `compression`, `security` and `include`. Assets are grouped under `resources/`; the native installer, Debian packaging, default configuration, SBAT definitions and maintenance utilities live in `packaging/`. The on-ESP layout and release artifact names are unchanged.

BOOT is the UEFI boot manager supplied by **InfiltratorOS**. It is intended to discover and start every supported operating system installed on a computer, not to make InfiltratorOS exclusive and not to remove other operating systems or their firmware boot entries.

BOOT presents detected operating-system and loader choices from the firmware environment. The supported choices depend on the firmware, readable volumes, EFI loaders and kernel boot methods actually present. Discovery of many installations is a requirement; it must not be replaced by a hard-coded Windows/Linux/InfiltratorOS menu.

## Current implementation

The present source is a BOOT-branded UEFI application descended from an established boot-manager implementation built with GNU-EFI. The first-row operating-system menu, loader scanning, EFI launch path, Linux direct-kernel support, filesystem-driver loading and graphical presentation are implemented in `src/core/` and associated libraries.

The standard AMD64 release build produces `src/core/boot_x64.efi` and six PE/COFF EFI filesystem drivers: EXT2, EXT4, ReiserFS, ISO 9660, HFS-family and Btrfs. Drivers are built from `src/filesystems/` and installed under BOOT's dedicated `drivers_x64/` directory. BOOT retains all six existing EFI filesystem drivers. Common V2 freestanding AMD64 ELF `.so` modules are an additional, independently managed filesystem path, not a replacement for the EFI drivers. Existing readable EFI volumes retain precedence. BOOT itself discovers, authenticates, maps and mounts eligible modules at runtime; the filesystem projects own module implementation and deployment.

Both published installer paths compile the additional Common V2 loader against a pinned [Libraries](https://github.com/Infiltrator-Projects/Libraries) ABI header. The loader accepts qualified freestanding ELF payloads placed in `/EFI/InfiltratorOS/BOOT/drivers_x64/` by independent filesystem installers. A hosted Linux `.so` is not directly executable; a compatible firmware payload and explicit platform trust enrollment are required. BOOT supplies read-only UEFI Simple File System access through the same OS discovery and launch path. See [Common V2 development and evidence](docs/COMMON_V2_DEVELOPMENT.md) for qualification limits.

The default configuration in `packaging/boot.conf-sample` hides GRUB's `grubx64.efi` and the standard EFI fallback loader from BOOT's graphical list, while leaving those files and their independent firmware boot paths in place. It prefers a directly discovered `vmlinuz` kernel when available. These display rules do not limit scanning to a particular number of installed operating systems.

**Design approach: ELEGANCE.** BOOT aims for the artistic sophistication, balanced composition and meticulous finish of luxury design, not mere minimalism. Its source comments and documentation must be equally well presented without losing technical depth. The governing definition is [Engineering Philosophy](docs/PHILOSOPHY.md#elegance--the-design-approach).

BOOT ships the official InfiltratorOS artwork only. Its PNG/JPEG theme files are selected by `boot.conf` (`theme_background`, `theme_mark`, `theme_underline`, and optional `theme_logo`), not by hardcoded loader filenames. Users can replace those paths with their own PNG artwork or set them to `none`; BOOT can run without image assets. The existing `banner`, `icons_dir`, `selection_big`, `selection_small`, and font directives continue to work; no alternative themes or upstream theme bundle support is shipped.

## Repository layout

| Location | Responsibility |
| --- | --- |
| `src/core/` | EFI entry point, discovery, configuration, menus, device/driver integration and EFI loader launch; grouped core interfaces in `boot_services.h`, `boot_ui.h` and `boot_loaders.h` |
| `src/filesystems/` | Retained independent EFI filesystem drivers, with format-private declarations and layouts consolidated into their owning readers |
| `src/core/common_v2_*` | Additive freestanding ELF loader, ABI, trust, storage, namespace and UEFI volume adapters |
| `src/efi/`, `src/graphics/`, `src/compression/`, `src/security/` | Firmware support, graphics, decompression and security-related integration |
| `src/include/`, `icons/`, `fonts/`, `banners/`, `keys/` | Shared headers and bundled resources |
| `packaging/boot-native-installer.run` | Sole native source-build-and-install program for the published AMD64 `.run` |
| `packaging/` | Generic `.deb` installer and source-pinned native `.run` creation/verification |
| `tests/` | Disposable installation, NVRAM and OVMF checks |
| `.github/workflows/boot.yml` | Automatic build, packaging and publication |
| `.github/workflows/boot-regression.yml` | Separate manual regression qualification |

## Build and release

The GNU-EFI build is invoked with:

```sh
make COMMON_V2_INCLUDE=/path/to/Libraries/include gnuefi
```

Use the pinned Libraries commit and header identity recorded in the Common V2 documentation to reproduce the release build. `make gnuefi` without that include path builds the legacy EFI-only profile for comparison.

It requires the firmware development toolchain and headers, and the required tools differ between a local build and the release workflow. Building alone does **not** install BOOT or alter firmware boot order.

Published `boot-VERSION-native-installer.run` files are different: executing one is the **complete native installation operation**, not a build-only mode. It fetches a pinned repository commit, compiles using the native CPU profile, and performs installation. It can install prerequisite packages, elevate privileges, update the EFI System Partition (ESP), and modify UEFI NVRAM boot order. Its sole supported installation destination is:

```text
/EFI/InfiltratorOS/BOOT
```

The installed executable is `BOOTX64.EFI`. Reinstallation replaces the contents of BOOT's dedicated directory, including its previous configuration and all old filesystem modules; it does not remove the separate Windows, GRUB or `EFI/BOOT` firmware paths.

The generic AMD64 `.deb` supplies the prebuilt EFI executable, six EFI drivers and resources under `/usr/share/infiltrator-boot`. Its `postinst` installs them to the same fixed `/EFI/InfiltratorOS/BOOT` directory and registers BOOT first in UEFI BootOrder. It requires a mounted VFAT ESP and UEFI firmware access; it does not compile on the target host. Neither installer deploys independent `.so` modules, extracts hosted carriers or changes platform trust databases. Independent modules can be installed after BOOT. Releases contain a `.run`, a `.deb` and `SHA256SUMS`; publication alone is not production boot qualification.

## Verification and limits

Automatic `.github/workflows/boot.yml` builds, packages and publishes BOOT. `.github/workflows/boot-regression.yml` is a separate manual regression workflow; `common-v2-development.yml` provides separate development and ecosystem qualification. Publication is not gated by these regression suites and is not evidence that they ran on the published revision. The manual regression suite includes disposable ESP/NVRAM tests and OVMF menu smoke tests. Development run [45981675307](https://github.com/Infiltrator-Projects/Boot/actions/runs/45981675307) passed signed EFI/Linux boot and independent media tests at `70ac98f3`; release [v0.1.698](https://github.com/Infiltrator-Projects/Boot/releases/tag/v0.1.698) was built and published at `c873f170`, not fully requalified by that publication job. Physical hardware results remain separate.

A 22 November 2026 source-comment and documentation pass added technical contracts without changing executable C statements, firmware-variable behaviour, installer scripts or filesystem ABIs. See [Validation](docs/VALIDATION.md) for the exact comparison and automated-run evidence.

The definitive contracts, hardware coverage and precise test boundaries are maintained in [Architecture](docs/ARCHITECTURE.md), [Hardware](docs/HARDWARE.md) and [Validation](docs/VALIDATION.md). See the [documentation index](docs/README.md) and [Changelog](docs/CHANGELOG.md).


## Current documented risks

Linux native reinstallation intentionally replaces everything in BOOT's fixed directory; it does not preserve prior BOOT configuration or resources. The filesystem read and EFI allocation bugs identified in the source audit have received targeted corrections. EXT4 recovery-required volumes remain subject to the existing non-replaying read-only policy, and genuine hardware validation and targeted regression tests are still outstanding. See [Architecture](docs/ARCHITECTURE.md) and [Validation](docs/VALIDATION.md) for current behaviour and evidence boundaries.
