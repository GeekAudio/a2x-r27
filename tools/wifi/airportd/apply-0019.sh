#!/bin/bash
# Apply patches/0019-io80211-log-variadic-format.patch to an a2x source tree.
set -euo pipefail
SRC=${1:?usage: apply-0019.sh A2X_SOURCE_TREE}
HERE=$(cd "$(dirname "$0")" && pwd)
PATCH="$HERE/../../patches/0019-io80211-log-variadic-format.patch"
[ -f "$PATCH" ] || { echo "patch not found: $PATCH" >&2; exit 1; }
TARGET="$SRC/src/interpreter/candidate/interp/vararg.c"
[ -f "$TARGET" ] || { echo "not an a2x tree: $TARGET missing" >&2; exit 1; }
if grep -q '"IO8Log2"' "$TARGET"; then
    echo "already applied"
    exit 0
fi
if [ -d "$SRC/.git" ]; then
    git -C "$SRC" apply --3way "$PATCH"
else
    patch -p1 -d "$SRC" < "$PATCH"
fi
grep -q '"IO8Log2"' "$TARGET" && echo "applied"
