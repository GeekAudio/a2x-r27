# Callback and sealed-literal boundaries: 26B123 evidence

The earlier seven-patch mds candidate was terminated after allocating 267,788
Mach ports. A subsequent stock r27 process had 212,077 TASK_ID_TOKEN ports.
Native SpotlightIndex logged its protected-identity exception handler on guest
addresses; sampled stacks included task_threads and the interpreter's recovery.

A bounded, separate native process established the lifetime interaction: the
current SpotlightIndex `_handleExceptions` loop left 32 additional ports per
32 recoverable memory faults; standard mach_msg_server with the same native
exception demultiplexer had zero growth after warmup. No live service, port
limit or security policy was changed by that control. This finding explains
why A2X's intended fault recovery can accumulate identity-token ports; it is
not proof that every guest callback is malformed or that index contents are
corrupt. Apple's framework code is not patched by this series.

## Public C block parameters (0008)

Public SDK sigdb already records block parameter indices, but mksigtable
emitted only a generic callback flag and sig_door converted function-start
addresses only. A block object is not a function address. Carrying the block
mask and preparing those arguments through the existing block bridge closes
the boundary before native copy, invoke and dispose. Actual libdispatch control:
100 copied blocks plus a sync block, identical total 5057; v6 used 301 recovered
faults, patched/native controls used zero. Unrelated pointer arguments are not
probed for guessed block layouts.

## Code literals (0009)

The interpreter fetched instructions from its sealed-code alias, but scalar
and SIMD data reads through cpyn used the protected original address. Original
mds logs repeatedly named jump-table data near +0xf60ec/+0xf6118. Reading literal
data through its current alias avoids these artificial faults. Each page of
a crossing read is selected separately; stores retain their real destination.
The real guest test changed 120 recovered faults to zero with an identical
checksum. A separate test covers 528 mixed-page reads, an open page's newer
contents, and writes to the real destination.

## Private Spotlight C block parameters (0010)

The nine-patch v7 candidate still grew from 1,381 to 26,339 identity tokens in
three minutes and returned no search results. A root read-only sample named
native SpotlightServerKit `mds_dispatch_wrapper` entering guest code through
fault recovery. Original mds imports mds_async/sync/after and their variants,
but these private declarations are absent from public SDK sigdb.

On this native cache mds_async is +0x1e2b, mds_sync +0x16dd, mds_after +0x1f79,
mds_execute_block +0x2d41. mds_async copies RSI's block before dispatch_async_f;
mds_execute_block invokes its RDI block's +0x10 entry directly. Original ARM
callers include +0x174d0 (x1 points at a stack block for mds_async) and +0x16130
(x1 points at a stack block for mds_sync). QoS variants copy their third
parameter; grouped and delayed variants preserve group/time and queue arguments.

The native repeating timer +0x297b captures its sixth block from r9 and seventh
from rbp+0x10, and returns the dispatch source in rax. Original ARM mds calls
it at +0x31228 with blocks x5/x6. The one-shot timer +0x7499 captures x86 r8/r9;
ARM call +0x16ee4 supplies x4/x5. It also returns its source pointer. Patch 0010
adds these measured declarations to the generator, preserving future public
entries with setdefault. Existing typed block preparation performs the bridge.

The independent native mock checks 15 private entry points, full-width data
arguments, both timer blocks, the native seventh stack argument and pointer
returns. Its 340 block lifetimes require 1,020 recovered faults on v7 and zero
on native/patched controls. A direct real-framework mds_execute_block control
requires ten recovered faults on v7 and zero on native/patched controls. Other
real queue variants require mds's internal context; their policy is not faked
in the test. Functional acceptance must use the actual daemon.

## Full-source regression

The ten-patch v9 build from verified r27 51e82230 passed 40 expected outcomes,
including all specific negative controls and 6,000 Swift async checks. Results
are in search-v9. Live search retrieval and sustained port-count acceptance
remain separate gates and are recorded in search-status.md.

## Nested CoreFoundation records (0011)

The v9 live burst was dominated by guest mds+0x13b9ac, whose three instructions
forward size/info into NSZoneMalloc. The original guest builds a
CFAllocatorContext on its stack and calls CFAllocatorCreate at +0x13b99c.
Additional v9 addresses +0x1997c/+0x199c8 are value equality/hash functions;
at +0x19298 the guest passes a 48-byte callback record to CFSetCreateMutable.
These are callbacks inside records, not direct function arguments, so the
existing generic argument conversion cannot reach them.

