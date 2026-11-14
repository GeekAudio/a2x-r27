# Finder search and mds callback acceptance

Measured on macOS 27.2 / 26B123, Intel, r27 source identity 51e82230.

## Current checkpoint: persistent v15, investigation paused

The owner requested a push and pause on November 14. v15 is now in the existing
mds A2X route; ordinary service starts loaded it at 09:58:50 UTC and again at
10:23:28 UTC after temporary diagnostics were removed. The two Apple ARM
slices and all existing entitlement keys are unchanged. No system Finder,
launch plist, index configuration or security setting was edited. Full-machine
reboot validation is still outstanding. Native `mdfind` remains empty.
See [the pause record](mdfind-pause.md) for the precise evidence and limitations.

## Earlier acceptance: v15, November 14, 09:19–09:35 UTC

All eighteen patches rebuilt from verified r27 51e82230 source. The complete
suite passed 67 expected outcomes, including 6,000 Swift async checks. Native
controls pass, designated older hosts fail at the expected boundary, and v15
passes with zero recovered faults in each callback fixture. The new
`--through-patch 16` build option was also exercised from fresh inputs; it
reproduced 360 general/mapping faults and 250 MIG dispatch faults independently
of the previously saved v14 executable. Sanitized records are in `search-v15/`.

The owner explicitly confirmed fresh search results without a crash on v10
and v13. At 09:19:00 UTC the production v15 mds host (no diagnostic
instrumentation) replaced the bounded diagnostic host for one controlled
launch. PID 40142 uses the original Apple mds guest, the same 19 entitlement
keys, and no diagnostic DYLD insertion or alternate libc++. The owner then
confirmed a different known-existing filename and a scope switch returned
actual files without a crash. Accessibility observed the current Downloads
search with two real files. See `search-v15/finder-acceptance.json`.

**Bounded port acceptance passed:** 20 inventories for the same PID from
09:19:25.674 to 09:34:44.414 UTC (918.740 seconds). All reported zero
TASK_ID_TOKEN ports. After startup, warning-free counts fluctuated between
280 and 331, ending at 306; there was no sustained accumulation. Selected
warning-free samples are shown below; all 20, including six enumerations with
warnings, are preserved in `search-v15/port-observations.json` and
`search-v15/port-observations-extended.json`.

| UTC time | Ports | TASK_ID_TOKEN ports |
|---|---:|---:|
| 09:19:25 | 156 | 0 |
| 09:20:25 | 303 | 0 |
| 09:23:26 | 331 | 0 |
| 09:28:26 | 311 | 0 |
| 09:31:27 | 281 | 0 |
| 09:34:44 | 306 | 0 |

A native log query covering the full runtime window returned zero matching
CI exception or OS_REASON_PORT_SPACE records. A separate early unfiltered
read observed over 13,000 records from this PID, so the process was actively
logging rather than simply absent from the log store. The same process was
still running at 09:35:28 UTC, beyond the earlier roughly 15-minute failure
window. Runtime host hash still matched the packaged candidate built from the
regression-tested host.
Live enumeration can race port changes, so these counts are not an exact
quiescent inventory. This evidence is a finite observation, not a promise of
all-day, logout/reboot or other-build stability. Summary:
`search-v15/live-acceptance.json`.

The original Apple Finder guest and the other chat's existing Finder identity
launcher were retained. This v15 trial updates the mds backend; it must not be
misread as a new deployment of the common v15 host into that separate Finder
launcher. The existing Finder launcher retains the semantic-query search fix.

During this earlier acceptance, the runtime used a one-launch diagnostic
program override, **not a persistent installation**. A subsequent daemon launch
would have used the older installed route. At that point, no Apple executable,
launch plist, framework, index cache or security setting was edited. Original
guest and system-route hashes matched the earlier baseline recorded in
`search-v15/system-integrity.json`. The later persistent A2X route update is
documented separately in the current checkpoint above.

Native mdfind still returned zero for the existing QQ filename query during
v15. That client-path discrepancy remains open and is not described as fixed
by Finder UI acceptance. No index reset or fabricated result was used.

## Historical trial: v9, November 14

