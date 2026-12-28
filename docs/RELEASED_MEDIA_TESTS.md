# Filesystem release tests in BOOT

The [release manifest](../tests/qualified-releases.tsv) pins a Git revision, package, package SHA-256 and driver SHA-256 for each of the 48 registered drivers. Each job uses a temporary directory and freshly created images. The tests do not install BOOT, change the host's boot order or use its firmware keys.

## Amiga directory tests

OFS, FFS, PFS3, SFS and SFS2 keep the root file tests. Each named format also creates `/EFI/BOOT/KERNEL.EFI` and reopens it with the independent BOOT reader on both sector sizes. The firmware tests load the signed image from that directory. The initramfs stays in the volume root. These tests use freshly formatted media and do not establish compatibility with a particular release of AmigaOS.

## What the workflows exercise

- [Signed test, distribution and project kernels](../.github/workflows/released-boot.yml) first formats the default profile with its own published driver. It writes a kernel and, where applicable, an initramfs. It closes the writer, opens a fresh reader and verifies the contents. Each boot uses a new guest disk, disposable signing keys and OVMF with Secure Boot enabled. The GPT partition GUID selects the volume containing the payload.
- [Native 4 KiB sectors](../.github/workflows/qualified-4kn.yml) places the ESP and test volume on separate NVMe namespaces. The test disk has a 4 KiB protective MBR block, two GPT copies and a 4 KiB logical and physical sector size. The script compares the entire test partition after the guest exits. For Common V2 volumes it also checks BOOT's log of the parent device geometry.
- [Independent media](../.github/workflows/independent-media.yml) reads media prepared by separate tools through BOOT's ELF loader. It also formats fresh media through the release driver and extracts a file with a separate implementation. The two tests use separate images. The independent tools are test dependencies only.

The small EFI payload retrieves the memory map and exits Boot Services. The larger trials run a distribution EFI stub and a kernel compiled from the pinned Kernel source using [the test configuration](../tests/released-kernel.sh). The initramfs checks the kernel command line, records the running kernel version and powers off. The project trial requires the recorded version to match the build exactly.

The CP/M default PCW180 image holds 184,320 bytes. It uses the small signed payload in user area 00. Swap0 and Swap1 have no file namespace and receive format and probe tests only. The remaining 46 drivers can carry file payloads. A firmware FAT implementation can own a FAT volume before BOOT runs. The scripts distinguish that route from a Common V2 mount.

## Media variants

The System V driver owns eight formats. All 32 formatter inputs are
exercised with the applicable layout hints. The release tests also cover
the four OFS and four FFS modes, PFS1 and PFS2 disk types, VMFS3 and
VMFS5, four PCW formats, six HFS+ and HFSX combinations, 14- and 30-byte
MINIX V1 and V2 names, and both Power-Safe byte orders. QNX6 requires a
block at least as wide as the logical sector. The 512-byte sector suite
uses all eight QNX6 formats. The 4096-byte suite uses the two that fit.

These checks distinguish a formatter input from the detected filesystem.
For example, the CP/M timestamp choices share the two PCW probe identities.
The writer verifies the timestamp records and the MINIX superblock magic.
The firmware reader independently checks the resulting geometry, name
limit where applicable, directory entry and payload.

## Independent operating-system checks

The [Linux exchange](../.github/workflows/native-linux.yml) uses both the native formatter and the released driver. Each side writes files for the other to read, and Linux removes the newly created file before checking the filesystem. The two origins are reported separately.

The [guest tests](../.github/workflows/native-guest.yml) verify the reported logical and physical sector sizes before accessing a disk. A pass on 512e does not qualify the 4Kn case. Linux AFFS reads the nested kernel path on DOS0 through DOS5 and writes a second file on DOS0 through DOS3. The Linux driver treats the directory-cache formats DOS4 and DOS5 as read-only. The BOOT release matrix separately exercises DOS6 and DOS7. These tests provide evidence of Linux interoperability, with AmigaOS testing still required.

## Allocation lifetime

Common V2 storage owns EFI loader data pages for each live provider allocation. Allocation size, volume ownership and boundary guards are checked at release. A mismatch invalidates the storage context. This keeps temporary provider buffers separate from firmware pool allocations for file handles and menu strings. The allocator is exercised by `bash tests/host-common-v2-storage.sh` without touching firmware.

## Scope

These runs exercise the project boot manager on emulated AMD64 UEFI hardware. Success in the initramfs establishes kernel and early userspace execution. It does not establish mounting the source volume as a running operating system's root, operation of an original historical boot ROM, compatibility with every native media variant or correctness on physical machines. Signing keys only exist for the individual trial.
