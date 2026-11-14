#!/usr/bin/env python3
"""Build an offline mds A2X route using the author's devkit; never install it.

Requires an existing A2X route. Preserves every Apple slice, entitlements and
the existing designated requirement. Refuses to enlarge the translation scope.
"""
import argparse, hashlib, json, pathlib, plistlib, struct, subprocess

p = argparse.ArgumentParser(description=__doc__)
for name in ('host', 'existing-route', 'devkit', 'output'):
    p.add_argument('--'+name, type=pathlib.Path, required=True)
p.add_argument('--expected-route-sha256', required=True)
a = p.parse_args()
host, route, devkit, out = [v.resolve() for v in
                          (a.host, a.existing_route, a.devkit, a.output)]
if out.exists(): p.error('output directory must not exist')
if str(out).startswith(('/System/', '/Library/', '/usr/', '/bin/', '/sbin/')):
    p.error('output must be outside system directories')

def digest(data): return hashlib.sha256(data).hexdigest()

def slices(data):
    if data[:4] != b'\xca\xfe\xba\xbe':
        raise ValueError('expected a big-endian 32-bit fat header')
    count = struct.unpack_from('>I', data, 4)[0]
    result = {}
    for n in range(count):
        cpu, sub, offset, size, align = struct.unpack_from('>IIIII', data, 8+20*n)
        if (cpu, sub) in result or offset+size > len(data):
            raise ValueError('invalid or duplicate slice')
        result[cpu, sub] = data[offset:offset+size]
    return result

def sections(data):
    if data[:4] != b'\xcf\xfa\xed\xfe': raise ValueError('expected Mach-O 64')
    result, pos = {}, 32
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        cmd, size = struct.unpack_from('<II', data, pos)
        if size < 8 or pos+size > len(data): raise ValueError('invalid load command')
        if cmd == 0x19:
            for n in range(struct.unpack_from('<I', data, pos+64)[0]):
                sec = pos+72+80*n
                name, segment = struct.unpack_from('<16s16s', data, sec)
                length, offset = struct.unpack_from('<QI', data, sec+40)
                kind = struct.unpack_from('<I', data, sec+64)[0] & 255
                if kind not in (1, 12, 18):  # zero-fill sections have no bytes
                    if offset+length > len(data): raise ValueError('section out of bounds')
                    result[segment, name] = data[offset:offset+length]
        pos += size
    return result

def codesign(*args):
    return subprocess.check_output(['/usr/bin/codesign', *map(str, args)],
                                   stderr=subprocess.PIPE)

def entitlements(path):
    return plistlib.loads(codesign('-d', '--entitlements', ':-', '-a', 'x86_64', path))

def requirement(path):
    return codesign('-d', '-r-', '-a', 'x86_64', path).decode().strip()

before, host_bytes = route.read_bytes(), host.read_bytes()
if digest(before) != a.expected_route_sha256: p.error('existing route hash mismatch')
old = slices(before)
x86 = [key for key in old if key[0] == 0x1000007]
arm = [key for key in old if key[0] == 0x100000c]
if len(x86) != 1 or len(arm) != 2 or len(old) != 3:
    p.error('expected the measured mds route: one x86_64 host and two Apple ARM slices')
if b'a2x-stop: build a2x' not in old[x86[0]]:
    p.error('existing x86_64 slice is not the expected A2X host')
old_req, old_ent = requirement(route), entitlements(route)
if old_req != 'designated => identifier ".a2xhost-mac"':
    p.error('unexpected existing route identity')
out.mkdir(parents=True)
candidate = out/'mds'
subprocess.run(['bash', str(devkit/'src/kit-scripts/a2x/mkroute.sh'),
                str(host), str(route), str(candidate)], check=True)
after = candidate.read_bytes()
new = slices(after)
assert old.keys() == new.keys(), 'architecture set changed'
assert all(old[k] == new[k] for k in arm), 'Apple slice changed'
assert sections(host_bytes) == sections(new[x86[0]]), 'host section mismatch'
assert entitlements(candidate) == old_ent, 'entitlements changed'
assert requirement(candidate) == old_req, 'designated requirement changed'
codesign('--verify', '--all-architectures', candidate)
assert route.read_bytes() == before and host.read_bytes() == host_bytes, 'input changed'
record = {
    'old_route_sha256': digest(before), 'new_route_sha256': digest(after),
    'source_host_sha256': digest(host_bytes),
    'apple_slices': {hex(k[1]): digest(old[k]) for k in arm},
    'host_sections_match': True, 'entitlements_unchanged': True,
    'entitlement_keys': len(old_ent), 'designated_requirement_unchanged': True,
    'signature_verification_passed': True, 'input_files_unchanged': True,
    'system_install_performed': False,
}
(out/'audit.json').write_text(json.dumps(record, indent=2)+'\n')
print(candidate)
