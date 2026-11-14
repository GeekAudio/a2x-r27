#!/usr/bin/env python3
"""Build our own regression guests; run native, negative and repaired controls."""
import argparse, hashlib, json, os, pathlib, subprocess
p=argparse.ArgumentParser()
for name in ['host','clang','swiftc','sdk','ld-dir','output']:
    p.add_argument('--'+name,type=pathlib.Path,required=True)
p.add_argument('--baseline-host',type=pathlib.Path)
p.add_argument('--previous-host',type=pathlib.Path,help='five-patch v4 host: semantic query negative control')
p.add_argument('--previous-search-host',type=pathlib.Path,help='six-patch v5 host: path filter negative control')
p.add_argument('--previous-boundary-host',type=pathlib.Path,help='seven-patch v6 negative controls for blocks and literals')
p.add_argument('--source',type=pathlib.Path,help='patched candidate source for mixed-page unit test')
p.add_argument('--previous-private-host',type=pathlib.Path,help='v7 negative controls for private Spotlight block imports')
p.add_argument('--repeat',type=int,default=10)
a=p.parse_args(); out=a.output.resolve()
if out.exists(): p.error('output must not exist')
if str(out).startswith(('/System/','/Library/','/usr/','/bin/','/sbin/')):
    p.error('output must be outside system directories')
if not 1<=a.repeat<=100: p.error('repeat must be 1..100')
out.mkdir(parents=True)
tests=pathlib.Path(__file__).resolve().parent.parent/'tests'
env=os.environ.copy()
for k in ['A2X_GUEST','DYLD_INSERT_LIBRARIES']: env.pop(k,None)
env['OBJC_DEBUG_WEAK_ERRORS']='FATAL'
buildlog=(out/'compile.log').open('wb')
def compile(args):
    subprocess.run(list(map(str,args)),env=env,stdout=buildlog,stderr=subprocess.STDOUT,check=True)
cc=[a.clang,'-isysroot',a.sdk,'-fuse-ld='+str(a.ld_dir/'ld')]
for name in ['function-lifetime','function-return','destructor-lifetime']:
    compile(cc+['-arch','arm64','-std=c++17','-stdlib=libc++',
        '-isystem',a.sdk/'usr/include/c++/v1','-O1',
        *(['-fobjc-arc'] if name=='destructor-lifetime' else []),
        tests/(name+'.mm'),'-framework','Foundation','-lc++','-o',out/name])
compile(cc+['-arch','arm64','-O1','-DA2X_DIRECT_SWIFT_METADATA',tests/'swift-optional-layout.c',
    '-L'+str(a.sdk/'usr/lib/swift'),'-lswiftCore','-lobjc','-o',out/'metadata-layout'])
compile(cc+['-arch','x86_64','-O2','-dynamiclib','-DNATIVE_CALLEE',tests/'node-query.c','-o',out/'node-native.dylib'])
compile(cc+['-arch','arm64','-O1',tests/'node-query.c','-Wl,-undefined,dynamic_lookup','-o',out/'node-query'])
compile(cc+['-arch','x86_64','-O2','-dynamiclib','-DNATIVE_CALLEE',tests/'semantic-query.c','-o',out/'semantic-native.dylib'])
compile(cc+['-arch','arm64','-O1',tests/'semantic-query.c','-Wl,-undefined,dynamic_lookup','-o',out/'semantic-query'])
compile(cc+['-arch','x86_64','-O1',tests/'semantic-query.c',out/'semantic-native.dylib','-o',out/'semantic-query-native'])
compile(cc+['-arch','x86_64','-O2','-dynamiclib','-DNATIVE_CALLEE',tests/'path-filter.c','-o',out/'path-filter-native.dylib'])
compile(cc+['-arch','arm64','-O1',tests/'path-filter.c','-Wl,-undefined,dynamic_lookup','-o',out/'path-filter'])
compile(cc+['-arch','x86_64','-O1',tests/'path-filter.c',out/'path-filter-native.dylib','-o',out/'path-filter-native'])
compile(cc+['-arch','x86_64','-O1','-dynamiclib','-DNATIVE_PROBE',tests/'block-boundary.c','-o',out/'block-fault-probe.dylib'])
for name in ['block-boundary','literal-boundary']:
    for arch in ['x86_64','arm64']:
        compile(cc+['-arch',arch,'-O1','-fblocks',tests/(name+'.c'),'-Wl,-undefined,dynamic_lookup','-o',out/(name+'-'+arch)])
if a.source:
    compile(cc+['-arch','x86_64','-O2','-I',a.source/'interp',tests/'literal-pages.c','-o',out/'literal-pages'])
for source,define,library in [('mds-private-blocks','NATIVE_MDS_MOCK','mds-mock'),('mds-block-boundary','NATIVE_MDS_PROBE','mds-probe')]:
    compile(cc+['-arch','x86_64','-O1','-fblocks','-dynamiclib','-D'+define,tests/(source+'.c'),'-o',out/(library+'.dylib')])
    for arch in ['x86_64','arm64']:
        compile(cc+['-arch',arch,'-O1','-fblocks',tests/(source+'.c'),'-Wl,-undefined,dynamic_lookup','-o',out/(source+'-'+arch)])
