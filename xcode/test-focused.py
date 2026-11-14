"""Build and run two focused runtime regressions; no system installation."""
import argparse,hashlib,json,os,pathlib,subprocess
p=argparse.ArgumentParser();p.add_argument('--candidate',type=pathlib.Path,required=True);p.add_argument('--compiler',required=True);p.add_argument('--sdk',required=True);a=p.parse_args()
root=pathlib.Path(__file__).resolve().parent;out=root/'build-focused';out.mkdir(exist_ok=True)
def run(args,**kw):return subprocess.run([str(x) for x in args],check=True,timeout=180,**kw)
common=[a.compiler,'-isysroot',a.sdk,'-O2']
tlv=out/'tlv-registers-arm64';owner=out/'bundle-owner-x86_64'
run([*common,'-arch','arm64',root/'work/fixture/tlv-registers.c',root/'work/fixture/tlv-registers-arm64.s','-o',tlv])
run([*common,'-arch','x86_64',root/'work/fixture/bundle-owner-path-test.c','-o',owner])
for file in [tlv,owner]:run(['/usr/bin/codesign','--force','--sign','-',file])
env={k:v for k,v in os.environ.items() if not k.startswith(('A2X_','ARM2X86_','DYLD_'))};env.update(A2X_GUEST=str(tlv),CFProcessPath=str(tlv))
checks=[]
for label,args,kw in [('bundle-owner',[owner],{}),('tlv',[tlv],{'executable':str(a.candidate.resolve()),'env':env})]:
 r=run(args,capture_output=True,text=True,**kw);print(r.stdout,end='');checks.append({'test':label,'exit':r.returncode,'stdout':r.stdout})
(out/'results.json').write_text(json.dumps({'candidate_sha256':hashlib.sha256(a.candidate.read_bytes()).hexdigest(),'checks':checks},indent=2)+'\n')
