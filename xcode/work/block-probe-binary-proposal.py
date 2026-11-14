"""Workspace-only builder fragment; this file does not install a live runtime.

The caller supplies its SHA-verified r27 host bytearray and executable-padding
buffer. The block-probe paths already reject small/tagged/unaligned values and
apply a2x_block_probe_view before these calls. Only an unchanged view of a
normal message receiver uses the direct read. Aliases, non-receiver arguments,
super and direct IMP calls retain the original non-faulting Mach VM read.
"""
import struct


def stage_receiver_block_probe(host, destination, code):
    assert host[0x2320bf:0x2320ca] == bytes.fromhex('48c78598f7ffff00000000')
    assert host[0x2320b3:0x2320b9] == bytes.fromhex('899584f7ffff')
    records = []
    for callsite, index_test, view_identity in (
            (0x2322a7, '4885db', '483bb588f7ffff'),
            (0x2342c0, '4d85ff', '483bb560f7ffff')):
        # The two loop indices are rbx (simple) and r15 (generic).
        expected = b'\xe8' + struct.pack('<i', 0x259278-callsite-5)
        assert host[callsite:callsite+5] == expected
        start = destination + len(code)
        cave = bytearray.fromhex(index_test)
        branches = []
        branches.append(len(cave)); cave.extend(bytes.fromhex('7500'))
        cave.extend(bytes.fromhex('83bd84f7ffff00'))       # super == 0
        branches.append(len(cave)); cave.extend(bytes.fromhex('7500'))
        cave.extend(bytes.fromhex('4883bd98f7ffff00'))     # cls != Nil
        branches.append(len(cave)); cave.extend(bytes.fromhex('7400'))
        cave.extend(bytes.fromhex(view_identity))          # view == original v
        branches.append(len(cave)); cave.extend(bytes.fromhex('7500'))
        # Here cls was read by object_getClass on the ordinary receiver path.
        # A direct_plan starts with cls=Nil and never executes that lookup.
        # This establishes only the normal receiver's lifetime contract; an
        # alias returned by the view callback is not covered by that lookup.
        cave.extend(bytes.fromhex('488b0648890149c7000800000031c0c3'))
        # *out = *(uint64_t *)view; *copied = 8; return KERN_SUCCESS.
        slow = len(cave)
        for offset in branches:
            assert 0 <= slow-offset-2 < 128
            cave[offset+1] = slow-offset-2
        cave.extend(b'\xe9' + struct.pack('<i', 0x259278-start-len(cave)-5))
        code.extend(cave)
        host[callsite:callsite+5] = b'\xe8'+struct.pack('<i', start-callsite-5)
        records.append({'callsite':hex(callsite),'cave':hex(start),'size':len(cave),
                        'view_identity_guard':view_identity,'bytes':cave.hex()})
    # The simple path for i>=2 opaque object arguments is never patched.
    assert host[0x232369:0x23236e] == bytes.fromhex('e80a6f0200')
    return records
