#!/usr/bin/env python3
"""Read a bounded series of Mach port inventories; never restart or modify a process.

Use native Python and the inspection privileges needed by lsmp for the target.
The output includes the local process command path: sanitize before sharing it.
"""
import argparse, datetime, json, pathlib, re, subprocess, time

p=argparse.ArgumentParser(description=__doc__)
p.add_argument('--pid',type=int,required=True)
p.add_argument('--samples',type=int,default=13)
p.add_argument('--interval',type=int,default=60,help='seconds between samples')
p.add_argument('--output',type=pathlib.Path,required=True)
a=p.parse_args()
if a.pid<=0 or not 1<=a.samples<=120 or not 1<=a.interval<=60:
    p.error('PID must be positive; samples 1..120; interval 1..60 seconds')
out=a.output.resolve()
if out.exists(): p.error('output must not exist')
if str(out).startswith(('/System/','/Library/','/usr/','/bin/','/sbin/')):
    p.error('output must be outside system directories')

def identity():
    result=subprocess.run(['/bin/ps','-p',str(a.pid),'-o','lstart=,command='],
                          capture_output=True,text=True,timeout=10)
    if result.returncode or not result.stdout.strip():
        raise RuntimeError('target process is no longer present')
    return result.stdout.strip()

initial=identity()
record={'pid':a.pid,'process_identity':initial,'interval_seconds':a.interval,'samples':[]}
for n in range(a.samples):
    if identity()!=initial: raise RuntimeError('target process identity changed')
    now=datetime.datetime.now(datetime.timezone.utc).isoformat()
    result=subprocess.run(['/usr/bin/lsmp','-p',str(a.pid)],capture_output=True,
                          text=True,timeout=45)
    if result.returncode: raise RuntimeError('lsmp failed: '+result.stderr[:300])
    if identity()!=initial: raise RuntimeError('target changed during enumeration')
    lines=result.stdout.splitlines()
    ports=sum(bool(re.match(r'^0x[0-9a-fA-F]+\s',line.strip())) for line in lines)
    if not ports: raise RuntimeError('no port rows found; check inspection access/output format')
    sample={'utc':now,'ports':ports,
            'task_id_tokens':sum('TASK_ID_TOKEN' in line for line in lines),
            'enumeration_warning_lines':len(result.stderr.splitlines())}
    record['samples'].append(sample)
    out.write_text(json.dumps(record,indent=2)+'\n')
    print(json.dumps(sample),flush=True)
    if n+1<a.samples: time.sleep(a.interval)
