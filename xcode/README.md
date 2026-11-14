# Xcode on A2X r27: maintainer review

Experimental A2X repairs and evidence for unmodified Xcode 27.2 (27B52), tested on Intel macOS 27.2 (26B123). This directory is independent of the Finder patch series at the repository root. The two series have **not** been merged or jointly validated.

Developed with Codex AI assistance. The owner performed the earlier Xcode window interaction and normal-quit checks. This is a private review package, not an upstream release or a completed system deployment.

## Paused checkpoint: v45

Paused at the owner's request on 2026-11-14. See [`pause-state.json`](pause-state.json) for exact evidence, open findings and the resume sequence. No further repair or runtime testing is scheduled. The latest candidate is **not installed**. Neither official Apple sample completed a full build, and no resulting application launch was accepted. Earlier v43 AppleALC/GUI successes below remain historical evidence only.

## What to review first

1. `patches/tlv-preserving-source.patch`: the runtime-owned TLV helper must retain the ARM TLV register convention before generic ABI selection.
2. `patches/bundle-owner-source.patch`: nested frameworks must resolve resources through their innermost owning bundle.
3. `work/header-code-layout.py`: experimental binary-patch code must stay outside the mutable Mach-O header page. This repairs the layout of our previous candidate; it is not evidence of the same layout defect in an unmodified upstream source build.
4. `patches/foundation-collections-source.patch`: pass the four legacy Foundation map/hash constructor callback records using the real native aggregate ABI, wrapping only function fields.
5. `long-double-bridge.c`, its `work/*.inc` helpers and `patch-runtime-r27.py`: the cumulative experimental implementation, including the earlier ObjC, Swift and loader repairs.

The three files under `patches/` are source-equivalent diffs for maintainer review. The new `foundation-collections-source.patch` passed a dry-run against the pinned source, but a complete rebuilt source runtime has not been validated. The cumulative binary-patch implementation is provided for review and reproduction; it is **not** a completed source port of every repair. Do not apply hard-coded offsets to another runtime version.

## Current acceptance

| Scope | Observed result |
|---|---|
| v45 Foundation collections | 88 focused checks passed, matching the native control. Previous v44 ARM control failed at the incorrectly marshalled callback address. |
| v45 regressions | 28 normal cases and two expected unsupported-half refusals passed; native Optional checks passed. |
| Official Food Truck | Build exit 74: package manifest compilation reached linking, then x86_64/arm64 PackageDescription mismatch. No complete app. |
| Official DocumentBasedApp | Build exit 65: SwiftBuild generated a null import call while creating the build description. No complete app. |
| Earlier v38 Xcode GUI | Owner confirmed tab interaction improved and normal quit; real exit status 0. |
| v43 ABI fixtures | 27 ordinary cases passed plus two expected unsupported-half rejections; 111 native Optional checks passed. |
| v43 dynamic library paths | All 9 cases passed, including caller-relative and threaded loads. |
| TLV fixture | Previous v39: 6,144 register failures. v42 and v43: 86,008 checks, 2,048 cold/hot calls across 8 threads, zero failures. |
| Swift compiler | Original Swift frontend `--version` exited 0 after the TLV fix. This is not a Swift application build. |
| AppleALC alc-verb | Original project target compiled and linked with Xcode's Clang and ld; exit 0, x86_64 artifact recorded. |
| Full AppleALC | Complete build and packaging passed, xcodebuild exit 0 in 464.34 seconds. AppleALC.kext, AppleALCU.kext, alc-verb and ResourceConverter are x86_64; archive CRC passed; tracked source unchanged. |
| v43 GUI | Owner confirmed the AppleALC source editor displayed a file and normal Cmd-Q; actual process exit 0. The GUI Build button was not tested. |
| Simulator / indexing | Not accepted. CoreSimulator service errors remain. |
| Live installation | None for these Xcode candidates. Apple application code, frameworks, EFI and security settings were not modified. |

