"""Route the pinned runtime's own TLV thunk before generic ABI selection.

Darwin ARM64 TLV preserves all argument registers except x0/x16/x17. The
unnamed-pointer fallback selects swiftcc for this ordinary C helper and then
writes Swift return registers over live guest arguments. Reuse the existing
register-preserving stack-probe completion, including tail-return handling.
"""
import struct

def append_tlv_preserving_door(host, code, destination):
    entry=0x23A0C
    assert host[entry:entry+5] == bytes.fromhex('e8cffbfdff')
    assert host[0x239FE:0x23A05] == bytes.fromhex('4c8bad90f7ffff')
    assert host[0x23B86:0x23B99] == bytes.fromhex('488b8580f7ffff48898590f7ffffbb06000000')
    start=destination+len(code)
    def emit(h):code.extend(bytes.fromhex(h))
    def relative(h,target):
        emit(h);code.extend(struct.pack('<i',target-(destination+len(code)+4)))
    relative('488d05',0x2A5E0)       # exact runtime-owned TLV helper, not a name guess
    emit('4939c5')                   # cmp rax,r13 (actual native target)
    other=len(code);emit('0f8500000000')
    emit('488bbd90f6ffff')            # original guest x0: TLV descriptor
    relative('e8',0x2A5E0)          # one-argument native C helper
    emit('48898590f6ffff')            # write only the real TLV pointer result
    relative('e9',0x23B86)          # pc=lr, sentinel check, republish; no argw reset
    normal=destination+len(code)
    struct.pack_into('<i',code,other+2,normal-(destination+other+6))
    relative('e8',0x35E0)           # displaced original names-generation call
    relative('e9',entry+5)
    assert destination+len(code)<=0x26A0
    host[entry:entry+5]=b'\xe9'+struct.pack('<i',start-entry-5)
    return {'entry':entry,'stub':start,'end':destination+len(code),'helper':0x2A5E0,
            'changes_guest_x0_only':True,'preserves_argw':True}
