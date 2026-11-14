# Finder search: fixed caller boundary, unresolved backend

Measured on macOS 27.2 / 26B123, Intel, r27 source identity 51e82230.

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

## Search-result blocker — not fixed here

Read-only checks show `com.apple.metadata.mds` repeatedly exiting with code
139. One recorded run (PID 84806) lasted 7,489 ms; launchd's run count grew
from 484 to 499 while investigating. The installed mds route identifies its
host as stock `a2x r27 51e82230`. Independent native x86 `mdfind` queries also
return no matches. The requested file exists on disk and indexing reports
enabled. This separates the Finder crash fix from the unavailable backend;
it does not establish mds's precise crash cause.

The current mds stop stack is not present in accessible logs. Existing mds
crash reports are from November 11 and are not evidence for the November 13
failure. Unprivileged sampling cannot access the root process; noninteractive
sudo requires a password. No mds launch configuration, system executable,
Spotlight index or security setting was changed. A current diagnostic capture
is required before proposing any mds repair. **End-to-end search acceptance
remains open.**
