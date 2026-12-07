# Additive Common V2 filesystem support

BOOT retains its original rEFInd-derived EFI driver loader and all six filesystem
drivers. Common V2 `.so` support extends this path; it does not replace the existing EFI files. The additional AMD64 path is compiled by setting
`COMMON_V2_INCLUDE` to the pinned Libraries include directory. The generic package and native installer now compile this path against the pinned
headers. A legacy build without the include directory remains available for regression
testing; it must not be represented as a Common V2 release.

## Architecture and implemented source

The consolidated implementation has six C units and three headers. The freestanding ELF mapper and SHA-256 trust primitives share `common_v2_elf.c`; memory and storage contracts share `common_v2_memory.c`; canonical ABI validation and namespace handling share `common_v2_module.c`. Firmware trust and memory adapters share `common_v2_uefi.c`, device I/O remains in `common_v2_uefi_storage.c`, and discovery and volume publication share `common_v2.c`. `common_v2_core.h` is the portable boundary; `common_v2.h` adds the canonical ABI; `common_v2_internal.h` adds firmware types. The existing EFI drivers and all test cases remain. Qualification of this consolidation requires its own run.

- Exact raw ELF AMD64 SysV loader, relative relocations, bounded segments,
  immutable descriptor/group checks, V2-only public export, and verified
  page permissions. Unsupported dynamic features fail closed.
- SHA-256 integrity verification of the exact input bytes against explicitly
  enrolled raw SHA-256 entries in the platform's authenticated `db`
  variable; matching `dbx` entries revoke permission. Both databases must
  be readable and authenticated, and Setup Mode must be disabled. This is
  not an Authenticode PE digest or MOK-only trust. An adjacent checksum is
  not authority. Firmware trust enrollment is not automatic.
- Discover the raw freestanding ELF files in the existing `drivers_x64/`
  directory, derive the expected canonical format identifier from their
  names, and keep a sorted boot-session registry. A hosted Linux carrier
  with an embedded `.infiltrator_boot` section is not directly executable;
  its qualified payload must be extracted during installation.
- Generic, bounded partition-relative Disk I/O; verify media identity and
  derive physical geometry from the exact parent device path because UEFI
  requires partition physical-geometry fields to be zero. Unknown parent
  geometry and unsupported virtual device paths are rejected.
- Read-only UEFI Simple File System publication after existing EFI bindings
  have had first refusal. Generic V2 PROBE, MOUNT, STAT, LIST and READ are
  required, and a successful root-directory stat is required before SFS
  registration. All eligible providers are probed before a native mount;
  overlapping successful claims are rejected rather than choosing an arbitrary
  owner. The existing scanner and launch path consume the resulting EFI
  protocols; no new format-specific code is present.
- File/directory path conversion, independent per-open positions, directory
  buffer-size retry, file and filesystem information, explicit mutation
  rejection and unmount/handle cleanup. CORE lacks physical allocation and
  timestamps: those EFI metadata values are left unknown (zero).
  Where a provider exposes links through CORE and METADATA.READLINK, the
  namespace adapter resolves relative and absolute targets with bounded hops,
  root confinement and UTF-8 validation. Providers without a suitable link
  facility cannot claim generic link resolution.
- Common V2 modules execute natively with firmware privileges. Signature
  trust and mapping checks are not process isolation: arbitrary faults in
  authenticated code cannot in general be contained by this loader.

## Validation and release boundaries

Development CI pins Libraries commit
`225e640ebed5351b1481bfbeef1a6144ca5146e7` and verifies its canonical ABI
header Git blob `90730b68a53ecf6a6e304c789501f29c17c728c7`. The host test
fixtures validate specific code contracts, not real filesystem bootability.
The development workflow compiles the firmware adapters with GNU-EFI and
links the feature-enabled BOOT alongside the original six EFI drivers.
Its actual run result is authoritative; the existence of a workflow or a
test does not prove it passed.

## Installation contract

Both BOOT installers replace the entire fixed BOOT EFI directory, removing
all existing files, including independent filesystem shared objects. Neither
installer scans /System/Filesystems, extracts a carrier, copies a firmware
.so, or installs a module-management tool. The original six EFI drivers
remain part of BOOT. Independently managed firmware modules can subsequently
be deployed to /EFI/InfiltratorOS/BOOT/drivers_x64/ by their own installation
mechanism. BOOT dynamically discovers and authenticates these modules at
runtime; their absence must not prevent the existing EFI driver path.
The host carrier verifier is retained solely for optional compatibility
testing and is not packaged. Neither installer changes platform trust
databases. A hosted package signature or MOK alone does not authorize raw ELF.

## Evidence and outstanding qualification

