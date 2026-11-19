# configd — routing so EAPOLController can load

27.2's `EAPOLController.bundle` is arm64e-only. The native x86_64 `configd` cannot `dlopen` it, so
`com.apple.network.EAPOLController` never appears and `airportd` blocks ~120 s before associating.

Routing `configd` through a2x makes the bundle's arm64e code run as a guest. This is a deployment step, not a
source patch; keep the original binary and its hashes for rollback.

## Usage

```sh
# build the route (uses /usr/libexec/a2x/mkroute.sh) and install it as /usr/libexec/configd
sudo tools/wifi/configd/route-configd.sh /path/to/a2x-host /path/to/configd-guest /usr/libexec/configd

# checks
tools/wifi/configd/verify-eapol.sh
```

`route-configd.sh` keeps a timestamped backup of the original binary and refuses to overwrite an existing
backup. The route identifier should stay `.a2xhost-mac` so the other routed daemons share the same identity
policy.
