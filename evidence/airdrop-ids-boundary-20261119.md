# AirDrop on a2x: what is fixed and the IDS boundary (2026-11-19)

State: macOS 27.2 26B123, Intel, a2x routing. Measured, not inferred.

## Fixed: sharingd's Swift async crash (area=8)

- `patches/0019` fixes airportd's IO8Log2 crash.
- The Swift async return path in `host.c` (`a2x_cb_call`) treats the guest stack delta as signed. Guest async
  thunks (`/usr/local/libexec/sharingd` guest `0x1001be678`, `0x1001bf09c`, `0x1001beabc`) return with `sp -16`.
  With `A2X_ASYNC_NEG_AREA=8` the x86 side pops 16 bytes (return address + the `retq $8` async word).
- Result: sharingd runs with `runs = 1`, `never exited` across repeated AirDrop-window triggers and native
  `-16` returns; the earlier `SIGSEGV / swift_job_runImpl+0x8c / rip=0` loop stops.
- Deployment used here: `/usr/local/libexec/sharingd` = `mkroute.sh <out-lab/a2xhost-mac> <guest sharingd>`,
  plist `Program` + `EnvironmentVariables A2X_ASYNC_NEG_AREA=8`.

## Boundary: 27's identityservicesd cannot complete IDS device registration on Intel

- `/System/Library/PrivateFrameworks/IDS.framework/identityservicesd.app/Contents/MacOS/identityservicesd`
  ships **only arm64e/arm64e.x1** — no x86_64 slice (macOS 26 ships x86_64, which is why AirDrop works there).
- It runs under **Rosetta** (`Code Type: X86-64`, address `0x400000000`). It starts, iMessage/FaceTime accounts
  are Active/Online, but IDS never creates the registered identity container:
  `hasRegIdentityContainer = 0`, `hasUnregIdentityContainer = 1`; sharingd sees
  `Activity Service / Encryption Service devices: ()`, `No devices registered`, and logs
  `On Mac but no other devices available, disable enhanced discovery`.
- Routing identityservicesd through a2x was tried twice (lab host; then the host carrying the async return
  fix) with `/usr/libexec/a2x/mkroute.sh`: both crash-loop (`runs = 5`, `last exit 139`). Reverted both times;
  the original plist (no `Program` key) and Rosetta execution are in place.
- Consequence: **AirDrop enhancement discovery is disabled**; the Mac's AirDrop list cannot show the iPhone.
  The BLE side is healthy: iPhone sees the Mac (`CBAdvertiser` AirDrop hash in its advertisement) and the Mac
  receives the iPhone's `BLE NearbyInfo` (`found/lost`, RSSI -58..-72), but `SFAirDropClient`/SFBrowser only
  surface devices through the IDS-backed discovery on this build.

## What is still needed

Re-signing in to iCloud (Apple ID) is the only user-visible trigger that asks Apple for a new IDS identity
container. If `hasRegIdentityContainer` stays 0 after that, the IDS limitation is a hard boundary on this
Intel/27 combination (27 has no x86_64 IDS daemon and a2x's translation of it does not survive startup).
