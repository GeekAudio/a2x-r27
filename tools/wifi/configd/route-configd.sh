#!/bin/bash
# Build an a2x route for configd and install it. Must run as root.
set -euo pipefail
HOST=${1:?usage: route-configd.sh A2X_HOST CONFIGD_GUEST TARGET_PATH}
GUEST=${2:?}
TARGET=${3:-/usr/libexec/configd}
MKROUTE=/usr/libexec/a2x/mkroute.sh
[ -x "$MKROUTE" ] || { echo "missing $MKROUTE" >&2; exit 1; }
[ "$(id -u)" = 0 ] || { echo "must run as root" >&2; exit 1; }
STAMP=$(date +%Y%m%d-%H%M%S)
BACKUP="$TARGET.a2x-backup-$STAMP"
cp -p "$TARGET" "$BACKUP"
echo "backup: $BACKUP"
OUT=$(mktemp /tmp/configd-route.XXXXXX)
"$MKROUTE" "$HOST" "$GUEST" "$OUT" .a2xhost-mac
install -m 755 "$OUT" "$TARGET"
rm -f "$OUT"
echo "installed: $TARGET"
shasum -a 256 "$TARGET"
