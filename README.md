# A2X r27 Finder fixes — private maintainer review

Six focused source patches for the private devkit interpreter whose ordered
source identity is **r27 51e82230**, tested on **macOS 27.2, 26B123, Intel**.
They fix observed ABI/lifetime failures while running the original Apple arm64e
Finder guest. No Apple executable or framework is included or changed by this
package. The devkit, compiler, SDK, entitlements and generated hosts are excluded.

**Provenance:** these changes, tests and notes were developed with Codex AI
assistance. The owner performed the Time Machine Cancel test. This is a private
review handoff, not an assertion of maintainer acceptance or a public PR.

**Search status, 2026-11-13:** patch 0006 fixes the separately reproduced
`NodeCreateSemanticNodeQuery` argument failure. Original Finder stays alive
when searching; the owner confirmed the original search no longer crashes.
**Search result retrieval remains unvalidated:** this machine's stock r27
`mds` service repeatedly exits 139 and native `mdfind` also returns no matches.
This package does not repair or replace `mds`, rebuild an index, or claim that
search functionality is fully restored. See [search evidence](evidence/search-status.md).

## Patch series

| Patch | Failure and resulting behavior |
|---|---|
| 0001 | ObjC encodings describe `std::function` layout, but its call ABI passes a caller-constructed object by address. Preserve that indirection for the verified libc++ `__value_func` encoding. |
| 0002 | Construct large non-HFA indirect results in the guest's x8 destination; avoid relocating live small-object pointers with a later byte copy. |
| 0003 | Register the already prepared typed `.cxx_destruct` IMP and the A2X-allocated class's destructor flag. This restores weak-slot cleanup and superclass/subclass destruction. Constructors remain handled by the existing A2X path. |
| 0004 | Marshal `NodeCreateNewNodeQuery`'s sixth, 32-byte aggregate argument through a typed wrapper instead of forwarding its ARM64 address as x86 registers. |
| 0005 | Give imported ObjC references ARM64 extra-inhabitant witnesses and consistently rebuild Optional, tuple and supported native nominal-container metadata. This closes the remaining TaskGroup iterator crash. |
| 0006 | Marshal the separate `NodeCreateSemanticNodeQuery` entry point's sixth, 24-byte `NodeClientContext` from the ARM64 indirect argument onto the native x86_64 stack, preserving its pointer-width third argument. |

The standalone launcher packaging helper separately preserves the existing
Finder Info.plist dictionary and A2X route identity. This corrects our experimental
loose launcher's missing metadata; it is **not** presented as proof that the
author's normal bundle-aware route builder has the same defect.

## Remaining Swift crash: causal evidence

1. Original Finder faults at `objc_retain(0x2)` with return address
   `Finder + 0x793de0`. Its ARM code tests the node word against **1** for the
   outer empty Optional before retaining it.
2. The payload is `(offset: Int, node: FINode?)`. Darwin x86's ObjC reference
   spare values have a reserved low bit: the outer empty Optional becomes **2**;
   ARM64 expects **1**.
3. The earlier candidate adapted the tuple but left
   `TaskGroup<Element>.Iterator` pointing at the native tuple. Logging a minimal
   reproduction shows its descriptor kind `0x200` and unchanged generic
   argument while the separately resolved tuple already has guest metadata.
4. Ordinary `group.next()` passed the earlier candidate; `iterator.next()`
   reproducibly crashed at address 2. Re-instantiating the native nominal type
   through `swift_getGenericMetadata` with adapted type arguments fixes that
   exact counterexample. Witness-table arguments are preserved, not traversed
   as metadata. Native metadata/value-witness tables remain immutable.

