"""Build and sign the workspace-only A2X r27 candidate. Never install files."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile

root = Path(__file__).resolve().parent
compiler = '/Library/Developer/CommandLineTools/usr/bin/clang'
sdk = '/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk'
parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--diagnostic', action='store_true', help='include image-mapping logs')
parser.add_argument('--system-stage', action='store_true', help='stage central-runtime paths in the workspace; never install')
parser.add_argument('--trace-assertions', action='store_true', help='log original assertion strings without changing assertion behavior')
parser.add_argument('--trace-stores', action='store_true', help='diagnose interpreted pair stores in workspace only')
parser.add_argument('--cache-bridge-dispatch', action='store_true', help='cache the immutable extension dispatch address')
parser.add_argument('--trace-class-names', action='store_true', help='observe pending class RO/RW metadata without changing lookup')
parser.add_argument('--caller-relative-dlopen', action='store_true', help='resolve guest dlopen paths using the actual calling image')
parser.add_argument('--realized-class-names', action='store_true', help='decode realized class metadata in pending class lookup')
parser.add_argument('--objc-destructors', action='store_true', help='register original guest destructors and initialize new-class destructor bookkeeping')
parser.add_argument('--trace-fatal-registers', action='store_true', help='record current guest integer state in the existing fatal report')
parser.add_argument('--trace-swift-async', action='store_true', help='observe typed Swift async return boundaries without changing values')
parser.add_argument('--swift-async-optionals', action='store_true', help='convert native Optional<Array> stream termination results to ARM representation')
parser.add_argument('--receiver-block-probe', action='store_true', help='reuse a validated ordinary receiver read when its block-probe view is unchanged')
parser.add_argument('--trace-plan-cache', action='store_true', help='include bounded read-only call-plan occupancy diagnostics')
parser.add_argument('--plan-cache-slots', type=int, help='use a separate larger call-plan table (8192, 16384 or 32768 slots)')
parser.add_argument('--candidate-label', help='isolate outputs in a named candidate subdirectory')
parser.add_argument('--separate-header-code', action='store_true', help='keep translator code outside the mutable Mach-O header page')
parser.add_argument('--trace-native-abort', action='store_true', help='observe guest state at the existing native abort boundary')
parser.add_argument('--preserve-tlv-registers', action='store_true', help='use the register-preserving ARM TLV convention for the runtime-owned thunk')
parser.add_argument('--bundle-owner-paths', action='store_true', help='resolve the innermost owning bundle of nested guest framework paths')
parser.add_argument('--foundation-collections', action='store_true', help='marshal Foundation legacy callback records using their actual C aggregate ABI')
parser.add_argument('--input-runtime', type=Path, required=True, help='Author-supplied original r27 unsigned host')
parser.add_argument('--a64-header-dir', type=Path, required=True, help='Author-supplied directory containing original a64i.h')
parser.add_argument('--entitlements', type=Path, required=True, help='Author-supplied existing runtime entitlements; not distributed')
parser.add_argument('--compiler', default=compiler)
parser.add_argument('--sdk', default=sdk)
args = parser.parse_args()
compiler, sdk = args.compiler, args.sdk
expected = '60f1dc11f7ddf110f2d5c8463f9d49408b502c08fd9742068c97b50c7ad6c635'
if hashlib.sha256(args.input_runtime.read_bytes()).hexdigest() != expected:
    parser.error('Unsupported baseline runtime SHA-256')
expected_header = '3286c464fd29fafa14767fdd52f0cfbb67565b8f14faf22879b1fc8159c57bdb'
if hashlib.sha256((args.a64_header_dir/'a64i.h').read_bytes()).hexdigest() != expected_header:
    parser.error('Unsupported a64i.h SHA-256')
if not args.entitlements.is_file(): parser.error('Missing author-supplied entitlements')
diagnostic = args.diagnostic
if args.candidate_label and (args.system_stage or not re.fullmatch(r'[a-z0-9][a-z0-9_-]{0,39}', args.candidate_label)):
    parser.error('--candidate-label requires a simple workspace label and cannot be used with --system-stage')
candidate = root / 'candidate' / ('system-stage' if args.system_stage else args.candidate_label or '')
options = [
    '--early-swift', '--batch-classes', '--early-tlv', '--defer-load',
    '--batch-categories', '--direct-load', '--preload-cxx',
    '--wait-for-swift-super', '--bridge-frame-pointers', '--compact-images',
    '--fat-guest-dependencies', '--long-double-abi', '--objc-typed-exceptions',
    '--half-storage-unions', '--empty-cxx-records', '--packed-bitfield-ivars',
    '--category-properties',
    '--stable-send-encodings',
    '--dynamic-method-abi',
]
if diagnostic:
    options.append('--map-trace')
if args.trace_assertions:
    options.append('--trace-assertions')
if args.trace_stores:
    options.append('--trace-stores')
if args.cache_bridge_dispatch:
    options.append('--cache-bridge-dispatch')
if args.trace_class_names:
    options.append('--trace-class-names')
if args.caller_relative_dlopen:
    options.append('--caller-relative-dlopen')
if args.realized_class_names:
    options.append('--realized-class-names')
if args.objc_destructors:
    options.append('--objc-destructors')
if args.trace_fatal_registers:
    options.append('--trace-fatal-registers')
if args.trace_swift_async:
    options.append('--trace-swift-async')
if args.swift_async_optionals:
    options.append('--swift-async-optionals')
    if not args.cache_bridge_dispatch:
        parser.error('--swift-async-optionals requires --cache-bridge-dispatch')
if args.receiver_block_probe:
    options.append('--receiver-block-probe')
if args.trace_plan_cache:
    if not args.swift_async_optionals:
        parser.error('--trace-plan-cache requires --swift-async-optionals')
    options.append('--trace-plan-cache')
if args.plan_cache_slots is not None:
    if args.plan_cache_slots not in (8192, 16384, 32768) or not args.cache_bridge_dispatch:
        parser.error('--plan-cache-slots requires 8192, 16384 or 32768 and --cache-bridge-dispatch')
    options.extend(['--plan-cache-slots', str(args.plan_cache_slots)])
if args.separate_header_code:
    options.append('--separate-header-code')
if args.trace_native_abort:
    if not args.cache_bridge_dispatch or not args.separate_header_code:
        parser.error('--trace-native-abort requires cache dispatch and separate header code')
    options.append('--trace-native-abort')
if args.preserve_tlv_registers:
    if not args.separate_header_code:
        parser.error('--preserve-tlv-registers requires separate header code')
    options.append('--preserve-tlv-registers')
if args.bundle_owner_paths:
    if not args.separate_header_code:
        parser.error('--bundle-owner-paths requires separate header code')
    options.append('--bundle-owner-paths')


def run(*args):
    subprocess.run([str(arg) for arg in args], check=True)


candidate.mkdir(exist_ok=True,parents=True)
with tempfile.TemporaryDirectory(prefix='a2x-build-', dir=candidate) as temporary:
    stage = Path(temporary)
    library = stage / 'liba2x-long-double.dylib'
    target_library = candidate / library.name
    load_library = Path('/usr/libexec/a2x') / library.name if args.system_stage else target_library
    plan_definitions = []
    if args.plan_cache_slots:
        plan_definitions = [f'-DA2X_PC_SLOTS={args.plan_cache_slots}',
                            f'-DA2X_PC_TABLE_OFFSET=(-{0x1000 + args.plan_cache_slots * 8})']
    run(compiler, '-arch', 'x86_64', '-isysroot', sdk, '-O2', '-Wall', '-Wextra',
        f'-DA2X_SWIFT_ASYNC_REPAIR={int(args.swift_async_optionals)}',
        f'-DA2X_PLAN_CACHE_DIAGNOSTIC={int(args.trace_plan_cache)}',
        f'-DA2X_TRAMPOLINE_SHIFT={0x1800 if args.separate_header_code else 0}',
        f'-DA2X_NATIVE_ABORT_DIAGNOSTIC={int(args.trace_native_abort)}',
        f'-DA2X_FOUNDATION_COLLECTIONS={int(args.foundation_collections)}',
        *plan_definitions,
        '-I', str(args.a64_header_dir.resolve()), '-fno-omit-frame-pointer', '-dynamiclib', '-lffi', '-lobjc', root / 'long-double-bridge.c',
        f'-Wl,-install_name,{load_library}', '-o', library)
    run('/usr/bin/codesign', '--force', '--sign', '-', library)
    run('/usr/bin/codesign', '--verify', '--strict', library)
    # New inodes avoid stale executable-page signature caches during tests.
    os.replace(library, target_library)
    suffix = ('.assert-trace' if args.trace_assertions else '') + ('.map-trace' if diagnostic else '')
    unsigned = candidate / ('a2xhost-mac.unsigned' if args.system_stage else f'a2xhost-mac-long-double.objc-eh.half-unions.empty-cxx.packed-ivars.category-properties{suffix}.unsigned')
    paths = ['--extension-load-path',str(load_library),'--extension-file',str(target_library),
             '--output-file',str(unsigned)]
    paths += ['--input-runtime',str(args.input_runtime.resolve()), '--compiler',compiler,'--sdk',sdk]
    run(sys.executable, root / 'patch-runtime-r27.py', *options, *paths)
    signed = stage / 'a2xhost-mac-repaired'
    shutil.copyfile(unsigned, signed)
    signed.chmod(0o755)
    run('/usr/bin/codesign', '--force', '--sign', '-', '--identifier', '.a2xhost-mac', '--entitlements',
        args.entitlements.resolve(), signed)
    run('/usr/bin/codesign', '--verify', '--strict', signed)
    output = candidate / ('a2xhost-mac' if args.system_stage else 'a2xhost-mac-repaired-diagnostic' if diagnostic else 'a2xhost-mac-repaired')
    os.replace(signed, output)

files = [root / 'build-candidate.py', root / 'long-double-bridge.c', root / 'patch-runtime-r27.py',
         root / 'work/rpath-caller-bridge.inc',
         root / 'work/bundle-owner-path.inc',
         root / 'work/foundation-collections-bridge.inc',
         root / 'work/foundation-collections-trace.inc',
         root / 'work/fatal-registers-helper.inc',
         root / 'work/swift-async-boundary.inc',
         root / 'work/swift-async-optional-result.inc',
         root / 'work/dispatch-cache-init.inc',
         root / 'work/fat-guest-dependencies.c', target_library, unsigned, output]
if args.trace_fatal_registers:
    files.append(root / 'work/fatal-registers-patch-proposal.py')
if args.trace_swift_async or args.swift_async_optionals:
    files.append(root / 'work/swift-boundary-hook-proposal.py')
if args.receiver_block_probe:
    files.append(root / 'work/block-probe-binary-proposal.py')
if args.trace_plan_cache:
    files.append(root / 'work/plan-cache-diagnostic.inc')
if args.plan_cache_slots:
    files.append(root / 'work/plan-cache-capacity-proposal.py')
if args.separate_header_code:
    files.append(root / 'work/header-code-layout.py')
if args.trace_native_abort:
    files.extend([root / 'work/native-abort-diagnostic.inc', root / 'work/native-abort-hook-proposal.py'])
if args.preserve_tlv_registers:
    files.append(root / 'work/tlv-preserving-door.py')
if args.bundle_owner_paths:
    files.append(root / 'work/bundle-owner-hook-proposal.py')
manifest = {
    'installed': False,
    'supported_input_runtime_sha256': '60f1dc11f7ddf110f2d5c8463f9d49408b502c08fd9742068c97b50c7ad6c635',
    'options': options,
    'foundation_collections': args.foundation_collections,
    'library_load_path': str(load_library),
    'files': {str(path.relative_to(root)): hashlib.sha256(path.read_bytes()).hexdigest() for path in files},
}
(candidate / 'build-manifest.json').write_text(json.dumps(manifest, indent=2) + '\n')
print(f'Built {output}; no installed files changed.')
