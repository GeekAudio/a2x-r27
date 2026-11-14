#!/usr/bin/env python3
"""Package an A2X host in a new workspace file. Never install a system route."""
import argparse, hashlib, json, os, pathlib, plistlib, struct, subprocess, tempfile
p=argparse.ArgumentParser()
for name in ['host','info','entitlements','output']:
    p.add_argument('--'+name,type=pathlib.Path,required=True)
a=p.parse_args()
inputs=[a.host.resolve(),a.info.resolve(),a.entitlements.resolve()]
out=a.output.resolve()
if out.exists(): p.error('output must not exist; choose a new launcher path')
if out in inputs or str(out).startswith(('/System/','/Library/','/usr/','/bin/','/sbin/')):
    p.error('output must be a new workspace launcher, outside system directories')
before={str(v):hashlib.sha256(v.read_bytes()).hexdigest() for v in inputs}
image=bytearray(a.host.read_bytes())
if struct.unpack_from('<II',image)!=(0xfeedfacf,0x1000007):
    p.error('host must be a thin x86_64 Mach-O')
info=plistlib.loads(a.info.read_bytes())
payload=plistlib.dumps(info,fmt=plistlib.FMT_BINARY)
pos=32; found=False
for _ in range(struct.unpack_from('<I',image,16)[0]):
    cmd,size=struct.unpack_from('<II',image,pos)
    if cmd==0x19:
        for index in range(struct.unpack_from('<I',image,pos+64)[0]):
            section=pos+72+index*80
            if image[section:section+16].split(b'\0')[0]==b'__info_plist':
                reserved,offset=struct.unpack_from('<QI',image,section+40)
                if found or len(payload)>reserved or offset+reserved>len(image):
                    p.error('invalid or insufficient Info.plist reserve')
                image[offset:offset+reserved]=payload+bytes(reserved-len(payload))
                struct.pack_into('<Q',image,section+40,len(payload)); found=True
    pos+=size
if not found: p.error('host lacks the A2X Info.plist reserve')
out.parent.mkdir(parents=True,exist_ok=True)
with tempfile.TemporaryDirectory(prefix='.a2x-package-',dir=out.parent) as tmp:
    stage=pathlib.Path(tmp)/'launcher'
    stage.write_bytes(image); stage.chmod(0o755)
    subprocess.run(['/usr/bin/codesign','-f','-s','-','-i','.a2xhost-mac',
        '--entitlements',str(a.entitlements),str(stage)],check=True)
    subprocess.run(['/usr/bin/codesign','--verify','-R=identifier ".a2xhost-mac"',str(stage)],check=True)
    actual=subprocess.check_output(['/usr/bin/codesign','-d','--entitlements',':-',str(stage)])
    assert plistlib.loads(actual)==plistlib.loads(a.entitlements.read_bytes())
    assert before=={str(v):hashlib.sha256(v.read_bytes()).hexdigest() for v in inputs}
    # Publish a completed inode; a live executable is never truncated.
    os.replace(stage,out)
report={'launcher_sha256':hashlib.sha256(out.read_bytes()).hexdigest(),
        'input_sha256':before,'embedded_plist_bytes':len(payload),
        'entitlements_preserved':True,'input_files_unchanged':True}
out.with_suffix(out.suffix+'.json').write_text(json.dumps(report,indent=2)+'\n')
print(json.dumps(report,indent=2))