ABI references: Swift 6.4.2
[GenericContext.h](https://github.com/swiftlang/swift/blob/swift-6.4.2-RELEASE/include/swift/ABI/GenericContext.h),
[Metadata.h](https://github.com/swiftlang/swift/blob/swift-6.4.2-RELEASE/include/swift/ABI/Metadata.h),
[MetadataValues.h](https://github.com/swiftlang/swift/blob/swift-6.4.2-RELEASE/include/swift/ABI/MetadataValues.h).
The historical weak-reference investigation used Apple's
[objc4 runtime](https://github.com/apple-oss-distributions/objc4/tree/main/runtime).

## Build from the author's devkit

Use a fresh output directory. Python 3 must run natively on the host. Supply a
directory with `clang` and LLVM 22.1.8 `llc`; symlinks are fine. The build helper
verifies the baseline source identity and the individual changed-file hashes,
copies only `candidate/` locally, checks/applies every patch, regenerates the
dispatch tables, builds the complete macOS host and ad-hoc signs that local file.
It does not install a route, modify launchd, change security settings or reboot.

```sh
python3 tools/build.py \
  --devkit /path/to/liberator-devkit \
  --output /path/to/fresh-build \
  --llvm-dir /path/to/native-tools \
  --sdk /Library/Developer/CommandLineTools/SDKs/MacOSX27.2.sdk \
  --ld-dir /Library/Developer/CommandLineTools/usr/bin
```

Build the negative control into a different fresh directory with `--baseline`.
This host is the **macOS** flavor; Catalyst builds have not been validated.

Measured toolchain: native Clang 21 from the official Swift 6.4.2 release,
LLVM llc 22.1.8, macOS 27.2 SDK and CLT linker. The full unchanged source build
reproduces the original failures. This is not a byte-identical reconstruction
of the shipped compiler-22 host. Rebuilding the patched source independently
produced identical contents in every file-backed Mach-O section; overall signed
file hashes differ with the executable/signing identity.

## Run the regression suite

```sh
python3 tools/test.py \
  --host /path/to/fresh-build/a2xhost-mac \
  --baseline-host /path/to/baseline-build/a2xhost-mac \
  --previous-host /path/to/five-patch-v4/a2xhost-mac \
  --clang /path/to/native-tools/clang \
  --swiftc /path/to/official-swift-6.4.2/usr/bin/swiftc \
  --sdk /Library/Developer/CommandLineTools/SDKs/MacOSX27.2.sdk \
  --ld-dir /Library/Developer/CommandLineTools/usr/bin \
  --output /path/to/fresh-test-output --repeat 10
```

The suite builds its own guests and two native mock callees. It runs native Swift
as a control, requires the specific baseline failures, and checks the repaired
host. The mock tests only the Node query ABI; actual Time Machine behavior is a
separate Finder acceptance check. Output and exit codes are saved individually.

`--previous-host` is optional and specifically verifies that the five-patch v4
candidate still fails the new semantic-query regression. The semantic mock
also has a native x86 control and checks zero/nonzero 24-byte aggregates; it
does not execute callbacks or link Apple's private query framework.

Six-patch v5 rerun: **23 expected outcomes passed**, including the native
semantic control, specific failures on both baseline and v4, 200 repaired
semantic calls, and the previous suite with 6,000 Swift async checks. Results
and guest hashes are in `evidence/search-v5/`. The observations below are the
earlier five-patch acceptance and are retained as historical evidence.

Observed results: 19 expected outcomes passed, including 6,000 Swift async
checks across 10 processes; 200 C++ function calls; 300 function/pair returns;
200 class constructors/destructors with strict weak errors; 100 aggregate calls;
and zero metadata-layout/identity mismatches. An independently rebuilt host also
passed the 600-check async test. See `evidence/` for sanitized records.

## Original Finder acceptance

The source-built host ran the verified original arm64e guest from the existing
Golden Gate backup. Guest SHA-256:
`e7449ccdb76778275fefba432a893f7cfd3257b13ce723d2f3a987a84e7ba85a`.
The earlier audit independently verified the selected arm64e slice's Apple
signature; this trial rechecked the unchanged guest hash.

In the same Finder process: opened directories, renamed a disposable file with
unchanged content hash, entered Time Machine and clicked Cancel (owner confirmed
normal restoration; automation observed the restored original window), and
observed Safari's Show in Finder request select the download. No diagnostic
DYLD insertion or alternate libc++ was used for this source-built Finder trial.

The **system-path Finder executable was already a route from prior setup**.
It is not being described as an untouched Apple executable. This work uses the
verified original guest, and hashes of the system executable, Info.plist and
CodeResources remained unchanged.

For a loose launcher, `tools/package-launcher.py --help` describes how to embed
the on-machine Info.plist in A2X's reserved section and reuse an existing
entitlement plist without expansion. It writes a new workspace executable only.
The author should integrate the source changes through their normal route
packaging and deployment process; no system installer is supplied here.

## Review limits

- This is a tested maintainer-review candidate, not a promise that every Finder
  path or all Swift ABI differences are solved. Long-term soak, logout/reboot
  and other macOS builds have not been validated.
- Nominal adaptation currently covers native struct/enum descriptors with the
  measured non-pack type-parameter layout. Generic classes, packs, value
  parameters and unknown flags retain existing behavior and are outside scope.
- The destructor flag uses the measured private x86 objc4 layout on 26B123;
  the maintainer must review portability before supporting another runtime.
- The original interpreter already contains other compatibility mechanisms,
  including `swift_xi.c`; this series does not audit or expand those mechanisms.
- No Apple/NVIDIA binaries, full devkit, personal raw logs, entitlements,
  credentials, EFI contents or security-setting changes are included.

Keep this handoff private and share it only with the maintainer. Review and
maintainer integration are still required before general distribution.
