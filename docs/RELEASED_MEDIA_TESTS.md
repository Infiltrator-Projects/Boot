# Filesystem release tests in BOOT

The [release manifest](../tests/qualified-releases.tsv) pins a Git revision, package, package SHA-256 and driver SHA-256 for each of the 46 registered profiles. Each job uses a temporary directory and freshly created images. The tests do not install BOOT, change the host's boot order or use its firmware keys.

## What the workflows exercise

- [Signed test, distribution and project kernels](../.github/workflows/released-boot.yml) first formats the default profile with its own published driver. It writes a kernel and, where applicable, an initramfs. It closes the writer, opens a fresh reader and verifies the contents. Each boot uses a new guest disk, disposable signing keys and OVMF with Secure Boot enabled. The GPT partition GUID selects the volume containing the payload.
- [Native 4 KiB sectors](../.github/workflows/qualified-4kn.yml) places the ESP and test volume on separate NVMe namespaces. The test disk has a 4 KiB protective MBR block, two GPT copies and a 4 KiB logical and physical sector size. The script compares the entire test partition after the guest exits. For Common V2 volumes it also checks BOOT's log of the parent device geometry.
- [Independent media](../.github/workflows/independent-media.yml) reads media prepared by separate tools through BOOT's ELF loader. It also formats fresh media through the release driver and extracts a file with a separate implementation. The two tests use separate images. The independent tools are test dependencies only.

The small EFI payload retrieves the memory map and exits Boot Services. The larger trials run a distribution EFI stub and a kernel compiled from the pinned Kernel source using [the test configuration](../tests/released-kernel.sh). The initramfs checks the kernel command line, records the running kernel version and powers off. The project trial requires the recorded version to match the build exactly.

The CP/M default PCW180 image holds 184,320 bytes. It uses the small signed payload in user area 00. Swap1 has no file namespace and receives format and probe tests only. A firmware FAT implementation can own a FAT volume before BOOT runs. The scripts distinguish that route from a Common V2 mount.

## Allocation lifetime

Common V2 storage owns EFI loader data pages for each live provider allocation. Allocation size, volume ownership and boundary guards are checked at release. A mismatch invalidates the storage context. This keeps temporary provider buffers separate from firmware pool allocations for file handles and menu strings. The allocator is exercised by `bash tests/host-common-v2-storage.sh` without touching firmware.

## Scope

These runs exercise the project boot manager on emulated AMD64 UEFI hardware. Success in the initramfs establishes kernel and early userspace execution. It does not establish mounting the source volume as a running operating system's root, operation of an original historical boot ROM, compatibility with every native media variant or correctness on physical machines. Signing keys only exist for the individual trial.