swift=tests/'swift-async'
for arch in ['x86_64','arm64']:
    obj=out/('ProbeNode.'+arch+'.o')
    compile(cc+['-arch',arch,'-c',swift/'ProbeNode.m','-o',obj])
    compile([a.swiftc,'-target',arch+'-apple-macosx27.2','-sdk',a.sdk,
        '-module-cache-path',out/'module-cache','-I',swift,'-O','-parse-as-library',
        swift/'TaskGroupOptional.swift',obj,'-Xlinker','-lobjc','-o',out/('taskgroup-'+arch)])
buildlog.close()
results=[]
def run(label,guest,host=None,expected=0,extra=None,signature=None):
    e=env.copy()
    if host: e['A2X_GUEST']=str(guest)
    if extra: e.update(extra)
    result=subprocess.run([str(host or guest)],env=e,stdout=subprocess.PIPE,stderr=subprocess.PIPE,timeout=60)
    (out/(label+'.stdout')).write_bytes(result.stdout)
    (out/(label+'.stderr')).write_bytes(result.stderr)
    ok=result.returncode==0 if expected==0 else result.returncode!=0
    if signature: ok=ok and signature in result.stderr
    if expected==0:
        ok=ok and (b'PASS:' in result.stdout or b'600 checks passed' in result.stdout or b'0 mismatches' in result.stdout)
    results.append({'test':label,'exit_code':result.returncode,'expected_success':expected==0,'passed':ok})
    (out/'results.json').write_text(json.dumps(results,indent=2)+'\n')
    if not ok: raise RuntimeError('regression failed: '+label)
run('native-taskgroup',out/'taskgroup-x86_64')
run('native-semantic',out/'semantic-query-native')
run('native-path-filter',out/'path-filter-native')
boundary_env={'DYLD_INSERT_LIBRARIES':str(out/'block-fault-probe.dylib')}
for name in ['block-boundary','literal-boundary']:
    run('native-'+name,out/(name+'-x86_64'),extra=boundary_env)
    if a.previous_boundary_host:
        run('previous-'+name,out/(name+'-arm64'),a.previous_boundary_host,expected=1,extra=boundary_env,signature=b'faults==0')
    run('patched-'+name,out/(name+'-arm64'),a.host,extra=boundary_env)
if a.source: run('mixed-literal-pages',out/'literal-pages')
for source,library in [('mds-private-blocks','mds-mock'),('mds-block-boundary','mds-probe')]:
    extra={'DYLD_INSERT_LIBRARIES':str(out/(library+'.dylib'))}
    run('native-'+source,out/(source+'-x86_64'),extra=extra)
    if a.previous_private_host:
        run('previous-'+source,out/(source+'-arm64'),a.previous_private_host,expected=1,extra=extra,signature=b'faults==0')
    run('patched-'+source,out/(source+'-arm64'),a.host,extra=extra)

semantic_env={'DYLD_INSERT_LIBRARIES':str(out/'semantic-native.dylib')}
path_filter_env={'DYLD_INSERT_LIBRARIES':str(out/'path-filter-native.dylib')}
if a.previous_search_host:
    run('previous-path-filter',out/'path-filter',a.previous_search_host,expected=1,
        extra=path_filter_env,signature=b'context==&contexts[0] || context==&contexts[1]')
if a.previous_host:
    run('previous-semantic',out/'semantic-query',a.previous_host,expected=1,
        extra=semantic_env,signature=b'q.word[i]==(d ? token+10+i : 0)')
if a.baseline_host:
    run('baseline-taskgroup',out/'taskgroup-arm64',a.baseline_host,expected=1,signature=b'signal SIGSEGV fault 0x2')
    run('baseline-destructors',out/'destructor-lifetime',a.baseline_host,expected=1,signature=b'destroyed==constructed')
    run('baseline-node',out/'node-query',a.baseline_host,expected=1,
        extra={'DYLD_INSERT_LIBRARIES':str(out/'node-native.dylib')},signature=b'q.word[i]==UINT64_C')
    run('baseline-semantic',out/'semantic-query',a.baseline_host,expected=1,
        extra=semantic_env,signature=b'q.word[i]==(d ? token+10+i : 0)')
    run('baseline-path-filter',out/'path-filter',a.baseline_host,expected=1,
        extra=path_filter_env,signature=b'context==&contexts[0] || context==&contexts[1]')
for name in ['function-lifetime','function-return','destructor-lifetime','metadata-layout']:
    run('patched-'+name,out/name,a.host)
run('patched-node',out/'node-query',a.host,extra={'DYLD_INSERT_LIBRARIES':str(out/'node-native.dylib')})
run('patched-semantic',out/'semantic-query',a.host,extra=semantic_env)
run('patched-path-filter',out/'path-filter',a.host,extra=path_filter_env)
for i in range(a.repeat): run('patched-taskgroup-'+str(i+1),out/'taskgroup-arm64',a.host)
(out/'manifest.json').write_text(json.dumps({'host_sha256':hashlib.sha256(a.host.read_bytes()).hexdigest(),
    'swift_async_checks':a.repeat*600,'runs':len(results),'all_passed':True,
    'generated_guests':{v.name:hashlib.sha256(v.read_bytes()).hexdigest() for v in out.iterdir() if v.is_file() and (v.name.startswith('taskgroup-') or v.name in ['function-lifetime','function-return','destructor-lifetime','metadata-layout','node-query','semantic-query','semantic-query-native','path-filter','path-filter-native'])}},indent=2)+'\n')
print(json.dumps({'runs':len(results),'all_passed':True,'async_checks':a.repeat*600}))
