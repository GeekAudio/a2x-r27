"""Independent, passive r27 native-abort hook; importing performs no writes.

Include native-abort-diagnostic.inc, add dispatcher operation 24, and call
append_native_abort_hook(host, code, destination, dispatch_cache) only for an
explicit diagnostic build. Uses the pre-resolved cache only. Never allocates a
fixed header trampoline, resolves a symbol, or changes the called guest code.
"""
import struct

ENTRY=0x258b80
ORIGINAL=bytes.fromhex('55415741564155')  # push rbp,r15,r14,r13

def append_native_abort_hook(host,code,destination,dispatch_cache):
    if dispatch_cache!=-0x1000:
        raise ValueError('requires initialized r27 dispatch cache slot0')
    if host[ENTRY:ENTRY+len(ORIGINAL)]!=ORIGINAL:
        raise ValueError('native-door entry differs from pinned r27 bytes')
    start=destination+len(code)
    if destination<0x1000 or start<0x1000:
        raise ValueError('the first header page is not executable cave space')
    probe=bytearray()
    def emit(h):probe.extend(bytes.fromhex(h))
    def relative(h,target):
        emit(h);probe.extend(struct.pack('<i',target-(start+len(probe)+4)))
    # Save RFLAGS and all nine volatile GPRs before testing the cache.
    emit('9c50515256574150415141524153')
    relative('4c8b1d',dispatch_cache)
    emit('4d85db');empty=len(probe);emit('0f8400000000')
    # dispatcher(base,24,target,xs,vs,asp), using original incoming values.
    emit('4989c94989d04889f14889fa')
    emit('be18000000');relative('488d3d',0)
    # Save exact stack pointer, align, and preserve x87/MXCSR/XMM0..15.
    # The host uses no AVX instructions; VEX upper lanes are not ABI inputs.
    emit('4889e04883e4f04881ec100200004889842400020000480fae0424')
    call=start+len(probe);emit('41ffd3')
    emit('480fae0c24488ba42400020000')
    restore=len(probe)
    struct.pack_into('<i',probe,empty+2,restore-empty-6)
    emit('415b415a415941585f5e5a59589d')
    probe.extend(ORIGINAL);relative('e9',ENTRY+len(ORIGINAL))
    end=start+len(probe)
    if end>0x26a0:raise ValueError('main cave would overlap relocated trampolines')
    if host[start:end]!=bytes(end-start):raise ValueError('nonempty main cave')
    replacement=b'\xe9'+struct.pack('<i',start-ENTRY-5)+b'\x90'*(len(ORIGINAL)-5)
    host[ENTRY:ENTRY+len(ORIGINAL)]=replacement
    code.extend(probe)
    return dict(entry=ENTRY,original=ORIGINAL.hex(),stub=start,end=end,
                size=len(probe),call=call,resume=ENTRY+len(ORIGINAL),operation=24,
                saved_gpr_flags_bytes=80,saved_fp_bytes=512,
                bytes=probe.hex(),guest_code_changed=False)
