# Wi-Fi on a2x (macOS 27.2 / 26B123, Intel): three problems, three fixes

This directory groups the Wi-Fi work by function. Each page states the failure, the root cause with measured
evidence, the fix, how to verify it, and how to roll it back. Tools live under `tools/wifi/<function>/`.

| Function | Symptom | Root cause | Fix | Tool |
|---|---|---|---|---|
| [identity](identity-carrier.md) | Settings asks for the password / "could not join"; `-25308` | ad-hoc re-signed `airportd` fails the keychain ACL `identifier "com.apple.airport.airportd" and anchor apple` (`securityd -67050`) | inject the hao code-identity carrier into the x86_64 shared cache and list the replaced binary | `tools/wifi/identity/` |
| [airportd stability](airportd-variadics.md) | `SIGILL` / exit 139 every ~10 s | `IO8Log2(level, fmt, ...)` is private, so the variadic tail was misclassified and `%@` read a double as an object | `patches/0019-io80211-log-variadic-format.patch` | `tools/wifi/airportd/` |
| [EAPOL through configd](configd-eapol.md) | association blocks ~120 s in `EAPOLControlCopyLoginWindowClientItemID` | 27's `EAPOLController.bundle` is arm64e-only; the native x86_64 `configd` cannot `dlopen` it | route `configd` through a2x (deployment step, not a source patch) | `tools/wifi/configd/` |

Companion repository for the driver side (SimpleBCM kext): `simplebcm-r27` — its `Docs/` holds the scan
layout, legacy-table and AWDL investigations; the kernel side is not part of this repository.

## Order of application

1. Build/patch a2x with `0019` (otherwise `airportd` crashes before anything else matters).
2. Route `airportd` and `configd` (both are arm64e-only Apple daemons on 27).
3. Install the identity carrier for the routed programs whose Apple signature the keychain/identity checks need.

The identity carrier is independent of the other two: it changes how **any** ad-hoc replaced program is judged by
Security.framework, not only `airportd`.