The ten-patch host was selected for one launch of the original mds guest via
launchctl's diagnostic program override. PID 16483 actually ran the workspace
source-built host. Existing mds entitlements were preserved exactly (19 keys).
No system Finder, system launch plist, Apple framework, index configuration or
security setting was edited. The override is temporary and is not a persistent
installation; later daemon starts revert to the installed route.

The owner reported **search is working**. Accessibility then observed the
running original Finder guest in a Downloads search for `qq`, with two real
results: QQ_7.0.3_261103_01.dmg and a Markdown document. This is a real UI
acceptance observation, not a synthetic mock result. Native mdfind and the
separate MDQuery helper still returned zero; that discrepancy remains open.

Port acceptance **failed**. Root lsmp samples for the same PID recorded:

| UTC time | Ports | TASK_ID_TOKEN ports |
|---|---:|---:|
| 08:10:59 | 1,961 | 1,640 |
| 08:11:59 | 124,603 | 124,286 |
| 08:13:01 | 132,283 | 131,991 |

Enumeration emitted transient invalid-port warnings while the live table
changed; these measurements are not a claim of a quiescent exact inventory.
The growth and native exception logs establish the remaining failure. A
60-second log read reached its 30,000-record cap. The dominant remaining guest
address was mds+0x13b9ac, a callback thunk tail-calling NSZoneMalloc. Additional
addresses +0x1997c/+0x199c8 implement equality/hash callbacks. Nested C callback
structures are the next causal path to inspect; no speculative live patch for
that path is included in this handoff.

The complete v9 suite passed 40 expected outcomes and 6,000 Swift async checks.
These tests prove the listed boundary repairs; they do not establish mds
long-term stability. This branch is for maintainer review, not a final stable
release. System-path Finder and original guest hashes still matched the prior
baseline after this trial. Historical captures below are retained as history.

## Reproduction and cause

The original Apple arm64e Finder guest crashed twice on search, at 22:19:46
and 22:20:08 on November 13. Both executions used the five-patch v4 host:

- guest PC `Finder+0x82652c`, LR `Finder+0x41d24`;
- `SIGBUS` at `Finder+0xc07c00`, a non-code address;
- native callers included `TClientQuery` construction and
  `NodeCreateSemanticNodeQuery+0x7d`.

The Finder import stub at `+0x826520` names `NodeCreateSemanticNodeQuery`.
Immediately before its call at `+0x41d20`, the original ARM code clears three
64-bit words at SP and passes their address in x5. The first five arguments
are pointer-width values; this is not the third-argument uint32 signature of
`NodeCreateNewNodeQuery` from patch 0004.

The native DesktopServicesPriv entry at `+0xd1a6b` takes the sixth argument
from its incoming stack (`rbp+16`). Its construction path at `+0xdb6b0`
copies exactly 24 bytes. Native template symbols identify that argument as
`NodeClientContext`. Generic register forwarding therefore does not deliver
the caller's context bytes to the native callee. No Apple binary bytes or
framework dump are distributed in this repository.

The independent mock checks full-width pointer arguments and all three
context words. Unchanged r27 and five-patch v4 fail the context assertion;
native x86 and six-patch v5 pass 200 calls, alternating nonzero and all-zero
contexts. Patch 0006 supplies the typed host wrapper and generator route.
Callback execution is outside this mock; Finder's observed context and
comparator were all zero. This patch adds no callback policy or guest-code
rewriting.

## Actual Finder validation

The full six-patch host was rebuilt using `tools/build.py` from the verified
author devkit and packaged with existing Finder metadata and unchanged
entitlements. Original Apple guest SHA-256 remained:

`e7449ccdb76778275fefba432a893f7cfd3257b13ce723d2f3a987a84e7ba85a`

Finder PID 83308 started at 22:28:23. Automation searched `Codex-x64` and
`Xcode` and switched between This Mac and Downloads. The owner then repeated
the original test and confirmed: **no crash, but no results**. Accessibility
inspection observed the owner's `ipa` search in Downloads, an empty result
list, and the same running Finder process. No diagnostic library insertion
or alternate libc++ was used in this Finder process.

## Captured backend failure and patch 0007

