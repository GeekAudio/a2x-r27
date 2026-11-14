# Native query investigation — paused checkpoint

Status: **paused by the owner on 2026-11-14; native mdfind is not fixed**.
The owner explicitly requested this checkpoint be pushed and the investigation
paused. This update adds packaging and evidence, not a new runtime repair.

## Persistent deployment completed

The previous v15 trial used a one-launch `launchctl debug --program` override.
That setting does not survive subsequent daemon starts. The existing installed
mds route still contained the older host, so restarting would discard the
validated runtime. This is the confirmed persistence defect, separate from the
empty-query defect.

The author's `src/kit-scripts/a2x/mkroute.sh` rebuilt that existing fat route
with the regression-tested v15 host. Its x86_64 file-backed sections match the
tested host. Both Apple ARM slices are byte-identical; the existing 19
entitlement keys and designated requirement are identical. All-architecture
signature verification passed. The authorized deployment changed only the
existing A2X host slice, preserving root:wheel, 0755 and the `restricted` flag.
The previous route is retained locally for rollback; no Apple executable,
runtime binary, entitlement file or devkit is uploaded here.

Normal service starts loaded the system-path route at 09:58:50 UTC (PID 90159)
and 10:23:28 UTC (PID 99010). The latter ended the diagnostic session. The
service uses its original Program and arguments, with no pending diagnostic
program override or A2X_GUEST environment override. No launch plist changed.
This verifies **daemon restart persistence**, not a completed machine reboot.

The first persistent run had three port samples: 171, 302 and 324; all had zero
TASK_ID_TOKEN ports. The middle enumeration had 18 warning lines. Observation
stopped when bounded query diagnostics began, so this is not a second long
stability acceptance. The earlier 67-outcome/6,000-check regression and
20-sample/918.740-second production port observation remain the v15 evidence.
No runtime code changed for this packaging update, and that full suite was
not unnecessarily rerun.

## Empty native queries: observed, not repaired

- Apple's native x86_64 `mdfind`, `mdls`, and a separate native MDQuery client
  reproduce the empty-result behavior. Tested filename, broad filename and
  content-type queries returned zero. MDQuery reported successful execution
  with zero results. A file's real inode matched the persistent-store OID;
  native `mdutil -t` resolved that inode to the correct file.
- Bounded instrumentation in a workspace copy of v15 captured the actual
  original mds guest calls. Query creation and execution return valid objects;
  `SIResultQueueDequeue` returns type-4 completion batches without result data.
  The guest consumes those batches at mds+0x6b1d4 and recognizes completion at
  +0x6bab8. This does not support a claim that nonempty batches were lost after
  dequeue.
- The native query string was inspected and matched the requested expression,
  including `kMDItemFSName == "*"`. Query-context audit-token bytes survived
  `SIUserCtxCreate` and `SIUserCtxGetAuditToken` unchanged, including the actual
  client PID and user ID. These observations narrow the investigation; they
  do not prove every query-context field is correct.
- Attribute retrieval returns a type-2 batch whose native `_MDPlistBytes`
  payload lacks the requested attribute values. A newly created plain-text
  fixture produced 29 real attributes in `mdimport -t -d2`; test import does
  **not** submit those attributes to the index. Subsequent ordinary queries
  and attribute reads still failed. File recognition and text extraction work;
  submission/storage/visibility remain to be distinguished.
- Indexing is enabled, the volume exclusion list is empty, existing index
  files are present and changing, and native mds_stores receives query nodes.
  These facts do not establish that the particular files have valid indexed
  records. No index reset, reimport request, privacy change or fabricated result
  was used.
- A proposed packed-Boolean scope-check repair was rejected: both native and
  unchanged v15 passed 800 argument combinations. Existing r27 stack-store
  analysis already handles that pattern. The speculative patch is not shipped.

Native log rendering loses some guest UUID-based format strings. The bounded
diagnostic recovered format strings and argument bytes without changing calls.
It also observed a VSD serial/retirement mismatch and a data-volume IndexCreate
status of 2 despite a successful SIOpenIndex return. The meaning and causal
relationship of these records are **not established**; status 2 must not simply
be relabeled as errno ENOENT. They are leads for resumption, not accepted causes.

The ARM mdfind guest under a standalone host did not finish within the bounded
observation and was terminated. It is not an alternate working client and is
not proposed as a workaround. The successful Finder UI search acceptance from
the prior run is retained, but its exact relationship to this native index
query path remains unproven. No fresh Finder GUI acceptance is claimed here.

## Resume from this boundary

1. Verify the installed host and guest hashes against `mds-persistence.json`.
   Resume from the production v15 route, not an abandoned diagnostic build.
2. Correlate one known file's regular import, submission, stored attributes and
   query filtering. Investigate the actual VSD/index status before selecting a
   repair. Existing indexes must stay intact while establishing cause.
3. Build a repeatable failing control for any identified A2X boundary, fix only
   that boundary, then rerun the relevant and full regression suites.
4. Require real native search results, original Finder search/scope behavior,
   and a bounded same-PID port observation before claiming the issue fixed.
   Package the accepted host into the existing route and retest an ordinary
   service start. Whole-machine reboot testing remains a separate step.

Local-only working evidence is under `finder-malloc-r27/mdfind-investigation/`,
`finder-malloc-r27/mdfind-query-diagnostic-v15/` and
`finder-malloc-r27/mds-persistent-v15/` in the owner's workspace. Raw paths,
process credentials, query captures, Apple binary snapshots, diagnostic hosts
and the rollback binary are intentionally excluded from this repository.
