# EAPOL through configd

## Failure

27.2's `EAPOLController.bundle` ships only `arm64e`/`arm64e.x1`. The native x86_64 `configd` cannot `dlopen`
it, so `com.apple.network.EAPOLController` never exists and `airportd` blocks ~120 s in
`EAPOLControlCopyLoginWindowClientItemID → mach_msg` before the association proceeds. This is a deployment
problem, not a source defect in a2x.

## Fix (deployment, not a patch)

Route `configd` through a2x: replace `/usr/libexec/configd` with the a2x host for the same daemon. Then the
bundle's arm64e code runs as a translated guest and the EAPOL controller is published, so association no longer
blocks.

```sh
tools/wifi/configd/route-configd.sh <a2x-host> <configd-guest> /usr/libexec/configd
```

The script builds the route with `/usr/libexec/a2x/mkroute.sh` (the same production path used for the other
daemons) and installs the result, keeping a timestamped backup of the original. See
`evidence/wifi-a2x-20261118.md` for the exact hashes of the deployed binaries and the rollback commands.

## Verification

1. `launchctl print system/com.apple.configd` (or `gui/501/...`, depending on the domain) shows the routed
   `program` and the daemon running.
2. `ioreg`/`log`: `com.apple.network.EAPOLController` appears; association logs no longer stop for 120 s in
   `EAPOLControlCopyLoginWindowClientItemID`.
3. `tools/wifi/configd/verify-eapol.sh` performs both checks and prints the deployed hashes.

## Rollback

Restore the original `/usr/libexec/configd` from the backup created by the route script and restart the job.
