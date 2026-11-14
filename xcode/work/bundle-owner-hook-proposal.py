"""Replace the two inlined r27 bundle-prefix calculations, offline only."""
import struct
def append_bundle_owner_hooks(host,code,destination,dispatch):
    sites=[(0x1086F,bytes.fromhex('488d350dea2400'),0x10A08,0x108B4,'4c89ef'),
           (0x10B50,bytes.fromhex('4c89f7488d3529e72400'),0x10BC9,0x10B30,'4c89f7')]
    records=[]
    for entry,original,success,failure,path_arg in sites:
        assert host[entry:entry+len(original)]==original
        start=destination+len(code)
        def emit(h):code.extend(bytes.fromhex(h))
        def relative(h,target):
            emit(h);code.extend(struct.pack('<i',target-(destination+len(code)+4)))
        emit(path_arg+'be00040000')  # original path and original 1024-byte buffer limit
        relative('e8',dispatch)
        emit('4885c0')
        relative('0f84',failure)
        relative('e9',success)       # existing copy/NSBundle calls, with prefix length in rax
        assert destination+len(code)<=0x26A0
        host[entry:entry+len(original)]=b'\xe9'+struct.pack('<i',start-entry-5)+b'\x90'*(len(original)-5)
        records.append({'entry':entry,'stub':start,'success':success,'failure':failure})
    return records