The AppleALC checkout is official commit `ff01db21749271916d44605503499ceaa61d94b2`. The original minimum macOS 10.5 setting is rejected by Xcode 27, so the test uses the ordinary command-line project setting `MACOSX_DEPLOYMENT_TARGET=12.0` and `CODE_SIGNING_ALLOWED=NO`. No source workaround was applied. The resulting alc-verb was not executed against audio hardware and no kext was loaded. Full-build artifacts and their hashes are recorded in `evidence/applealc-v43-full-artifacts.json`; the binaries remain local.

## Root-cause evidence

### Foundation callback-record aggregates

In the actual Food Truck preparation crash, an ARM caller passed pointers to 48-byte key and 24-byte value callback records. The generic native door placed integer arguments and copied guest stack words where x86_64 Foundation expected by-value records. Its value-retain callback became guest stack word 4, exactly matching the native fault PC. v45 copies the original records, converts function fields with the existing callback adapter and invokes the original Foundation constructor through its exact native C type. The not-a-key marker, NULL/native callbacks, capacity, zone argument and ownership remain intact. The fixture covers 6 map and 4 hash configurations, including WithZone with a NULL zone; it does not invoke description callbacks or test a non-NULL custom zone.

`--foundation-collections` enables the repair. Bounded optional collection tracing uses `A2X_COLLECTION_TRACE=1`. See `evidence/foundation-collections-root-cause.json`.

### Runtime-owned TLV calls

The real Swift compiler kept x2 live across two TLV accesses. The runtime helper had no symbol name and entered the unnamed Swift ABI path, changing x2 from 54 to 1 and then a stack address. That value became a SmallVector capacity request. The helper now runs before generic ABI selection, uses the original TLS allocator, and updates only guest x0. Guest register/vector state and the original allocation lifetime remain intact.

Darwin's reference implementation saves the argument registers around TLV allocation: [threadLocalHelpers.s](https://github.com/apple-oss-distributions/dyld/blob/main/libdyld/threadLocalHelpers.s). The bounded fixture uses normal register values and thread-local storage, and checks cold and warm calls.

### Nested bundle ownership

`bundle_dir_of` used the first `.framework/` occurrence. SWBCore lives inside `SwiftBuild.framework/.../SWBBuildService.bundle/.../SWBCore.framework`; A2X therefore returned the outer SwiftBuild bundle. The requested build specifications exist in the inner Resources directory. Selecting the deepest owning bundle fixes lookup without supplying replacement resources or suppressing missing-spec errors. The real build then reached Clang and ld.

### Header-page protection

Swift guest entry registration changes the first page from RX to RW and finally R. Our v38 candidate had placed executable continuation stubs at 0xea0..0xfe0 on that page. The bytes were intact when execution faulted. v39 and later move all eleven stubs to 0x26a0..0x27e0, declare a code section beginning at 0x1000, and account for the section-index changes in 22 existing symbols. The header remains read-only. The same original build service then exited 0 in the standalone preflight.

### Earlier cumulative changes

The candidate also retains caller-relative dlopen resolution; two-way native x87/ARM long-double conversion; typed ObjC exceptions; half-storage and empty-C++ aggregate handling; packed ivars; category metadata; stable method encodings; typed dynamic IMP/x8 indirect returns; realized-class metadata; typed destructors; Swift Optional<Array> async termination; receiver block-probe cost reduction; and the measured 32,768-slot call-plan cache. These need maintainer integration review as a set. A larger cache is not a claim of native-equivalent performance.

## Rebuild without uploading the base

The maintainer already has the base. `baseline.json` records the exact unsigned-host and source-input SHA-256 values. The builder rejects another host or `a64i.h` before compiling. Supply the original header directory and existing runtime entitlements locally. No private header, entitlement, compiler, SDK, original host, generated host or Apple binary is stored here.

From this directory, using native Python 3 and a working compiler:

