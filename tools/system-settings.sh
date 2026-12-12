#!/bin/bash
# Refresh only the affected account's System Settings registration on A2X.
set -euo pipefail

if [[ $# -gt 1 || ( $# -eq 1 && $1 != --apply ) ]]; then
    echo "Usage: $0 [--apply]" >&2
    exit 2
fi

host=/usr/libexec/a2x/a2xhost-mac
registrar=/System/Library/Frameworks/CoreServices.framework/Frameworks/LaunchServices.framework/Support/lsregister
app='/System/Applications/System Settings.app'
if [[ $EUID == 0 || $EUID != "$(/usr/bin/stat -f %u /dev/console)" ]]; then
    echo "Run from the affected desktop account without sudo." >&2
    exit 2
fi
if [[ $(/usr/bin/sw_vers -buildVersion) != 26B123 || ! -x $host || ! -x $registrar ]]; then
    echo "Requires macOS 27.2 build 26B123 with A2X and lsregister." >&2
    exit 2
fi

registration() {
    # The translated client can find the bundle even when URL resolution fails.
    /usr/bin/arch -x86_64 "$registrar" -dump | /usr/bin/awk '
        /^---/ { target = 0 }
        /^path:[[:space:]]+\/System\/Applications\/System Settings[.]app[[:space:]]+\(0x/ {
            target = 1
            records++
        }
        target && /^identifier:/ { expected = ($2 == "com.apple.systempreferences") }
        target && /^claimed schemes:/ { claims = /x-apple[.]systempreferences:/ }
        target && /^slices:/ { mask = $NF }
        target && /^item flags:/ { flags = 1; unsupported = /unsupported-format/ }
        END {
            if (records != 1 || !expected || !claims || !flags) print "unknown"
            else if (unsupported && mask == "(0000000000020100)") print "stale"
            else if (!unsupported && mask == "(0000000000020108)") print "compatible"
            else print "unknown"
        }'
}

if ! state=$(registration); then
    echo "Could not read the LaunchServices registration." >&2
    exit 2
fi
case "$state" in
    compatible) echo "System Settings already has the A2X registration."; exit 0 ;;
    stale) echo "LaunchServices marks System Settings as unsupported." ;;
    *) echo "Unrecognized System Settings registration. Inspect it manually." >&2; exit 2 ;;
esac

if [[ ${1:-} != --apply ]]; then
    echo "Run again with --apply to refresh this registration."
    exit 1
fi
"$host" "$registrar" -f -v "$app"
if [[ $(registration) != compatible ]]; then
    echo "System Settings still lacks a compatible registration." >&2
    exit 1
fi
echo "Registration refreshed. Verify About This Mac > More Info."
