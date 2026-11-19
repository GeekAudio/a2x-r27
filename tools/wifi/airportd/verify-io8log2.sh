#!/bin/bash
# Verify the IO8Log2 rows exist and the routed airportd process stays alive.
set -uo pipefail
SRC=${1:-}
if [ -n "$SRC" ]; then
    T="$SRC/src/interpreter/candidate/interp/vararg.c"
    echo "== variadic rows:"
    grep -n '"IO8Log2"\|"IO8Log"\|"ASL_LOG"' "$T" 2>/dev/null || echo "missing (not applied)"
else
    echo "== (no source tree given; skipping row check)"
fi
echo "== airportd:"
launchctl print system/com.apple.airportd 2>/dev/null | grep -E "state = |pid = |last exit code" | head -3
ps aux | grep -E "/usr/libexec/airportd" | grep -v grep | head -1 | cut -c1-120
logs=$(/usr/bin/log show --last 30m --style compact --predicate 'process == "airportd"' 2>/dev/null | grep -cE "SIGILL|exit 139")
echo "recent SIGILL/exit139 lines: ${logs:-0}"