```sh
python3 build-candidate.py \
  --input-runtime /path/to/original/a2xhost-mac.unsigned \
  --a64-header-dir /path/to/liberator-devkit/src/interpreter/candidate/interp \
  --entitlements /path/to/existing/runtime-entitlements.plist \
  --compiler /path/to/clang --sdk /path/to/MacOSX.sdk \
  --candidate-label review-v45 --diagnostic \
  --trace-assertions --cache-bridge-dispatch --caller-relative-dlopen \
  --realized-class-names --objc-destructors --trace-fatal-registers \
  --swift-async-optionals --receiver-block-probe --trace-plan-cache \
  --plan-cache-slots 32768 --separate-header-code --trace-native-abort \
  --preserve-tlv-registers --bundle-owner-paths --foundation-collections
```

This produces workspace files only. The published builder differs from the tested development builder only in explicit private-input/tool paths and their validation; `long-double-bridge.c` includes the externally supplied header by name. Local reproduction results are recorded separately.

Run the supplied focused tests after rebuilding:

```sh
python3 test-focused.py \
  --candidate candidate/review-v45/a2xhost-mac-repaired-diagnostic \
  --compiler /path/to/clang --sdk /path/to/MacOSX.sdk
```

The existing focused script rebuilds and runs the TLV fixture and the nested-bundle path tests. For the new Foundation fixture, build `work/fixture/foundation-collections.m` with `-arch arm64 -O1 -framework Foundation`, then launch it through the candidate with `A2X_GUEST` and `CFProcessPath` set to the fixture path. Build a separate `-arch x86_64` copy as the native control. Exact observed outputs and tested hashes are in `evidence/foundation-collections-v45-results.json` and `evidence/foundation-collections-baseline-results.json`. The larger 29-case suite's result record is included as historical validation evidence; this package does not contain every fixture from that suite. The new 30-case v45 result is also included. The portable v45 packaging was statically checked but not rebuilt or rerun after the pause request; published reproduction records from v43 remain labeled as historical.

To check the three source diffs, run `patch --dry-run -p1 -d /path/to/devkit/src/interpreter/candidate < patches/NAME.patch` against the hashes in `baseline.json`. Apply them to a separate source copy for integration. They are not an instruction to patch Apple programs.

## Build-process test routing

The live kernel dispatcher continues to select the installed original runtime. For the alc-verb experiment, a workspace-only posix_spawn interposer selected the candidate for ordinary ARM64 macOS build tools, preserving argv, file actions and attributes and supplying fresh dispatcher environment paths. The log confirmed the candidate for SWBBuildService, Clang and ld and recorded zero wait statuses. Native processes were passed through. Four normal routing controls passed.

The first full-project attempt was canceled after the normal resource script had exited 0: full process tracing generated more than 24 MB of child-process output, and the build-service sample was occupied encoding output records. The completed full-project run retained only the candidate-boundary receipts. The canceled run is not counted as a pass.

The original v43 routing harness is test infrastructure, not the system repair or a transparent replacement for every launch path. Its environment-only mode does not cover cleaned environments. For the official v45 tests, a separate workspace test copy links the router directly and covers both posix_spawn and execve; actual paths confirmed the same candidate for xcodebuild, swift-driver, swift-frontend, Clang and ld. No stripped environment keys were restored and spawn/security attributes were preserved. This still does not establish launchd/XPC coverage. See `test-tools/README.txt` and `evidence/process-test-manifest.json`. No production installer is included.

## Evidence and privacy

Evidence uses `$WORKSPACE`, `$XCODE_APP` and `$USER_HOME` placeholders. Original log hashes identify local captures; full captures and private paths are omitted. A hash of an original log does not claim the sanitized JSON is that log. Historical acceptance is labeled by candidate version. The bundle excludes the private Liberator devkit and its Apple/NVIDIA binaries, raw disassembly dumps, personal crash reports, credentials and unrelated Finder changes.
