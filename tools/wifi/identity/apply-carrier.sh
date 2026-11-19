#!/bin/bash
# Write the carrier into the live x86_64 cache and re-sign it with 4 KiB pages. Must run as root.
set -euo pipefail
HAO_PATCHER=${1:?usage: apply-carrier.sh HAO_PATCHER ARTIFACTS CACHE_DIR}
ARTIFACTS=${2:?}
CACHE=${3:-/System/Library/dyld}
BACKUP_DIR=${BACKUP_DIR:-/tmp/codeid-backup}
FOLDER=$(ls -d "$ARTIFACTS"/codeid-carrier-* | tail -1)
PYTHON=${PYTHON:-python3}
[ "$(id -u)" = 0 ] || { echo "must run as root" >&2; exit 1; }
mkdir -p "$BACKUP_DIR"
cp -p "$CACHE"/dyld_shared_cache_x86_64* "$BACKUP_DIR"/
echo "backup: $BACKUP_DIR"
"$PYTHON" - "$HAO_PATCHER" "$FOLDER" "$CACHE" <<'PY'
import sys
sys.path.insert(0, sys.argv[1] + '/patches/golden-gate-userspace/src')
import codeid_carrier as c, cache_pages
cache_dir, folder = sys.argv[3], sys.argv[2]
plan, summary = c.plan_cache_family(cache_dir, folder=folder)
print('summary:', summary)
for path, edits in plan.items():
    with open(path, 'r+b') as f:
        for off, before, after, reason in edits:
            f.seek(off)
            if f.read(len(before)) != before:
                raise SystemExit(f'bytes changed at {off:#x}: {reason}')
            f.seek(off)
            f.write(after)
    print('applied', len(edits), 'edits to', path)
main = cache_dir + '/dyld_shared_cache_x86_64'
print('resign force ->', cache_pages.resign_file(main, force=True))
PY
echo "done (reboot to activate)"
