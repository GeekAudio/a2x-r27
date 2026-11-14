"""Optional OFFLINE r27 plan-cache capacity proposal; not integrated/enabled.

Input is a pinned native x86_64 r27 host. Default CLI operation is a dry run.
--write-candidate writes only a new explicitly named workspace candidate.
No signing, execution, application/system changes, or cache-content migration.
The old table stays allocated. A separate zero-fill RW/non-X segment is added,
and only the existing two table LEAs and sixteen masks are redirected.
Eight probes, key/hash, publication and actual objc dispatch remain unchanged.
"""
import argparse
import hashlib
import json
from pathlib import Path
import stat
import struct

BASE = 0x400000000
OLD_TABLE = BASE + 0x2A8FE70
OLD_SLOTS = 4096
PROBES = 8
HEADER_LIMIT = 0xD80
TABLE_REFS = [(2305491, '488d0d96d08502'), (2312506, '488d052fb58502')]
MASK_PINS = [(2305485, '81e2ff0f0000'), (2305536, '81e2ff0f0000'), (2305587, '81e2ff0f0000'), (2305638, '81e2ff0f0000'), (2305689, '81e2ff0f0000'), (2305740, '81e2ff0f0000'), (2305783, '81e2ff0f0000'), (2305826, '25ff0f0000'), (2312500, '81e1ff0f0000'), (2312566, '81e1ff0f0000'), (2312618, '81e1ff0f0000'), (2312670, '81e1ff0f0000'), (2312722, '81e1ff0f0000'), (2312774, '81e1ff0f0000'), (2312826, '81e1ff0f0000'), (2312881, '4181e6ff0f0000')]
FIND_RANGE = (0x232D97, bytes.fromhex('48b8157c4a7fb979379e488bbd98f7ffff480fafc748b94febd4273daeb2c2480faf8da8f7ffff4831c14889c848c1e8204831c889c281e2ff0f0000488d0d96d08502488b34d14885f60f846601000048393e7511488b95a8f7ffff483956080f845c0100008d500181e2ff0f0000488b34d14885f6488bbd98f7ffff0f843301000048393e7511488b95a8f7ffff483956080f84290100008d500281e2ff0f0000488b34d14885f6488bbd98f7ffff0f840001000048393e7511488b95a8f7ffff483956080f84f60000008d500381e2ff0f0000488b34d14885f6488bbd98f7ffff0f84cd00000048393e7511488b95a8f7ffff483956080f84c30000008d500481e2ff0f0000488b34d14885f6488bbd98f7ffff0f849a00000048393e7511488b95a8f7ffff483956080f84900000008d500581e2ff0f0000488b34d14885f6488bbd98f7ffff746b48393e750d488b95a8f7ffff4839560874658d500681e2ff0f0000488b34d14885f6488bbd98f7ffff744048393e750d488b95a8f7ffff48395608743a83c00725ff0f0000488b0cc14885c9488bbd98f7ffff74164839397511488b85a8f7ffff483941080f84b41c0000488bb5a8f7ffffe984020000'))
ADD_RANGE = (0x2348FC, bytes.fromhex('48b8157c4a7fb979379e490fafc748b94febd4273daeb2c2480fafcb4831c14989ce49c1ee204931ce488d3dc44f0e00e87f4a02004489f181e1ff0f0000488d052fb58502488b14c84885d20f84240200004c393a4c8bbd50f7ffff488b9da0f7ffff7511488b8da8f7ffff48394a080f8466020000418d4e0181e1ff0f0000488b14c84885d20f84e3010000488b8d98f7ffff48390a7511488b8da8f7ffff48394a080f8432020000418d4e0281e1ff0f0000488b14c84885d20f84af010000488b8d98f7ffff48390a7511488b8da8f7ffff48394a080f84fe010000418d4e0381e1ff0f0000488b14c84885d20f847b010000488b8d98f7ffff48390a7511488b8da8f7ffff48394a080f84ca010000418d4e0481e1ff0f0000488b14c84885d20f8447010000488b8d98f7ffff48390a7511488b8da8f7ffff48394a080f8496010000418d4e0581e1ff0f0000488b14c84885d20f8413010000488b8d98f7ffff48390a7511488b8da8f7ffff48394a080f8462010000418d4e0681e1ff0f0000488b34c84885f60f84df0000004889f2488b8d98f7ffff48390e7511488b8da8f7ffff48394a080f842b0100004183c6074181e6ff0f00004a8b0cf04885c90f84480100004889ca488b8598f7ffff4839014c8bbd50f7ffff488b9da0f7ffff7511488b85a8f7ffff483942080f84e5000000488d3df64d0e00e8bd480200'))


