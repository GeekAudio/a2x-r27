# identity — code identity carrier for routed Apple programs

Purpose: give a replaced (ad-hoc signed) Apple program the Apple-signature verdict of its original when
Security.framework evaluates a code requirement — the keychain ACL of `airportd` in particular.

The carrier code is not vendored here; it comes from
[hao-patcher](https://github.com/lythka/hao-patcher) + [hao-runtime](https://github.com/lythka/hao-runtime).

## Usage

```sh
# one-time: build carrier.o + libhao_codeid.a
tools/wifi/identity/build-carrier.sh /path/to/hao-patcher /path/to/hao-runtime /tmp/codeid-art

# read-only planning (confirms the cache shape matches, writes nothing)
tools/wifi/identity/plan-carrier.sh /path/to/hao-patcher /tmp/codeid-art /System/Library/dyld

# root: back up the cache, write the 4 edits, re-sign with 4 KiB pages
sudo BACKUP_DIR=/path/to/backup tools/wifi/identity/apply-carrier.sh \
     /path/to/hao-patcher /tmp/codeid-art /System/Library/dyld

# emit one identity row
tools/wifi/identity/make-identity-row.sh \
     /usr/libexec/airportd /path/to/apple-original/airportd arm64e \
     /usr/lib/hao/originals/usr/libexec/airportd

# after reboot
tools/wifi/identity/verify.sh
```

Reboot after `apply-carrier.sh`; then install the row into `/usr/lib/hao/native-identities` and the Apple
original into `/usr/lib/hao/originals/...` as described in
[`docs/wifi/identity-carrier.md`](../../docs/wifi/identity-carrier.md).
