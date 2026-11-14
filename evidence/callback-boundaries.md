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
