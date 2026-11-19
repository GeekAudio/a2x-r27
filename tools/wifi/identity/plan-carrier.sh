#!/bin/bash
# Read-only planning: verify the cache shape matches and print the edit summary.
set -euo pipefail
HAO_PATCHER=${1:?usage: plan-carrier.sh HAO_PATCHER ARTIFACTS CACHE_DIR}
ARTIFACTS=${2:?}
CACHE=${3:-/System/Library/dyld}
FOLDER=$(ls -d "$ARTIFACTS"/codeid-carrier-* | tail -1)
PYTHON=${PYTHON:-python3}
"$PYTHON" - "$HAO_PATCHER" "$FOLDER" "$CACHE" <<'PY'
import sys
sys.path.insert(0, sys.argv[1] + '/patches/golden-gate-userspace/src')
import codeid_carrier as c
plan, summary = c.plan_cache_family(sys.argv[3], folder=sys.argv[2])
print('summary:', summary)
for path, edits in plan.items():
    print(path, len(edits), 'edits')
PY
