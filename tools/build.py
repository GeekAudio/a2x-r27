#!/usr/bin/env python3
"""Verify r27 inputs, apply minimal patches in a fresh copy, build macOS host."""
import argparse, hashlib, json, os, pathlib, shutil, subprocess, sys
p=argparse.ArgumentParser()
p.add_argument('--devkit',type=pathlib.Path,required=True)
p.add_argument('--output',type=pathlib.Path,required=True)
p.add_argument('--llvm-dir',type=pathlib.Path,required=True,help='directory containing native clang and llc')
p.add_argument('--sdk',type=pathlib.Path,required=True)
p.add_argument('--ld-dir',type=pathlib.Path,required=True)
p.add_argument('--baseline',action='store_true',help='build the unchanged negative control')
p.add_argument('--through-patch',type=int,help='apply only the first N patches for a historical negative control')
a=p.parse_args()
here=pathlib.Path(__file__).resolve().parent.parent
src=a.devkit.resolve()/'src/interpreter/candidate'
out=a.output.resolve()
patches=sorted((here/'patches').glob('*.patch'))
if a.through_patch is not None:
    if a.baseline or not 1<=a.through_patch<=len(patches):
        p.error('--through-patch must be 1..%d and cannot be combined with --baseline'%len(patches))
    patches=patches[:a.through_patch]
if a.baseline: patches=[]
if out.exists(): p.error('output must not exist; use a fresh directory')
if str(out).startswith(('/System/','/Library/','/usr/','/bin/','/sbin/')):
    p.error('output must be outside system directories')
manifest=json.loads((here/'baseline-files.json').read_text())
for rel,expected in manifest.items():
    path=src/rel
    actual=hashlib.sha256(path.read_bytes()).hexdigest() if path.exists() else None
    if actual!=expected: p.error('unexpected source input: '+rel)
names=(a.devkit/'src/interpreter/srclist.txt').read_text().split()+['a2x_flavour.h']
identity=hashlib.md5(b''.join((src/'interp'/name).read_bytes() for name in names)).hexdigest()[:8]
if identity!='51e82230': p.error('unexpected r27 source identity: '+identity)
target=out/'source/src/interpreter/candidate'
shutil.copytree(src,target)
for patch in patches:
    subprocess.run(['git','apply','--check',str(patch)],cwd=out/'source',check=True)
    subprocess.run(['git','apply',str(patch)],cwd=out/'source',check=True)
env=os.environ.copy()
for key in ['DYLD_INSERT_LIBRARIES','A2X_GUEST']:
    env.pop(key,None)
# The supplied interpreter must be native and usable; never silently use an
# arm64-only system python that this host is supposed to help build.
pybin=out/'tools'; pybin.mkdir()
(pybin/'python3').symlink_to(sys.executable)
env.update(PATH=str(pybin)+os.pathsep+env.get('PATH',''),
    ARM2X86_LLVM=str(a.llvm_dir.resolve()),HOST_SDK=str(a.sdk.resolve()),
    HOST_LD_DIR=str(a.ld_dir.resolve()),HOST_MINOS='27.2',A2X_SHIP='1',
    A2X_BUILD_ID='r27 51e82230 '+('source-baseline' if a.baseline else
        'source-prefix-'+str(a.through_patch) if a.through_patch is not None else 'finder-fixes-v15'))
host=out/'a2xhost-mac'
with (out/'build.log').open('wb') as log:
    subprocess.run(['bash','mkhost-mac3.sh',str(host)],cwd=target/'interp',
                   env=env,stdout=log,stderr=subprocess.STDOUT,check=True)
subprocess.run(['/usr/bin/codesign','-f','-s','-',str(host)],check=True)
record={'baseline_source_id':identity,'patched':not a.baseline,
        'host_sha256':hashlib.sha256(host.read_bytes()).hexdigest(),
        'clang':subprocess.check_output([str(a.llvm_dir/'clang'),'--version'],text=True),
        'llc':subprocess.check_output([str(a.llvm_dir/'llc'),'--version'],text=True).split('Registered Targets:')[0],
        'sdk':str(a.sdk.resolve()),'system_install_performed':False,
        'patches':{v.name:hashlib.sha256(v.read_bytes()).hexdigest() for v in patches}}
(out/'build.json').write_text(json.dumps(record,indent=2)+'\n')
print(host)
