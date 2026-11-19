#!/bin/bash
# Build carrier.o + libhao_codeid.a from hao-patcher / hao-runtime checkouts.
set -euo pipefail
HAO_PATCHER=${1:?usage: build-carrier.sh HAO_PATCHER HAO_RUNTIME ARTIFACTS}
HAO_RUNTIME=${2:?}
ARTIFACTS=${3:?}
mkdir -p "$ARTIFACTS"
cd "$HAO_PATCHER/patches/golden-gate-userspace/src/codeid"
python3 make "$ARTIFACTS" --hao-runtime "$HAO_RUNTIME"
ls -d "$ARTIFACTS"/codeid-carrier-* | tail -1