The public 27.2 CoreFoundation headers declare nine machine words in
CFAllocatorContext (version, info, seven function pointers); CFArray callbacks
have five words, set/dictionary-key callbacks six, and dictionary-value
callbacks five. Patch 0011 copies each supplied record locally, retains its
non-function fields, and prepares the declared function-pointer slots using
the existing cached callback door before native creation. CoreFoundation owns
its normal copied record and original context lifetime. Caller records, native
functions and NULL callback tables keep their normal behavior.

A real CoreFoundation control exercises 50 allocate/reallocate/free cycles,
preferred-size and context lifetime, 120 immutable/mutable collections, custom
retain/release/description/equality/hash, native predefined callbacks and NULL
tables. It checks all input tables remain unchanged. Native x86 and v10
candidate execute with zero recovered faults; v9 executes the same values and
240 balanced retains/releases but requires 1,033 recovered faults. This is an
independent behavioral test against the actual framework, not a replacement
framework mock. Live v10 removed those dominant callback sites, but still grew
from 622 to 32,027 identity tokens between 08:22:26 and 08:48:04 UTC. Search
retrieval was confirmed by the owner; port acceptance failed.


## MDStore array visitor (0012)

Original mds calls MDStoreOIDArrayApplyBlock at +0x1dd6c, +0x6f224 and
+0xe6108, with the block in x3. Native MetadataUtilities +0x358c preserves
RCX and calls its invoke field with the block plus five scalar/pointer
arguments. The private SDK declaration was missing. The new declaration
carries block index 3; a separate ABI mock checks all input widths and five
callback arguments, with 40 copy/invoke/dispose lifetimes. v10 needs 120
recovered faults, while native/v11+ use zero with the same total 820.

## Token queue block entry points (0013)

A read-only v10 stack sample captured token_async -> mds_async -> native
_Block_copy entering a guest helper. Fixing mds_async imports cannot affect
calls between two native libraries. The guest builds the block with invoke
+0x131300 and calls token_async_with_cancel_call at +0x1312d4. Native
SpotlightServerKit entries at +0x2193 (async), +0x5eed (cancel), +0x6845
(sync) and the other token variants confirm the distinct API boundary.

Ten immediate variants return a 32-bit status (0 or 15); token_after returns
void. Block positions are second for ordinary variants and third for QoS,
group and delayed variants. The independent mock checks all eleven imports,
full-width token/group/time values, status returns and 220 deferred ownership
cycles. v11 uses 660 recovered faults; native/v12+ use zero.

## CFBag and CFBinaryHeap records (0014)

The v10 sample also caught native CFBasicHashGetCountOfKey entering guest
+0x13d1fc. The CFBag callback record at guest +0x238f30 contains that hash
function, and the guest calls CFBagCreateMutable at +0xb50a8. CFBinaryHeap
creation at +0xca24 supplies separate callback and comparison-context records.
The SDK declares six words for bag callbacks, five for heap callbacks and five
for the context (version/info followed by three callback slots).

Real-framework controls check bag duplicate counts, heap ordering, context
identity, unchanged input records and balanced value ownership. Native 26B123
retains each distinct bag value once and does not invoke the heap context's
retain/release hooks in this path: measured value totals are 180/180, context
hooks 0/0. The test records that behavior rather than claiming coverage of an
unexecuted hook. An initial test expected different native counts and was
corrected against the native control before acceptance.

## CF runtime class registration (0015)

Remaining guest +0xdb948/+0xdb954 callbacks initialize/destroy an rwlock.
The original guest passes its class record at +0x1f4750 to
_CFRuntimeRegisterClass at +0xdb934; its init/finalize slots contain those
addresses. Apple's [CFRuntime.h](https://github.com/apple-oss-distributions/CF/blob/main/CFRuntime.h)
declares the record and states that CF retains its pointer rather than copying
it. The current native provider at CoreFoundation +0x64ee confirms pointer
retention and the custom-refcount field at +0x50.

This boundary therefore adapts declared guest function slots in the existing
mapped record, preserving its pointer identity, lifetime, version, name and
alignment. Optional reclaim/refcount slots are gated by their version flags.
Only pointers in the guest text range are bridged; no file is written. A real
CF class-registration test covers 100 init/finalize pairs, 50 equality, hash
and description calls, and verifies that the registered record remains the
same pointer. v12 recovers 350 faults; native/v13+ recover zero.

## Metadata deallocator blocks (0016)