def require(ok, message):
    if not ok:
        raise ValueError(message)


def macho_commands(data):
    require(len(data) >= 32, 'short Mach-O')
    magic, cpu, subtype, kind, count, size = struct.unpack_from('<IIIIII', data)
    require((magic, cpu, kind) == (0xFEEDFACF, 0x01000007, 2),
            'expected thin native x86_64 MH_EXECUTE')
    require(0 < count <= 256 and 32 + size <= len(data), 'invalid command bounds')
    commands, segments, offset = [], [], 32
    for index in range(count):
        require(offset + 8 <= 32 + size, 'truncated command')
        command, length = struct.unpack_from('<II', data, offset)
        require(length >= 8 and length % 8 == 0 and offset + length <= 32 + size,
                'invalid command length')
        commands.append((offset, command, length))
        if command == 0x19:
            require(length >= 72, 'short segment')
            name = bytes(data[offset + 8:offset + 24]).rstrip(b'\0').decode('ascii')
            address, vm_size, file_offset, file_size = struct.unpack_from('<QQQQ', data, offset + 24)
            maximum, initial, nsects, flags = struct.unpack_from('<iiII', data, offset + 56)
            require(length == 72 + nsects * 80 and address + vm_size < 1 << 64,
                    'invalid segment/section bounds')
            segments.append(dict(index=len(segments), command_index=index,
                command_offset=offset, name=name, address=address, vm_size=vm_size,
                file_offset=file_offset, file_size=file_size, maximum=maximum,
                initial=initial, nsects=nsects, flags=flags))
        offset += length
    require(offset == 32 + size, 'command sizes disagree')
    return commands, segments, offset


