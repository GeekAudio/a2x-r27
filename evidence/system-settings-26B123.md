# About This Mac > More Info on 26B123

PROVEN on 2026-12-12 with macOS 27.2, Intel and A2X r27 `fb145b96`.
More Info opened a chooser for `x-apple.systempreferences:com.apple.SystemProfiler.AboutExtension`.
System Settings claimed the scheme, and the installed About extension had the
requested identifier. The native LaunchServices dump marked the registered
application `unsupported-format`, so URL resolution returned `-10814`.

## Repair

Run from the affected desktop account. The first command only reads the
registration. Exit 0 means the compatible record is present, 1 identifies the
observed stale record, and 2 indicates an unexpected environment or record.

```sh
tools/system-settings.sh
```

For the stale record, run the following command once.

```sh
tools/system-settings.sh --apply
```

The tool runs Apple's `lsregister -f -v` through the installed A2X host for
`/System/Applications/System Settings.app` and checks the resulting record.
The existing A2X `ls_gate.c` supplies the compatibility bit during registration.
The executable still contains only arm64e and arm64e.x1 slices.

## Verify

Choose About This Mac > More Info and confirm that System Settings opens
General > About. To test the same URL directly, run
`/usr/bin/open 'x-apple.systempreferences:com.apple.SystemProfiler.AboutExtension'`.
The direct launch started System Settings and AboutExtension. The extension
logged `Asked to reveal “aboutSection”` at 13:32:58 local time.

Build the [read-only probe](../tests/system-settings-urls.c) from the repository
root with the Command Line Tools. Each run returns zero when the three settings
links resolve to the system app, the bundle lookup finds it, and HTTPS has a
handler. The probe makes no network requests.

```sh
(
    set -eu
    clt=/Library/Developer/CommandLineTools
    mkdir -p build
    for cpu in x86_64 arm64; do
        "$clt/usr/bin/clang" -isysroot "$clt/SDKs/MacOSX.sdk" \
            -target "$cpu-apple-macos14.0" -Wno-deprecated-declarations \
            -framework CoreServices -framework CoreFoundation \
            tests/system-settings-urls.c -o "build/settings-$cpu"
        "build/settings-$cpu"
    done
)
```

| Observation | Before | After |
| --- | --- | --- |
| Native registration mask | `0x20100`, unsupported | `0x20108`, compatible |
| About, Software Update and `settings-navigation://` on both clients | `-10814`, zero candidates each | One candidate each, System Settings |
| Bundle ID lookup, native / translated | 0 / 1 locations | 1 / 1 locations |
| HTTPS control on both clients | 3 candidates | 3 candidates |

The translated client could find the bundle by ID even during the failure.
Checking the URL itself caught the problem. The app executable, its Info.plist,
AboutExtension, `lsd` and the system-only registration store retained their
original SHA-256 values. The test covered the direct URL in the current login
session. Reboot persistence and the USB report remain unverified.