After the preceding repairs, v13 logs exposed guest +0x13ec18/+0x13ed1c.
Both are block invokes releasing the captured XPC object. Original callers
+0x13ebbc/+0x13ec00 pass the fourth-argument deallocator to the two plist-byte
creation APIs; +0x13ed04 does so for _MDStoreOIDArrayCreateWithDeallocator.
Native MetadataUtilities +0x2f80/+0x9e80/+0x2a7a retain that block for later
native object destruction. Their third argument is 32-bit. The related
_MDPlistContainerCreateWithBytesAndDeallocator (+0x694e) preserves its 64-bit
third argument. All four return the created object pointer.

The ABI mock checks all four declarations, widths, pointer results and 160
releases deferred until after creation returns. A separate real
MetadataUtilities control creates 40 OID arrays with owned memory and releases
them through normal CFRelease, requiring exactly one delayed deallocator per
object and zero recovered faults. No index contents or daemon policy are
mocked by that real-framework test.

The complete sixteen-patch v14 suite passed 61 expected outcomes and 6,000
Swift async checks. Live port acceptance was still open at that stage; the
remaining paths below explain why those earlier tests were insufficient.

## General object and mapping blocks (0017)

A bounded workspace diagnostic recorded each distinct recovered guest target
with its native return address. The original +0xfb430 visitor returned to
libfakelink's fakelink_group_iterate_mappings_with_filter+0xff. The guest
+0x11e078/+0x11e094 blocks returned to SpotlightServerKit's
mds_dispatch_nocopy_cancelable_wrapper+0x78. Their callers at +0x11e06c and
+0x11e088 invoke mdsObjectGeneralBlock with a nested global block. Preparing
the outer dispatch block cannot prepare this separate native API boundary.

Native entry inspection establishes one block argument for
mdsObjectGeneralBlock, and block positions 1/2 for the two fakelink visitors.
The filtered visitor preserves a 64-bit filter and supplies two strings to
the callback. Both mapping APIs return 32-bit status. Patch 0017 adds those
three declarations to the existing generated block-boundary mechanism.

The isolated mock checks two callback arguments, a full-width group/filter,
signed status return, 40 deferred general blocks and 80 mapping block
lifetimes. v14 recovers 360 faults; native and v15 recover zero. It does not
create mappings or fabricate live filesystem state.

## MIG dispatch callback tables (0018)

The same live diagnostic places the remaining +0x14acfc/+0x14aec8/+0x1473dc
and other recovered guest targets at native Metadata mach_msg_dispatch+0x9c.
Its callers are mdsObjectMsgCallback+0x7e and the MDSMachSubsystem registered
port block. The guest initializes its dispatch chain through the imported
mach_msg_dispatch_chain_init (examples +0x1da28/+0x1da64/+0x2d230/+0x797fc).

The SDK's mach/mig.h defines the 32-byte subsystem header and 40-byte routine
records. Native Metadata +0x10e84 caches maximum reply sizes in 24-byte chain
nodes. The dispatcher at +0x10eba reads each routine's stub callback directly;
when that slot is NULL, it calls the subsystem server routine to obtain a
stub, then calls the returned function. Both are ARM-to-native boundaries.

Patch 0018 prepares only guest-text server/stub slots when the guest registers
the chain. It preserves record identity, noncallback fields, native pointers,
NULL stubs and native size/dispatch policy. The server gets a typed closure
whose declared function-pointer result (^?) is also bridged; ordinary data
pointer results retain their existing behavior. Local layouts have compile-time
size/offset assertions because including mach/mig.h conflicts with the
devkit's generated audit_token_t declaration. No Apple file is changed.

The regression invokes the real native init/dispatcher on its own local
tables, requests and replies. It sends no Mach messages and allocates no
service ports. It checks direct callbacks, a returned guest stub, returned
native/NULL pointers, linked tables, native stub passthrough, missing IDs,
reply contents, unchanged metadata and repeated initialization. Over 350
local dispatches, v14 needs 250 recovered faults; native/v15 need zero with
identical 50 direct, 50 fallback and 150 server callback counts.


## v15 source and live acceptance

The complete eighteen-patch source host passed 67 expected outcomes (47
successful controls and 20 required negative controls), including 6,000 Swift
async checks. An independently rebuilt prefix-16 host reproduced both new
negative controls through the documented build entry point.

The production mds trial then completed 20 port inventories over 918.740
seconds, including owner-confirmed fresh Finder search and scope changes.
All identity-token counts remained zero; total ports fluctuated and ended at
306. Native logs reported no CI exceptions in the full window, and the same
process remained running beyond the earlier roughly 15-minute failure window.
The original Apple guest and system-route hashes were unchanged. These are
bounded live results; deployment and client-path limits are explicit in
[search-status.md](search-status.md). No diagnostic trace code or binary dump
is part of this source series.