Development runs [45942919452](https://github.com/Infiltrator-Projects/Boot/actions/runs/45942919452)
and [45943021441](https://github.com/Infiltrator-Projects/Boot/actions/runs/45943021441)
both completed with all 26 jobs successful (25 providers and the BOOT
host/firmware job). These results apply to the respective tested revisions,
not automatically to later commits.

The independent EXT4 and NTFS firmware payloads passed real disposable-media
tests through the BOOT ELF mapper, descriptor, storage host and callbacks at
512 and 4096-byte logical sector sizes. Independent media fixtures for EXT2,
EXT3, Btrfs, XFS, FAT12, FAT16, FAT32, HFS, HFSPlus, exFAT, Minix and BFS also
passed. These tests cover actual namespace reads and unchanged media, not
every filesystem feature.

The signed EFI child and signed Linux EFI-stub kernel plus independent
initramfs executed from native NTFS under enrolled Secure Boot OVMF, with
the original EXT4 EFI reader coexisting. Authenticated malformed, revoked,
and untrusted modules were rejected. The overlapping-claim fixture passed
without mounting the ambiguous native partition or launching its child.
Both BOOT packaging safety tests passed. The OVMF fixture explicitly retains
the standard memory-attribute protocol; production BOOT still rejects native
execution without enforceable permissions.

The expanded matrix includes exact owning-repository source revisions,
independent AMD64 firmware payloads, the actual release-target carrier
section, authenticated extraction and BOOT native ELF execution. The
successful [27-provider run 45947669658](https://github.com/Infiltrator-Projects/Boot/actions/runs/45947669658)
had 28 passing jobs, including signed native OMFS EFI and Linux boot from
independently formatted media. The [29-provider run 45954781822](https://github.com/Infiltrator-Projects/Boot/actions/runs/45954781822)
had 30 passing jobs; it added SysV and HPFS byte-authored media tests and
carrier verification. Independent vintage-media and actual signed boot
qualification for these two providers are still outstanding.
The QNX4, OMFS, QNX6, SysV and HPFS carrier checks exercise their development
carrier targets, not published installable Debian packages.

UDF has passed independent genisoimage UDF 1.02 media qualification and
hosted/firmware fixture and sanitizer tests at revision
`e2faadccedd561e152c2fa37e7856628ed7bfab1`
([provider run 45955129622](https://github.com/Infiltrator-Projects/Filesystem-UDF/actions/runs/45955129622)).
The expanded [30-provider run 45955194121](https://github.com/Infiltrator-Projects/Boot/actions/runs/45955194121)
completed successfully, including signed EFI and Linux kernel execution
from independently generated UDF. The [31-provider run 45956010219](https://github.com/Infiltrator-Projects/Boot/actions/runs/45956010219)
completed with all 32 jobs successful, including the ReiserFS carrier
and native fixture.

Three additional independent development readers have passed their owning
repositories' hosted and freestanding tests:
[Fosfat](https://github.com/Infiltrator-Projects/Filesystem-Fosfat/actions/runs/45972231768),
[ADFS](https://github.com/Infiltrator-Projects/Filesystem-ADFS/actions/runs/45972969338),
and [BeFS](https://github.com/Infiltrator-Projects/Filesystem-BeFS/actions/runs/45972578631).
ADFS also passed recursive namespace reads on independently sourced
Acorn E, E+, F and F+ hardware images with unchanged image hashes.
Fosfat and BeFS evidence currently uses byte-authored fixtures. The
[34-provider matrix](https://github.com/Infiltrator-Projects/Boot/actions/runs/45973011411)
pins the three development revisions for native ELF, carrier, and BOOT
namespace tests; its final result remains authoritative. No signed boot
claim is made for these three providers.

Structural ELF, carrier and fixture tests are not equivalent to
independently formatted media or signed EFI and Linux boot qualification.
Each result is specific to the pinned source revision and admitted
read-only filesystem profile. Original EFI drivers remain available
and retain precedence.

Automatic `.github/workflows/boot.yml` builds, packages and publishes BOOT. `.github/workflows/boot-regression.yml` is a separate manual regression workflow; `common-v2-development.yml` provides separate development and ecosystem qualification. Publication is not gated by these regression suites and is not evidence that they ran on the published revision. The latest published v0.1.698 at `c873f170` completed [build/package/publication run 45988242754](https://github.com/Infiltrator-Projects/Boot/actions/runs/45988242754); it did not execute the complete regression suite. [Development run 45981675307](https://github.com/Infiltrator-Projects/Boot/actions/runs/45981675307) succeeded at `70ac98f3` and remains revision-specific evidence.

Further work includes remaining independent providers, complete real-media and boot coverage, the InfiltratorFS 0.20 production adapter, firmware-exclusive write ownership and durability (the path remains read-only), and physical/release qualification. Swap has no file namespace and is not an OS boot reader. Documentation-only repositories cannot be counted as working filesystem implementations. No old InfiltratorFS format or experimental format-20 prototype is a substitute for a production 0.20 implementation.

## Main-based compatibility trial

The optional UEFI Memory Attribute Protocol is removed from the native ELF firmware adapter. Standard EfiLoaderCode allocation and existing ELF validation are used. Secure Boot disabled permits structurally valid raw ELF. For explicit local qualification, a module hash can be compiled into BOOT before the existing native installer signs BOOT; the module itself is unchanged and does not require new signing or firmware enrolment. The current independent raw db path is retained. This trial's explicit BOOT_TEST_NTFS option selects only the installed NTFS carrier and preserves the normal installer behaviour when unset. The local hash mechanism does not establish an independent provider update workflow; that remains to be designed after successful runtime testing. Hardware page permissions are not asserted. Hyper-V and signed firmware results are not yet established for this revision.

Hyper-V qualification confirmed NTFS.so loading with Secure Boot enabled. The firmware reported 512-byte logical sectors and a zero physical-sector ratio, blocking read-only storage setup. The read-only adapter now uses the logical sector as effective read granularity when physical geometry is unavailable or unusable; it still validates the exact parent, partition bounds and media identity. The value is not a claim about underlying physical hardware, and no write support is enabled. The corrected storage path requires a further Hyper-V test.
