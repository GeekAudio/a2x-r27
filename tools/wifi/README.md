# Wi-Fi tools for a2x (26B123)

Grouped by function; each directory has its own README and scripts.

| Directory | Function | Needs |
|---|---|---|
| `identity/` | code identity carrier: make routed Apple programs pass keychain/Apple-signature checks | hao-patcher + hao-runtime checkouts (upstream, not vendored) |
| `airportd/` | apply and verify patch `0019` (IO8Log2 variadic family) | a2x source tree |
| `configd/` | route `configd` so the arm64e-only EAPOLController can load | a2x host binary + `mkroute.sh` |

Docs: [`docs/wifi/`](../../docs/wifi/README.md).

All scripts expect to run on the target Mac; the identity scripts need root for the cache write and the
identity list, the configd script needs root to install into `/usr/libexec`, and the airportd scripts only edit
a source checkout.
