# A2X r27 Finder fixes — private maintainer review

Nineteen focused source patches for the private devkit interpreter whose ordered
source identity is **r27 51e82230**, tested on **macOS 27.2, 26B123, Intel**.
They fix observed ABI/lifetime failures while running the original Apple arm64e
Finder and Spotlight mds guests, plus one Wi-Fi daemon failure (0019). No Apple executable or framework is included or changed by this
package. The devkit, compiler, SDK, entitlements and generated hosts are excluded.

This Finder handoff is at the repository root; its files are covered by the
root `SHA256SUMS`. The parallel [Xcode handoff](xcode/README.md) has its own
build, acceptance status and `xcode/SHA256SUMS`. This Finder regression run
does not validate a combined Finder/Xcode runtime.

## System Settings links on 26B123

If About This Mac > More Info reports that no application can open the URL,
run [the registration check](tools/system-settings.sh) from the affected account.
The [repair and verification steps](evidence/system-settings-26B123.md) cover the
stale A2X registration and the native and translated URL lookups.

## Wi-Fi on 26B123

The Wi-Fi work is grouped by function under [`docs/wifi/`](docs/wifi/README.md) with matching tools under
[`tools/wifi/`](tools/wifi/README.md):

- [`docs/wifi/identity-carrier.md`](docs/wifi/identity-carrier.md) — code identity carrier: a routed `airportd`
  fails the keychain ACL `identifier "com.apple.airport.airportd" and anchor apple` (`securityd -67050`,
  `-25308`); the carrier in the x86_64 shared cache supplies the Apple original's verdict. Tools:
  `tools/wifi/identity/`.
- [`docs/wifi/airportd-variadics.md`](docs/wifi/airportd-variadics.md) — `IO8Log2`/`IO8Log`/`ASL_LOG` are private
  variadics whose `%.1f`/`%@` tail was misclassified (exit 139 every ~10 s); patch `0019`. Tools:
  `tools/wifi/airportd/`.
- [`docs/wifi/configd-eapol.md`](docs/wifi/configd-eapol.md) — 27's `EAPOLController.bundle` is arm64e-only, so
  `configd` must be routed for association not to block ~120 s. Tools: `tools/wifi/configd/`.

**Provenance:** these changes, tests and notes were developed with Codex AI
assistance. The owner performed the Time Machine Cancel test. This is a private
review handoff, not an assertion of maintainer acceptance or a public PR.

**Current acceptance, 2026-11-14:** the eighteen-patch v15 build
passed **67 expected outcomes**, including 6,000 Swift async checks and
specific failing controls for the repaired callback boundaries. The owner
confirmed fresh Finder searches and scope switching returned actual files
without crashing on v15; accessibility also observed two real file results.
The same production v15 mds process completed a **15 minute 19 second**
observation window: **20 samples, zero TASK_ID_TOKEN ports throughout**, and
no matching native callback-exception records. Total ports fluctuated rather
than continuously increasing (last sample 306). See
[current acceptance](evidence/search-status.md) and
[callback evidence](evidence/callback-boundaries.md). Earlier v9-v13 port
failures are retained as historical evidence, not presented as passing runs.

**Paused at the owner's request, 2026-11-14:** v15 is now packaged in the existing
mds A2X route and normal daemon restarts load it without a workspace program
override. Only the A2X x86_64 slice changed; both Apple ARM slices, existing
entitlements, file protection flags and Finder files were preserved. A complete
machine reboot has not been tested. The separate native `mdfind` query still
returns zero and remains **unfixed**. Temporary diagnostic builds were removed
from the active service before this checkpoint. See the
[pause record and resumption boundary](evidence/mdfind-pause.md) and
[offline route packaging instructions](docs/mds-route-packaging.md).

The prior 67-outcome regression and 15-minute port acceptance apply to the
unchanged v15 code. They do not establish a fix for empty native queries or a
new all-day/reboot soak. No nineteenth runtime patch is accepted in this update.

The repository contains only patches, test/build sources, input hashes and
sanitized evidence. **Do not upload the base devkit.** The maintainer supplies
their original r27 51e82230 devkit, native compiler and SDK locally. The build
helper rejects mismatched source inputs. No generated host, Apple binary,
framework dump, SDK, entitlement file or personal diagnostic capture is needed
in Git. The author can apply the numbered patches to their own source tree.

