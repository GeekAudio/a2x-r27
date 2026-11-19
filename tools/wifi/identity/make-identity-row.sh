#!/bin/bash
# Emit one native-identities row: <observed cdhash> <reference cdhash> <arch> <reference path>
set -euo pipefail
OBSERVED_BIN=${1:?usage: make-identity-row.sh OBSERVED_BIN REFERENCE_BIN ARCH REFERENCE_PATH}
REFERENCE_BIN=${2:?}
ARCH=${3:-arm64e}
REFERENCE_PATH=${4:?}
o=$(codesign -dvvv "$OBSERVED_BIN" 2>&1 | sed -n 's/^CDHash=//p' | head -1)
r=$(codesign -dvvv --arch "$ARCH" "$REFERENCE_BIN" 2>&1 | sed -n 's/^CDHash=//p' | head -1)
[ -n "$o" ] && [ -n "$r" ] || { echo "cdhash extraction failed" >&2; exit 1; }
printf '%s  %s  %s  %s\n' "$o" "$r" "$ARCH" "$REFERENCE_PATH"
