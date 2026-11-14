#!/usr/bin/env python3
"""Launch one workspace candidate with bounded startup observation."""
import argparse
import hashlib
import json
from pathlib import Path
import re
import subprocess
import sys
import time

p = argparse.ArgumentParser()
p.add_argument('--label', required=True)
p.add_argument('--seconds', type=int, default=90)
p.add_argument('--trace-stages', action='store_true')
p.add_argument('--trace-mach', action='store_true')
a = p.parse_args()
if not re.fullmatch(r'[a-z0-9-]{1,40}', a.label):
    p.error('label must be a short artifact name')
r = Path(__file__).resolve().parent.parent
e = r / 'evidence' / a.label
e.mkdir(exist_ok=False)
app = r / 'candidate/Aweme.app'
exe = app / 'Contents/MacOS/Aweme'
argv = ['/usr/bin/open', '-n', '--stderr', str(e / 'stderr'), '--stdout', str(e / 'stdout')]
if a.trace_stages:
    argv += ['--env', 'ARM2X86_HOST_STAGE=1']
if a.trace_mach:
    argv += ['--env', 'ARM2X86_TRACE_MACH=1']
subprocess.run(argv + [str(app)], check=True)
pid = None
for _ in range(10):
    for row in subprocess.check_output(['/bin/ps', '-axo', 'pid=,command='], text=True).splitlines():
        fields = row.strip().split(None, 1)
        if len(fields) == 2 and fields[1] == str(exe):
            pid = int(fields[0]); break
    if pid:
        break
    time.sleep(.2)
(e / 'launch.json').write_text(json.dumps(dict(pid=pid, app=str(app),
    executable_sha256=hashlib.sha256(exe.read_bytes()).hexdigest(), observation_seconds=a.seconds), indent=2))
print('Test PID', pid, 'evidence', e, flush=True)
if pid:
    subprocess.run([sys.executable, str(r / 'tools/launch_guard.py'), '--pid', str(pid),
                    '--seconds', str(a.seconds), '--evidence-dir', str(e)], check=True)
