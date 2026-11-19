# Identity: making a routed `airportd` pass Apple-signature checks

## Failure

On 27.2 the AirPort keychain item's ACL is
`identifier "com.apple.airport.airportd" and anchor apple`. The original `/usr/libexec/airportd` ships only
`arm64e`/`arm64e.x1`, so on Intel it must be replaced by an a2x host, which is re-signed ad hoc
(`Identifier=.a2xhost-mac`, `Signature=adhoc`). `securityd` then logs
`code requirement check failed (-67050), client is not Apple-signed` and
`CWKeychainFindWiFiPassword()` returns `errSecInteractionNotAllowed (-25308)`: Settings cannot read the stored
password and reports that it could not join. tccd/authd make the same kind of decision for other replaced
programs, so this is not Wi-Fi-specific.

## Fix: code identity carrier

Source of the method: [hao-patcher](https://github.com/lythka/hao-patcher)
`patches/golden-gate-userspace` ("Code identity"). Only the implementation on 26B123 is recorded here.

The carrier links `carrier.o` and hao-runtime's `libhao_codeid.a` into the free tail of the x86_64 shared
cache's Security.framework and turns the entry points of
`SecCodeCheckValidityWithErrors` / `SecStaticCodeCheckValidityWithErrors` into jumps to the carrier. The
carrier runs Apple's original body, then passes the status to `hao_codeid_decide`. That function reconsiders
**only** an `errSecCSReqFailed` whose code's cdhash appears in `/usr/lib/hao/native-identities` (or
`stub-identities`), evaluating the caller's requirement against the Apple-signed reference named by the row.

Measured shape on 26B123:

```
text  0x7ff827f71ec0 + 0xd3b
data  0x7ff844599140 + 0x420
hooks SecCodeCheckValidityWithErrors        0x7ff8084b947c -> 0x7ff827f71ee0
      SecStaticCodeCheckValidityWithErrors  0x7ff8084be40c -> 0x7ff827f71f20
stubs 25
```

## Identity list

Format (`hao-runtime/include/hao/idlist.h`):

```
<observed cdhash, 40 hex>  <reference cdhash, 40 hex>  <arch>  <reference path>
```

Row used here:

```
64d3ecb097fe929c28686efa6bfbcad43b7c14e9  580d60c0a5837ea640d3c0d91fa791b390dc203e  arm64e  /usr/lib/hao/originals/usr/libexec/airportd
```

- observed: cdhash of the **x86_64 slice** of the routed `airportd`
  (`codesign -dvvv /usr/libexec/airportd` → `CDHash=`);
- reference: cdhash of the **arm64e slice** of Apple's original
  (`codesign -dvvv --arch arm64e <original>` → `CDHash=`), which satisfies `anchor apple`;
- reference file installed at `/usr/lib/hao/originals/usr/libexec/airportd` (root:wheel 644, every ancestor
  directory root-owned and not group/other-writable, no ACL, no symlink);
- list file `/usr/lib/hao/native-identities` (root:wheel, 600 is enough; idlist only requires a root-owned,
  not group/other-writable file under safe directories).

## Verification

1. Entry jump: in an x86_64 process, `dlsym` the two Security entry points; first byte should be `E9`, and the
   relative target must land in the carrier.
2. `fs_usage -w -f filesys | grep native-identities`: the process performing the check opens the list
   (proves `hao_codeid_decide` ran).
3. Functional: in **Settings → Wi-Fi**, connect to a saved network — no password prompt, no "could not join".
4. `codesign --verify -R='anchor apple' /usr/libexec/airportd` **still fails** and that is expected: `codesign`
   may execute its arm64e slice against the unmodified arm64e cache; the carrier only covers x86_64.

## Rollback

Restore the backed-up x86_64 cache into `/System/Library/dyld/`, delete `/usr/lib/hao/native-identities` and
`/usr/lib/hao/originals/`, then reboot.

## Limits

- Covers only `SecCodeCheckValidity(WithErrors)` / `SecStaticCodeCheckValidity(WithErrors)`; `csops`, fixed
  cdhash comparisons, the trust cache and lightweight requirements are not covered.
- The list is manual: rebuild the routed binary → observed cdhash changes → regenerate the row.
- Editing the dyld shared cache is a system-level change: back it up and re-sign with 4 KiB pages (verified by
  the page-0 hash) before rebooting.