With the owner's administrator and one diagnostic restart authorization, stock
r27 mds produced a current stop record at guest `mds+0x177e74`, fault address
`0x18`, in native `objc_msgSend+0x1d`. Native callers included
`SpotlightIndex+0x3734c1`, `+0x367f61`, `+0x4ed02` and `+0x4c6ad`.

The guest stub at `mds+0x177e60` is `filterFullPath:`. Its callback at
`mds+0x6fc94` passes x0 as the object and x1 as the path. The call to
`SIPathFilterCreate` at `mds+0x6f4f8` supplies that callback in x4, object
context in x1, and CFRetain/CFRelease callbacks in x2/x3.

Native `SIPathFilterCreate` (`SpotlightIndex+0x117fa3`) retains the context and
stores context/release/filter at offsets 0x10/0x18/0x20. Its native caller at
`SpotlightIndex+0x3734be` passes **result buffer in rdi, context in rsi, path in
rdx**. Runtime inspection of `MDPathFilter filterFullPath:` reports
`{?=QQSSSSSS}24@0:8r*16`: 28 bytes of payload, 32 bytes including alignment.
ARM64 instead passes the result destination in **x8** and context/path in x0/x1.
The old untyped callback puts native rdi into guest x0: an ObjC message is sent
to the result buffer instead of the retained filter object.

Patch 0007 routes only this C entry through an explicit wrapper and reuses the
existing cached typed closure with `{?=QQSSSSSS}16^v0r*8`. Native callback
pointers remain native; retain/release keep their existing callback conversion.
The wrapper does not change filter decisions, search results, permissions or
index contents.

The independent regression fails its context assertion under unchanged r27
and six-patch v5, and passes under native x86 and seven-patch v6. It exercises
200 guest callbacks, two contexts, all fields of the result, guard values,
native callback passthrough, and 201 matching retain/release lifetimes. The
full source build passed 27 expected outcomes, including 6,000 Swift async
checks. This proves the callback boundary repair, not end-to-end search.

## Historical v6 backend acceptance failure

The original mds guest SHA-256 was unchanged:
`a6cac3c5bf7330d7f300084b3e582b554985493694fad36fe988b44d0b8f2c66`.
A workspace host with the existing mds route's identical 19 entitlements was
selected for one launch using `launchctl debug --program`; no persistent
system launch plist or Apple executable was edited. The source-verified
candidate was loaded once after the diagnostic capture. This next-launch
selection is temporary and reverts on subsequent service starts.

PID 92185 ran from 22:54:57 until approximately 23:09:30 Pacific. Its early
checks had no captured fatal output, but it then exited and launchd resumed
the stock runtime. The kernel subsequently established a different termination: namespace 30
(`OS_REASON_PORT_SPACE`), 267,788 Mach ports allocated. A read-only inventory
of the next stock r27 mds process found 212,077 `TASK_ID_TOKEN` ports out of
212,597 output lines; the same growth therefore exists without patch 0007.
Native SpotlightIndex logs repeatedly report its protected-identity exception
handler receiving guest addresses. Samples show that handler calling
`task_threads`; guest addresses include both block helpers and in-text literal
data. This identifies a separate interaction between A2X's intentional faults
and the native exception handler; the exact ownership path still needs a
bounded reproduction before a repair is selected. No port limit or exception
security setting was changed.

Apple's published [reason.h](https://github.com/apple-oss-distributions/xnu/blob/main/bsd/sys/reason.h)
defines namespace 30 as `OS_REASON_PORT_SPACE`. The current kernel's own log
explicitly names the excessive port count, so the conclusion does not depend
only on interpreting an undocumented numeric code. The first stderr capture
remained empty and was not evidence that no termination occurred.

Native mdfind and a separate native MDQuery client both returned zero matches,
including an administrator query. Data-volume indexing was enabled, exclusion
list empty, and index files were being updated. A disposable workspace fixture
also did not appear. These observations do not prove an index corruption or
permission cause, so no index reset, privacy-setting change or fabricated
search result was applied. **Search functionality and long-term mds stability
were not accepted at that stage.**

During this investigation another task changed the current Finder launcher to
a process-identity candidate that retains patch 0006. Historical PID 83308
acceptance must not be misrepresented as an ongoing run of that same process.