## Patch series

| Patch | Failure and resulting behavior |
|---|---|
| 0001 | ObjC encodings describe `std::function` layout, but its call ABI passes a caller-constructed object by address. Preserve that indirection for the verified libc++ `__value_func` encoding. |
| 0002 | Construct large non-HFA indirect results in the guest's x8 destination; avoid relocating live small-object pointers with a later byte copy. |
| 0003 | Register the already prepared typed `.cxx_destruct` IMP and the A2X-allocated class's destructor flag. This restores weak-slot cleanup and superclass/subclass destruction. Constructors remain handled by the existing A2X path. |
| 0004 | Marshal `NodeCreateNewNodeQuery`'s sixth, 32-byte aggregate argument through a typed wrapper instead of forwarding its ARM64 address as x86 registers. |
| 0005 | Give imported ObjC references ARM64 extra-inhabitant witnesses and consistently rebuild Optional, tuple and supported native nominal-container metadata. This closes the remaining TaskGroup iterator crash. |
| 0006 | Marshal the separate `NodeCreateSemanticNodeQuery` entry point's sixth, 24-byte `NodeClientContext` from the ARM64 indirect argument onto the native x86_64 stack, preserving its pointer-width third argument. |
| 0007 | Give `SIPathFilterCreate` its typed 32-byte result callback. Translate native hidden-result/context/path arguments to ARM64 x8/x0/x1 while preserving context retain/release and native callback passthrough. |
| 0008 | Carry declared C block parameter indices into the generated signature table and prepare their invoke/copy/dispose callbacks before native calls. |
| 0009 | Read sealed-code literals through their current alias, selecting each page separately while preserving real store destinations. |
| 0010 | Add measured block declarations for 15 private Spotlight queue/timer imports, including both timer callbacks, the seventh stack argument and pointer results. |
| 0011 | Bridge nested CFAllocator/Array/Set/Dictionary callback records while preserving native copy and ownership semantics. |
| 0012 | Declare the fourth-argument MDStoreOIDArrayApplyBlock visitor and its five callback arguments. |
| 0013 | Prepare blocks for eleven token queue imports, preserving distinct argument widths and status/void results. |
| 0014 | Bridge CFBag and CFBinaryHeap callback/context records with native value ownership and ordering unchanged. |
| 0015 | Prepare callbacks in retained CF runtime class records, preserving record identity and optional versioned fields. |
| 0016 | Declare four MetadataUtilities deallocator block imports so delayed native destruction calls the guest through a bridge. |
| 0017 | Prepare mdsObjectGeneralBlock and both fakelink mapping visitor blocks before native entry. |
| 0018 | Prepare registered MIG server/stub callbacks and declared function-pointer results; preserve native message dispatch policy and table identity. |
| 0019 | Type the private IO80211 logging variadics (`IO8Log2`, `IO8Log`, `ASL_LOG`) from their own format strings. Without the row, the float-blind generic arm-stack tail put a `%.1f` double into the integer sequence and the `%@` that followed read its bits as an object, stopping airportd in CoreFoundation every ~10 s (SIGSEGV fault 0x0, `__CFCopyFormattingDescription+0x1f`). Proven on the shipped r27 cd14be8c host, a user-mode minimal reproduction of the same call, and the real IO80211 framework through the interpreter; after the row the same call formats and airportd stays up. |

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

Build the unchanged negative control into a different fresh directory with
`--baseline`. To reproduce a historical prefix, add `--through-patch N` (for
example, 16 reproduces v14 before the general/mapping and MIG repairs). This
uses the same verified input and builds a complete host; it does not require
checking in old binaries or the devkit.
This host is the **macOS** flavor; Catalyst builds have not been validated.

Measured toolchain: native Clang 21 from the official Swift 6.4.2 release,
LLVM llc 22.1.8, macOS 27.2 SDK and CLT linker. The full unchanged source build
reproduces the original failures. This is not a byte-identical reconstruction
of the shipped compiler-22 host. An earlier independent five-patch reconstruction
produced identical contents in every file-backed Mach-O section; overall signed
file hashes differed with executable/signing identity. v15 has its own recorded
build and complete regression results; the prefix-16 reconstruction separately
validates the new historical-control build option.

## Run the regression suite