def stage_plan_cache_capacity(host, slots):
    """Mutate only caller-owned offline bytes. Returns reviewable metadata."""
    require(isinstance(host, bytearray), 'caller must supply private bytearray')
    require(isinstance(slots, int) and OLD_SLOTS < slots <= 1 << 20 and
            slots & (slots - 1) == 0, 'slots must be power-of-two 8192..1048576')
    before = bytes(host)
    commands, segments, load_end = macho_commands(host)
    text = [s for s in segments if s['name'] == '__TEXT']
    require(len(text) == 1 and text[0]['address'] == BASE and
            text[0]['file_offset'] == 0, 'unexpected r27 text mapping')
    old_data = [s for s in segments if s['name'] == '__DATA' and
                s['address'] <= OLD_TABLE and OLD_TABLE + OLD_SLOTS * 8 <= s['address'] + s['vm_size']]
    require(len(old_data) == 1, 'old plan table is outside expected data segment')
    caches = [s for s in segments if s['name'] == '__A2XDATA']
    require(len(caches) == 1, 'requires existing verified dispatcher cache layout')
    cache = caches[0]
    require(cache['address'] == BASE - 0x1000 and cache['vm_size'] == 0x1000 and
            cache['file_size'] == 0 and cache['file_offset'] == 0 and
            cache['maximum'] == 3 and cache['initial'] == 3 and
            cache['nsects'] == 1 and cache['flags'] == 0,
            'unexpected dispatcher cache segment')
    require(not any(s['name'] == '__A2XPLAN' for s in segments), 'already has plan segment')
    for offset, expected in (FIND_RANGE, ADD_RANGE):
        require(host[offset:offset + len(expected)] == expected,
                f'find/add code pin mismatch at {offset:#x}')
    for offset, hex_bytes in TABLE_REFS + MASK_PINS:
        expected = bytes.fromhex(hex_bytes)
        require(host[offset:offset + len(expected)] == expected,
                f'patch byte pin mismatch at {offset:#x}')
    require(len(TABLE_REFS) == 2 and len(MASK_PINS) == 16, 'unexpected patch count')
    table_bytes = slots * 8
    vm_size = (table_bytes + 0xFFF) & ~0xFFF
    address = cache['address'] - vm_size
    require(address >= 0x180000000, 'new segment overlaps reserved guest arena')
    for old in segments:
        require(not old['vm_size'] or address + vm_size <= old['address'] or
                address >= old['address'] + old['vm_size'], 'segment overlap')
    command_size = 72 + 80
    require(load_end + command_size <= HEADER_LIMIT, 'no command/signing headroom')
    require(host[load_end:load_end + command_size] == bytes(command_size),
            'load-command extension is not zero padding')
    segment = struct.pack('<II16sQQQQiiII', 0x19, command_size, b'__A2XPLAN',
                          address, vm_size, 0, 0, 3, 3, 1, 0)
    section = struct.pack('<16s16sQQIIIIIIII', b'__plans', b'__A2XPLAN',
                          address, table_bytes, 0, 3, 0, 0, 1, 0, 0, 0)
    host[load_end:load_end + command_size] = segment + section
    count, old_size = struct.unpack_from('<II', host, 16)
    struct.pack_into('<II', host, 16, count + 1, old_size + command_size)
    changed_ranges = [(16, 24), (load_end, load_end + command_size)]
    for offset, hex_bytes in TABLE_REFS:
        length = len(bytes.fromhex(hex_bytes))
        require(length == 7, 'unexpected RIP LEA length')
        displacement = address - (BASE + offset + length)
        require(-(1 << 31) <= displacement < 1 << 31, 'table outside RIP reach')
        struct.pack_into('<i', host, offset + 3, displacement)
        changed_ranges.append((offset + 3, offset + 7))
    for offset, hex_bytes in MASK_PINS:
        length = len(bytes.fromhex(hex_bytes))
        require(host[offset + length - 4:offset + length] == struct.pack('<I', 0xFFF),
                'unexpected mask immediate')
        struct.pack_into('<I', host, offset + length - 4, slots - 1)
        changed_ranges.append((offset + length - 4, offset + length))
    require(len(host) == len(before), 'file layout changed')
    after_commands, after_segments, after_end = macho_commands(host)
    require(after_segments[:-1] == segments, 'original segment indices/layout changed')
    require(after_end == load_end + command_size, 'command extension mismatch')
    # Every changed byte must be explained by the explicit pins or new command.
    for start, stop in sorted(changed_ranges):
        require(0 <= start <= stop <= len(host), 'invalid allowed change range')
    cursor = 0
    for start, stop in sorted(changed_ranges):
        require(host[cursor:start] == before[cursor:start], 'unexpected byte change')
        cursor = stop
    require(host[cursor:] == before[cursor:], 'unexpected trailing byte change')
    return dict(enabled_in_main_builder=False, input_sha256=hashlib.sha256(before).hexdigest(),
        output_sha256=hashlib.sha256(host).hexdigest(), slots=slots, probes=PROBES,
        old_table=hex(OLD_TABLE), table_address=hex(address), table_offset=hex(address - BASE),
        table_bytes=table_bytes, segment_vm_size=vm_size,
        appended_command_offset=hex(load_end), appended_segment_index=len(segments),
        original_segments_unchanged=True, dispatcher_cache_unchanged=True,
        patched_table_references=2, patched_masks=16,
        changed_ranges=[[hex(a),hex(b)] for a,b in changed_ranges],
        requires_resigning_before_execution=True,
        actual_application_capacity_problem_proven=False)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--input', required=True, type=Path)
    parser.add_argument('--slots', required=True, type=int)
    parser.add_argument('--output', type=Path)
    parser.add_argument('--write-candidate', action='store_true')
    args = parser.parse_args()
    host = bytearray(args.input.read_bytes())
    report = stage_plan_cache_capacity(host, args.slots)
    report['dry_run'] = not args.write_candidate
    if args.write_candidate:
        require(args.output is not None, '--write-candidate requires --output')
        require(args.output.resolve() != args.input.resolve(), 'must not overwrite input')
        with args.output.open('xb') as output:
            output.write(host)
        args.output.chmod(stat.S_IMODE(args.input.stat().st_mode))
        report['output'] = str(args.output.resolve())
    print(json.dumps(report, indent=2))


if __name__ == '__main__':
    main()
