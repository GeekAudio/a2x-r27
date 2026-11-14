#!/usr/bin/env python3
"""Offline proposal; never edits the main patch builder or live runtime.
Integration: call append_swift_async_hooks(host, code, destination,
dispatch_cache, sys.argv) inside --long-double-abi, after cache is created.
It appends to the builder's existing header code and returns exact hook ranges.
The diagnostic helper MUST be nonthrowing, read-only, reentrancy-safe and
preserve ordinary C callee-saved registers/control state (and errno).
"""
from pathlib import Path
import argparse, hashlib, json, struct

HOOKS=((0x231830,bytes.fromhex('554889e5534154'),22,'swift_door'),
       (0x22f60,bytes.fromhex('554889e54157'),23,'interp_run'))

def append_swift_async_hooks(host, code, destination, dispatch_cache, flags):
    if '--trace-swift-async' not in flags and '--swift-async-optionals' not in flags: return []
    assert '--long-double-abi' in flags, 'Swift trace requires the extension'
    assert '--cache-bridge-dispatch' in flags and dispatch_cache is not None
    assert dispatch_cache == -0x1000, 'r27 cache page layout changed'
    records=[]
    def emit(h): code.extend(bytes.fromhex(h))
    def relative(h,target):
        emit(h); code.extend(struct.pack('<i',target-(destination+len(code)+4)))
    for entry,original,operation,name in HOOKS:
        assert host[entry:entry+len(original)]==original,(name,'entry changed')
        start=destination+len(code)
        # entry rsp is normally 8 mod 16; preserve all nine volatile GPRs.
        emit('50575652514150415141524153')
        relative('4c8b1d',dispatch_cache)  # cache slot0, not the FFI cache slot8
        emit('4d85db'); empty=len(code); emit('0f8400000000')
        # dispatcher(base, operation, original target, original xs, 0, 0)
        emit('4889f14889fa')              # xs->rcx, target->rdx before clobber
        emit('be'+struct.pack('<I',operation).hex())
        relative('488d3d',0)              # actual runtime base, ASLR-safe
        emit('4531c04531c9')
        # swift_door already realigns unconditionally: its source records a
        # historical entry rsp that was 8 off. Do not insert an unaligned C
        # call BEFORE that original and-rsp instruction. Save exact stack,
        # align down, allocate a restoration slot, and restore after the call.
        emit('4889e04883e4f04883ec1048890424')
        call_offset=destination+len(code)
        emit('41ffd3')                    # C helper call; return discarded
        emit('488b2424')                  # exact pre-alignment rsp
        skip=len(code)
        struct.pack_into('<i',code,empty+2,skip-empty-6)
        emit('415b415a41594158595a5e5f58')
        code.extend(original)            # exact original prologue, same stack
        relative('e9',entry+len(original))
        end=destination+len(code)
        assert end<=0x2a80,'Header cave overflow'
        assert host[start:end]==bytes(end-start),'Header cave not empty'
        host[entry:entry+len(original)]=b'\xe9'+struct.pack('<i',start-entry-5)+b'\x90'*(len(original)-5)
        records.append(dict(name=name,entry=entry,operation=operation,stub=start,
            end=end,call=call_offset,resume=entry+len(original),original=original.hex(),
            bytes=bytes(code[start-destination:end-destination]).hex()))
    return records

def has_cache(host):
    n,sz=struct.unpack_from('<II',host,16); off=32
    for _ in range(n):
        kind,size=struct.unpack_from('<II',host,off)
        if kind==0x19 and host[off+8:off+24].rstrip(b'\0')==b'__A2XDATA':
            addr,length=struct.unpack_from('<QQ',host,off+24)
            assert addr==0x3fffff000 and length==0x1000
            return True
        off+=size
    return False

def main():
    root=Path(__file__).resolve().parent.parent
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--input',type=Path,default=root/'work/deployment-v34/payload/a2xhost-mac.unsigned')
    p.add_argument('--output',type=Path,default=root/'work/swift-boundary-hook-preview.unsigned')
    p.add_argument('--start',type=lambda s:int(s,0),default=0x2000)
    a=p.parse_args(); a.output=a.output.resolve()
    assert a.output.is_relative_to(root/'work') and a.output!=a.input.resolve()
    raw=a.input.read_bytes(); host=bytearray(raw); assert has_cache(host)
    code=bytearray()
    records=append_swift_async_hooks(host,code,a.start,-0x1000,
        ['--trace-swift-async','--long-double-abi','--cache-bridge-dispatch'])
    host[a.start:a.start+len(code)]=code
    a.output.write_bytes(host)
    info={'input':str(a.input),'input_sha256':hashlib.sha256(raw).hexdigest(),
          'output':str(a.output),'output_sha256':hashlib.sha256(host).hexdigest(),
          'diagnostic_only':True,'signed':False,'installed':False,'records':records}
    (root/'work/swift-boundary-hook-proposal.json').write_text(json.dumps(info,indent=2)+'\n')
    print(json.dumps(info,indent=2))
if __name__=='__main__': main()
