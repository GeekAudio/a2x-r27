#!/usr/bin/env python3
"""Bound one test process and exit it if no usable UI is confirmed in time."""
import argparse
import json
import os
from pathlib import Path
import signal
import subprocess
import time

p = argparse.ArgumentParser()
p.add_argument('--pid', type=int, required=True)
p.add_argument('--seconds', type=int, default=90)
p.add_argument('--evidence-dir', type=Path)
a = p.parse_args()
r = Path(__file__).resolve().parent.parent
evidence = a.evidence_dir.resolve() if a.evidence_dir else r / 'evidence'
if r / 'evidence' not in [evidence, *evidence.parents]:
    raise SystemExit('Evidence must stay in this workspace')
evidence.mkdir(parents=True, exist_ok=True)
expected = str(r / 'candidate/Aweme.app/Contents/MacOS/Aweme')
cmd = subprocess.check_output(['/bin/ps', '-p', str(a.pid), '-o', 'command='], text=True).strip()
if cmd != expected:
    raise SystemExit('Refusing to monitor or stop a different process')
start = time.monotonic()
status = 'running'
stop_requested = False
while time.monotonic() - start < a.seconds:
    if (evidence / 'ui-confirmed.json').exists():
        status = 'ui-confirmed'; break
    try:
        os.kill(a.pid, 0)
    except ProcessLookupError:
        status = 'process-exited'; break
    time.sleep(.25)
else:
    status = 'no-confirmed-UI-timeout'
    try:
        current = subprocess.check_output(['/bin/ps', '-p', str(a.pid), '-o', 'command='], text=True).strip()
        if current == expected:
            stop_requested = True
            os.kill(a.pid, signal.SIGTERM)
            time.sleep(2)
            current = subprocess.check_output(['/bin/ps', '-p', str(a.pid), '-o', 'command='], text=True).strip()
            if current == expected:
                os.kill(a.pid, signal.SIGKILL)
        else:
            status = 'original-process-exited'
    except ProcessLookupError:
        pass
    except subprocess.CalledProcessError:
        if not stop_requested:
            status = 'original-process-exited'
(evidence / 'launch-guard.json').write_text(json.dumps(
    dict(pid=a.pid, status=status, stop_requested=stop_requested,
         elapsed_seconds=time.monotonic()-start), indent=2))
print(status, flush=True)