```sh
python3 tools/test.py \
  --host /path/to/fresh-build/a2xhost-mac \
  --baseline-host /path/to/baseline-build/a2xhost-mac \
  --previous-host /path/to/five-patch-v4/a2xhost-mac \
  --previous-search-host /path/to/six-patch-v5/a2xhost-mac \
  --previous-boundary-host /path/to/seven-patch-v6/a2xhost-mac \
  --previous-private-host /path/to/nine-patch-v7/a2xhost-mac \
  --previous-cf-host /path/to/ten-patch-v9/a2xhost-mac \
  --previous-oid-host /path/to/eleven-patch-v10/a2xhost-mac \
  --previous-remaining-host /path/to/twelve-patch-v11/a2xhost-mac \
  --previous-runtime-host /path/to/fourteen-patch-v12/a2xhost-mac \
  --previous-deallocator-host /path/to/fifteen-patch-v13/a2xhost-mac \
  --previous-dispatch-host /path/to/sixteen-patch-v14/a2xhost-mac \
  --source /path/to/fresh-build/source/src/interpreter/candidate \
  --clang /path/to/native-tools/clang \
  --swiftc /path/to/official-swift-6.4.2/usr/bin/swiftc \
  --sdk /Library/Developer/CommandLineTools/SDKs/MacOSX27.2.sdk \
  --ld-dir /Library/Developer/CommandLineTools/usr/bin \
  --output /path/to/fresh-test-output --repeat 10
```

The suite builds its own guests, ABI mocks and real-framework controls. It
requires native success, specific failures on the supplied older hosts, and
success on the repaired host. All `--previous-*` options and `--baseline-host`
are optional, but supplying them reproduces the full 67-outcome run. Their
patch counts are shown in the example; use `--through-patch` to rebuild each.
The MIG test calls the real native dispatcher on local test buffers and sends
no Mach messages. Actual Finder and Time Machine behavior remain separate
acceptance checks. Output and exit codes are saved individually.

`--previous-host` is optional and specifically verifies that the five-patch v4
candidate still fails the new semantic-query regression. The semantic mock
also has a native x86 control and checks zero/nonzero 24-byte aggregates; it
does not execute callbacks or link Apple's private query framework.

`--previous-search-host` is optional and checks the six-patch v5 negative
control for the path-filter callback. That mock checks 200 guest callbacks,
two contexts, all result fields, destination guards, native callback passthrough,
and 201 retain/release lifetimes. It does not claim to test index policy.

Eighteen-patch v15: **67 expected outcomes passed**, including all prior
controls, real CF collections/runtime class ownership, real MetadataUtilities
deallocators, general/mapping blocks, and the real native MIG dispatcher.
The newest v14 negative controls recover 360/250 faults respectively; v15
recovers zero with identical callback results. See `evidence/search-v15/`.
These tests establish the repaired boundaries; live port measurements are
reported separately and are not inferred from test success.

For a deployed test process, `tools/observe-ports.py` collects a bounded,
read-only series using Apple's `lsmp`. Run it with a native Python and the
inspection privileges needed for that PID (root for mds). It never restarts,
installs or modifies the target:

```sh
sudo /path/to/native/python3 tools/observe-ports.py \
  --pid MDS_PID --samples 13 --interval 60 --output /path/to/new-port-series.json
```

Submit fresh Finder queries and change scope during the same process lifetime.
Check both total ports and TASK_ID_TOKEN ports; a process exit invalidates the
run. Startup connection growth is distinct from sustained token accumulation.
Transient enumeration warnings are recorded, not silently discarded. The
local output includes the command path, so sanitize it before sharing.

Ten-patch v9 rerun: **40 expected outcomes passed**, including public block
and literal controls, 528 mixed-page checks, 340 private mock callback lifetimes,
a direct real Spotlight mds_execute_block control, and all prior tests. The
negative controls demonstrate why v7's passing old tests did not establish
callback completeness. Results are in `evidence/search-v9/`.

Seven-patch v6 rerun: **27 expected outcomes passed**, including the new native
control, baseline/v5 callback failures, repaired callback test and 6,000 Swift
async checks. See `evidence/search-v6/`. Live acceptance was still open at that stage.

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

The following is the earlier five-patch Finder-host trial. The v15 backend
trial and its retained Finder launcher are described separately in the current
acceptance record; these are not claimed to be the same process or deployment.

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
