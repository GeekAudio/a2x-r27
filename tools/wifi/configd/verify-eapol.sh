#!/bin/bash
# Verify configd's route and that the EAPOL controller is available.
set -uo pipefail
echo "== configd job:"
launchctl print system/com.apple.configd 2>/dev/null | grep -E "state = |pid = |program =|last exit code" | head -4
echo "== deployed configd:"
shasum -a 256 /usr/libexec/configd 2>/dev/null
echo "== EAPOLController:"
ls -d /System/Library/Extensions/EAPOLController.bundle 2>/dev/null || ls -d /System/Library/PrivateFrameworks/EAPOLController.framework 2>/dev/null || echo "bundle path not found"
/usr/bin/log show --last 30m --style compact --predicate 'process == "configd"' 2>/dev/null | grep -iE "EAPOL|dlopen" | tail -3 | cut -c1-160
