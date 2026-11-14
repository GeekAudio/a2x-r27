"""Stage diagnostic fixes for the installed A2X r27 runtime; never install them.

Candidates require independent startup validation before any system deployment.
"""
from pathlib import Path
import struct
import sys
import hashlib
import subprocess

root = Path(__file__).resolve().parent
def value_option(name, default):
    if name not in sys.argv:
        return default
    index=sys.argv.index(name)
    assert index+1<len(sys.argv), f'{name} requires a value'
    return sys.argv[index+1]

host = bytearray(Path(value_option('--input-runtime', '/usr/libexec/a2x/a2xhost-mac.unsigned')).read_bytes())
assert hashlib.sha256(host).hexdigest() == '60f1dc11f7ddf110f2d5c8463f9d49408b502c08fd9742068c97b50c7ad6c635'
hook = 0xF6B8
# Unused, zero-filled padding in the executable __TEXT mapping, after the
# complete load-command area (ends at 0xa48) and before __text (starts 0x2a80).
# Keep space for the existing signing/routing tools to add their load commands.
destination = 0x1000
separate_header_code = '--separate-header-code' in sys.argv
trampoline_shift = 0x1800 if separate_header_code else 0
expected = bytes.fromhex('803b2f0f8519010000')
assert host[hook:hook + len(expected)] == expected
code = bytearray()


def emit(value):
    code.extend(bytes.fromhex(value))


def relative(opcode, target):
    code.extend(bytes.fromhex(opcode))
    code.extend(struct.pack('<i', target - (destination + len(code) + 4)))


# Legacy main-image path resolution is retained only for old candidate builds.
# The caller-relative entry hook below resolves before RTLD_NOLOAD and must not
# fall back to this main-only hook when a caller-relative path is absent.
if '--caller-relative-dlopen' not in sys.argv:
    emit('803b40')                       # cmpb $'@', (%rbx)
    branch = len(code)
    emit('0f8500000000')                 # jne normal
    emit('4189f6')                       # mov %esi, %r14d
    emit('4889df')                       # mov %rbx, %rdi
    relative('488d35', 0x31CE58)          # lea guest executable pathname, %rsi
    emit('488d95d0f7ffff')                # lea -0x830(%rbp), %rdx
    relative('e8', 0xB4F0)               # existing guest LC_RPATH resolver
    emit('4489f6')
    emit('85c0')
    skip = len(code)
    emit('0f8400000000')                 # je normal
    emit('488d9dd0f7ffff')                # lea resolved pathname, %rbx
    if '--trace' in sys.argv:
        emit('4889df')
        relative('e8', 0x25945E)          # strlen(resolved)
        emit('4889c2bf020000004889de')
        relative('e8', 0x2594BE)          # write(2, resolved, length)
        emit('4489f6')
    normal = len(code)
    emit('803b2f')                       # original absolute-path test
    relative('0f85', 0xF7DA)
    relative('e9', 0xF6C1)
    for offset in (branch, skip):
        struct.pack_into('<i', code, offset + 2, normal - (offset + 6))

# Canonical image names prevent duplicate images in cyclic dependencies that
# use different @loader_path/../../../ spellings for the same framework.
# op18 canonicalizes its explicit C output argument after the original resolver
# returns. It must not also use the old branch-private stack-slot tail hook.
if '--caller-relative-dlopen' not in sys.argv:
    # The legacy tail hook reads rbp-0x2068. Originally ONLY @rpath initializes
    # that slot (B646); @loader_path/@executable_path keep the output in r13.
    # Capture the original output r14 before any recognized-prefix branch.
    entry = 0xB579
    original = bytes.fromhex('4c89a5c0dfffff')
    assert host[entry:entry+7] == original
    start = destination + len(code)
    host[entry:entry+7] = b'\xe9'+struct.pack('<i', start-entry-5)+b'\x90'*2
    emit('4c89b598dfffff')                # save original output pathname r14
    code.extend(original)
    relative('e9', entry+7)

    start = destination + len(code)
    assert host[0xBC01:0xBC07] == bytes.fromhex('41bd01000000')
    host[0xBC01:0xBC07] = b'\xe9' + struct.pack('<i', start - 0xBC06) + b'\x90'
    emit('488bbd98dfffff')                # output pathname, initialized above
    emit('488db5d0efffff')                # scratch pathname
    relative('e8', 0x259404)              # realpath
    emit('4885c0')
    canonical_skip = len(code)
    emit('0f8400000000')
    emit('488bbd98dfffffbe00040000')
    relative('488d15', 0x25AC9C)          # "%s"
    emit('488d8dd0efffff31c0')
    relative('e8', 0x259434)              # snprintf
    canonical_end = len(code)
    struct.pack_into('<i', code, canonical_skip + 2, canonical_end - canonical_skip - 6)
    emit('41bd01000000')
    relative('e9', 0xBC07)

# libobjc can realize a guest metaclass before the translator registers its
# class. Its data then points to class_rw_t, whose ro_or_rw_ext is tagged.
# Resolve the RO view using the same representation as objc4 class_rw_t::ro().
start = destination + len(code)
assert host[0x24DF46:0x24DF4D] == bytes.fromhex('488985c8faffff')
host[0x24DF46:0x24DF4D] = b'\xe9' + struct.pack('<i', start - 0x24DF4B) + b'\x90' * 2
emit('833800')                       # cmp $0, flags(meta)
meta_done = len(code)
emit('0f8900000000')                 # jns unchanged
emit('488b4008a801')                 # ro_or_rw_ext; test tag
meta_direct = len(code)
emit('0f8400000000')
emit('4883e0fe488b00')                # unwrap ext->ro
meta_end = len(code)
for offset in (meta_done, meta_direct):
    struct.pack_into('<i', code, offset + 2, meta_end - offset - 6)
emit('833f00')                       # cmp $0, flags(class)
class_done = len(code)
emit('0f8900000000')
emit('488b7f0840f6c701')
class_direct = len(code)
emit('0f8400000000')
emit('4883e7fe488b3f')
class_end = len(code)
for offset in (class_done, class_direct):
    struct.pack_into('<i', code, offset + 2, class_end - offset - 6)
emit('488985c8faffff')
relative('e9', 0x24DF4D)

if '--realized-class-names' in sys.argv:
    # Pending guest classes can already have been realized by libobjc. Decode
    # class_rw_t::ro_or_rw_ext exactly as the registration path above does.
    # Only rax changes; the original final test supplies the original jz flags.
    entry = 0x253986
    original = bytes.fromhex('488b78184885ff')
    assert host[entry:entry+7] == original
    start = destination + len(code)
    host[entry:entry+7] = b'\xe9' + struct.pack('<i', start-entry-5) + b'\x90'*2
    emit('833800')                       # cmp $0, flags(ro_or_rw)
    realized_done = len(code)
    emit('0f8900000000')                 # jns original RO view
    emit('488b4008a801')                 # rw->ro_or_rw_ext; test tag
    realized_direct = len(code)
    emit('0f8400000000')
    emit('4883e0fe488b00')                # ext->ro
    realized_end = len(code)
    for offset in (realized_done, realized_direct):
        struct.pack_into('<i', code, offset+2, realized_end-offset-6)
    code.extend(original)
    relative('e9', entry+7)

if '--early-swift' in sys.argv:
    # Swift metadata completion can run while libobjc realizes a class. All
    # image conformance records must be discoverable before that happens.
    start = destination + len(code)
    original = bytes.fromhex('4531f68b9da4f5ffff')
    assert host[0x7085:0x708E] == original
    host[0x7085:0x708E] = b'\xe9' + struct.pack('<i', start - 0x708A) + b'\x90' * 4
    emit('534154')                   # preserve rbx/r12; call alignment stays 16
    if '--defer-load' in sys.argv:
        relative('8b05', 0x2A87D38)  # first class-map entry for this image group
        emit('8985a0f5ffff')         # unused four-byte stack slot at rbp-0xa60
    emit('8b9da4f5ffff')             # first newly loaded image
    loop = len(code)
    relative('3b1d', 0x31CBB0)       # compare image count
    done = len(code)
    emit('0f8300000000')
    emit('4c69e398060000')
    relative('488d05', 0x31CBC0)
    emit('4901c4')
    if '--early-tlv' in sys.argv:
        emit('498bbc2418020000498bb424200200004885f6')
        no_tlv = len(code)
        emit('0f8400000000')
        emit('498b942428020000498b8c24300200004d8b8424380200004885d2')
        has_data = len(code)
        emit('0f8500000000')
        emit('4c89c2')
        struct.pack_into('<i', code, has_data + 2, len(code) - has_data - 6)
        emit('4d85c0')
        no_bss = len(code)
        emit('0f8400000000')
        emit('4d03842440020000')
        end_jump = len(code)
        emit('e900000000')
        struct.pack_into('<i', code, no_bss + 2, len(code) - no_bss - 6)
        emit('4989d04901c8')
        struct.pack_into('<i', code, end_jump + 1, len(code) - end_jump - 5)
        emit('4929d0')
        relative('e8', 0x2A6A0)
        struct.pack_into('<i', code, no_tlv + 2, len(code) - no_tlv - 6)
    emit('498bbc24e8010000')
    emit('498bb424f0010000')
    emit('498b9424f8010000')
    emit('498b8c2400020000')
    emit('4d8b842408020000')
    emit('4d8b8c2410020000')
    relative('e8', 0x28A10)
    emit('ffc3')
    relative('e9', destination + loop)
    struct.pack_into('<i', code, done + 2, len(code) - done - 6)
    if '--batch-classes' in sys.argv:
        # Let the bridge resolve superclasses across the whole image group.
        # Per-image processing can initialize a dependent class before its
        # dependency's class pair has been registered.
        emit('41554156')            # preserve r13/r14
        emit('4531ed8b9da4f5ffff')
        if '--batch-categories' in sys.argv:
            emit('4531f6')          # category count
        sum_loop = len(code)
        relative('3b1d', 0x31CBB0)
        sum_done = len(code)
        emit('0f8300000000')
        emit('89d84869c0980600004c01f8488b90700100004901d5')
        if '--batch-categories' in sys.argv:
            emit('4c03b080010000')
        emit('ffc3')
        relative('e9', destination + sum_loop)
        struct.pack_into('<i', code, sum_done + 2, len(code) - sum_done - 6)
        emit('4c89efbe08000000')
        if '--batch-categories' in sys.argv:
            emit('4c01f741566a00')  # allocate combined buffer; save cat count
        relative('e8', 0x259104)      # calloc(class count, sizeof pointer)
        emit('4989c44989c68b9da4f5ffff')
        copy_loop = len(code)
        relative('3b1d', 0x31CBB0)
        copy_done = len(code)
        emit('0f8300000000')
        emit('89d84869c0980600004c01f8488bb068010000488b9070010000')
        emit('48c1e2034c89f74901d6')
        relative('e8', 0x25929C)      # memcpy into the grouped list
        emit('ffc3')
        relative('e9', destination + copy_loop)
        struct.pack_into('<i', code, copy_done + 2, len(code) - copy_done - 6)
        if '--batch-categories' in sys.argv:
            emit('4c8934248b9da4f5ffff')  # category-array start
            cat_loop = len(code)
            relative('3b1d', 0x31CBB0)
            cat_done = len(code)
            emit('0f8300000000')
            emit('89d84869c0980600004c01f8488bb078010000488b9080010000')
            emit('48c1e2034c89f74901d6')
            relative('e8', 0x25929C)
            emit('ffc3')
            relative('e9', destination + cat_loop)
            struct.pack_into('<i', code, cat_done + 2, len(code) - cat_done - 6)
        emit('4883ec1048c704240000000048c744240800000000')
        emit('4c89e74c89ee31d231c94531c04531c9')
        if '--batch-categories' in sys.argv:
            emit('488b542410488b4c2418')
        relative('e8', 0x24DB20)
        emit('4883c4104c89e7')
        if '--batch-categories' in sys.argv:
            emit('4883c410')
        relative('e8', 0x25920C)      # free grouped list
        emit('415e415d')
    emit('415c5b')
    code.extend(original)
    relative('e9', 0x708E)
    assert host[0x72D9:0x72DE] == bytes.fromhex('e832170200')
    host[0x72D9:0x72DE] = b'\x90' * 5  # moved, not repeated
    if '--early-tlv' in sys.argv:
        assert host[0x7232:0x7237] == bytes.fromhex('e869340200')
        host[0x7232:0x7237] = b'\x90' * 5
    if '--batch-classes' in sys.argv:
        # Keep category/classref/superref processing in the existing per-image
        # calls, while class pairs were handled together above.
        start = destination + len(code)
        assert host[0x719C:0x71A1] == bytes.fromhex('e87f692400')
        host[0x719C:0x71A1] = b'\xe8' + struct.pack('<i', start - 0x71A1)
        emit('31ff31f6')
        if '--batch-categories' in sys.argv:
            emit('31d231c9')
        relative('e9', 0x24DB20)

if '--defer-load' in sys.argv:
    assert '--early-tlv' in sys.argv
    # +load must run after every image's categories, class/super references,
    # callback methods and TLS descriptors have been registered. Preserve the
    # original bridge's method-discovery and invocation loop in a new entry.
    assert host[0x24F103:0x24F10A] == bytes.fromhex('488b8d70faffff')
    host[0x24F103:0x24F10A] = b'\xe9' + struct.pack('<i', 0x24F1D0 - 0x24F108) + b'\x90' * 2
    load_entry = destination + len(code)
    emit('554889e54157415641554154534881ecb8050000')
    relative('488b05', 0x319DE8)
    emit('488b00488945d04889f948898d70faffff')
    relative('e9', 0x24F10A)
    start = destination + len(code)
    assert host[0x736B:0x7372] == bytes.fromhex('488b05762a3100')
    host[0x736B:0x7372] = b'\xe9' + struct.pack('<i', start - 0x7370) + b'\x90' * 2
    emit('4585f6')
    failed = len(code)
    emit('0f8500000000')
    emit('8bbda0f5ffff')
    relative('e8', load_entry)
    struct.pack_into('<i', code, failed + 2, len(code) - failed - 6)
    relative('488b05', 0x319DE8)
    relative('e9', 0x7372)

if '--direct-load' in sys.argv:
    assert '--batch-categories' in sys.argv
    # objc_msgSend would run +initialize before +load. libobjc invokes the
    # discovered +load IMP directly, and the guest loader must do the same.
    start = destination + len(code)
    assert host[0x24F120:0x24F128] == bytes.fromhex('4c89f7e8eea20000')
    host[0x24F120:0x24F128] = b'\xe9' + struct.pack('<i', start - 0x24F125) + b'\x90' * 3
    emit('498b3cdc')                # Method from the list and matched index
    relative('e8', 0x2592C0)       # method_getImplementation
    emit('4889c34c89f7')
    relative('e8', 0x259416)       # sel_registerName("load")
    emit('4c89ff4889c6ffd3')        # IMP(class, selector), without dispatch
    relative('e9', 0x24F133)

if '--preload-cxx' in sys.argv:
    assert '--direct-load' in sys.argv
    # The existing ARM libc++ substitute is otherwise loaded only when the
    # initial dependency walk uses C++. A late dlopen can add C++ images after
    # that decision, binding ARM std::string objects to incompatible x86 code.
    # Run the existing presence check and loader for all guest processes.
    assert host[0x9FD8:0x9FDA] == bytes.fromhex('741e')
    host[0x9FD8:0x9FDA] = b'\x90\x90'
    # Start the substitute after the guest executable instead of leaving a
    # 1-GiB hole. Later dlopen allocations append to the last image, within
    # the interpreter's bounded guest address arena.
    start = destination + len(code)
    assert host[0x9F7B:0x9F85] == bytes.fromhex('48b80000004001000000')
    host[0x9F7B:0x9F85] = b'\xe9' + struct.pack('<i', start - 0x9F80) + b'\x90' * 5
    relative('488b05', 0x31CBE0)
    if '--compact-images' in sys.argv:
        emit('4805ff3f0000482500c0ffff')  # round up to the ARM 16-KiB page
    else:
        emit('4805ffffff004825000000ff')
    relative('e9', 0x9F85)

if '--complete-metaclass-super' in sys.argv:
    assert '--preload-cxx' in sys.argv
    # A dynamically completed Swift class can have a resolved superclass while
    # its metaclass's superclass is still null. The ObjC subclass chain must be
    # complete before the existing rescue path asks libobjc to realize it.
    start = destination + len(code)
    original = bytes.fromhex('4889df31f6ffd0')
    assert host[0x25372E:0x253735] == original
    host[0x25372E:0x253735] = b'\xe9' + struct.pack('<i', start - 0x253733) + b'\x90' * 2
    emit('488b0b4883790800750b488b5308488b1248895108')
    code.extend(original)
    relative('e9', 0x253735)

if '--wait-for-swift-super' in sys.argv:
    assert '--preload-cxx' in sys.argv and '--complete-metaclass-super' not in sys.argv
    # The rescue scan must not force unrelated Swift metadata whose metaclass
    # superclass has not been completed by Swift's initializer yet.
    start = destination + len(code)
    assert host[0x2536DF:0x2536EA] == bytes.fromhex('48837b08000f8424020000')
    host[0x2536DF:0x2536EA] = b'\xe9' + struct.pack('<i', start - 0x2536E4) + b'\x90' * 6
    emit('488b1348837a0800')
    relative('0f84', 0x25390E)
    emit('48837b0800')
    relative('0f84', 0x25390E)
    relative('e9', 0x2536EA)

if '--bridge-frame-pointers' in sys.argv:
    assert '--wait-for-swift-super' in sys.argv
    # All native-to-guest doors converge on the interpreter entry. When no
    # guest x29 was supplied, link to its live native bridge frame, whose
    # previous-FP/return-PC record has the same layout as an AArch64 frame.
    # Preserve an existing guest frame pointer when one was supplied.
    start = destination + len(code)
    original = bytes.fromhex('48899d90f7ffff')
    assert host[0x231B2:0x231B9] == original
    host[0x231B2:0x231B9] = b'\xe9' + struct.pack('<i', start - 0x231B7) + b'\x90' * 2
    emit('488b8578f7ffff4885c0480f44c548898578f7ffff')
    code.extend(original)
    relative('e9', 0x231B9)

if '--compact-images' in sys.argv:
    assert '--bridge-frame-pointers' in sys.argv
    # The loader reserves only 2 GiB but rounds every image end to 16 MiB.
    # A real GUI trace and the independent 160-library fixture both exhaust
    # that reservation at 0x180000000. Preserve the mapper's overlap/bounds
    # checks; allocate at ARM page granularity rather than wasting the arena.
    for offset, before, after in (
        (0x4656, 0x00FFFFFF, 0x00003FFF),
        (0x465D, 0xFF000000, 0xFFFFC000),
        (0x4692, 0x00FFFFFF, 0x00003FFF),
        (0x469E, 0xFF000000, 0xFFFFC000),
        (0x685B, 0x00FFFFFF, 0x00003FFF),
        (0x6864, 0xFF000000, 0xFFFFC000),
        (0x6B59, 0x00FFFFFF, 0x00003FFF),
        (0x6B62, 0xFF000000, 0xFFFFC000),
        (0xA341, 0x00FFFFFF, 0x00003FFF),
        (0xA34D, 0xFF000000, 0xFFFFC000),
    ):
        assert struct.unpack_from('<I', host, offset)[0] == before
        struct.pack_into('<I', host, offset, after)

if '--objc-typed-exceptions' in sys.argv:
    assert '--long-double-abi' in sys.argv  # companion maps ObjC catch-class references
    # The LSDA reader already admits exactly native __gxx_personality_v0 and
    # __objc_personality_v0 at 0x257e5..0x257fc. A later gxx-only gate skips all
    # typed Objective-C clauses and incorrectly falls into catch-all/finally.
    # Both personalities use C++ exception headers and the type_info can_catch
    # interface (objc4 objc-exception.mm); retain the existing native matcher.
    assert host[0x262B3:0x262B9] == bytes.fromhex('0f85c6000000')
    host[0x262B3:0x262B9] = b'\x90'*6

if '--fat-guest-dependencies' in sys.argv:
    assert '--compact-images' in sys.argv
    # This helper is compiled from the adjacent C source. Its scalar object
    # must contain a single, relocation-free text section. Pass the actual
    # host base through a RIP-relative stub so ASLR remains intact.
    source = root / 'work/fat-guest-dependencies.c'
    object_path = root / 'work/fat-guest-dependencies-scalar.o'
    subprocess.run([
        value_option('--compiler', '/Library/Developer/CommandLineTools/usr/bin/clang'), '-arch', 'x86_64',
        '-isysroot', value_option('--sdk', '/Library/Developer/CommandLineTools/SDKs/MacOSX.sdk'),
        '-O2', '-fno-stack-protector', '-ffreestanding', '-fno-builtin',
        '-fno-vectorize', '-fno-slp-vectorize', '-mno-red-zone',
        '-c', str(source), '-o', str(object_path),
    ], check=True, timeout=120)
    obj = object_path.read_bytes()
    assert obj[:4] == bytes.fromhex('cffaedfe')
    position = 32
    helper = None
    for _ in range(struct.unpack_from('<I', obj, 16)[0]):
        command, length = struct.unpack_from('<II', obj, position)
        if command == 0x19:
            for section in range(struct.unpack_from('<I', obj, position+64)[0]):
                item = position + 72 + section*80
                section_name = obj[item:item+16].split(b'\0')[0]
                if section_name == b'__text':
                    address, size, offset = struct.unpack_from('<QQI', obj, item+32)
                    assert address == 0 and struct.unpack_from('<I', obj, item+60)[0] == 0
                    helper = obj[offset:offset+size]
        position += length
    assert helper
    while (destination+len(code)) & 15:
        emit('90')
    start = destination + len(code)
    relative('488d35', 0)             # actual Mach-O header, second argument
    relative('e9', destination+len(code)+5)
    code.extend(helper)
    for callsite in (0x7B30, 0xBC92, 0xBCCC, 0xBD06, 0xF6C7, 0xFB9A,
                     0x10D25, 0x10DD1, 0x10E75, 0x10F28, 0x11078, 0x112AC):
        assert host[callsite] == 0xE8
        assert callsite+5+struct.unpack_from('<i', host, callsite+1)[0] == 0x7BF0
        host[callsite:callsite+5] = b'\xe8' + struct.pack('<i', start-callsite-5)

if '--long-double-abi' in sys.argv:
    assert '--fat-guest-dependencies' in sys.argv
    # Load only our translator extension. Guest code and its Objective-C
    # encodings are preserved. Ordinary ABI paths fall through unchanged.
    default_library = root / 'candidate/liba2x-long-double.dylib'
    library_path = value_option('--extension-load-path', str(default_library))
    assert Path(library_path).is_absolute()
    library = library_path.encode() + b'\0'
    assert Path(value_option('--extension-file', str(default_library))).is_file()
    ncmds, sizeofcmds = struct.unpack_from('<II', host, 16)
    command_end = 32 + sizeofcmds
    command_size = (24 + len(library) + 7) & ~7
    assert command_end + command_size < 0xF00
    assert host[command_end:command_end+command_size] == bytes(command_size)
    dylib_command = struct.pack('<IIIIII', 0xC, command_size, 24, 0, 0x10000, 0x10000)
    host[command_end:command_end+command_size] = (dylib_command + library).ljust(command_size, b'\0')
    struct.pack_into('<II', host, 16, ncmds+1, sizeofcmds+command_size)

    dispatch_cache = None
    if '--cache-bridge-dispatch' in sys.argv:
        # Add a dedicated zero-fill page. Never borrow a runtime global or
        # make executable/header pages writable. Original segment indexes,
        # file offsets and VM ranges remain unchanged (bind/rebase streams
        # address segments by index, so the new command is appended).
        load_end = command_end + command_size
        cache_command_size = 72 + 80   # segment_command_64 + section_64
        assert load_end + cache_command_size <= 0xD80, 'no command/signing headroom'
        assert host[load_end:load_end+cache_command_size] == bytes(cache_command_size)
        ranges = []
        pos = 32
        for _ in range(ncmds):
            command, size = struct.unpack_from('<II', host, pos)
            assert size >= 8 and pos + size <= command_end
            if command == 0x19:
                name, address, length = struct.unpack_from('<16sQQ', host, pos+8)
                assert name.rstrip(b'\0') != b'__A2XDATA'
                if length: ranges.append((address, address + length))
            pos += size
        assert pos == command_end
        # Signing grows __LINKEDIT. Use the verified page immediately BEFORE
        # fixed __TEXT instead, outside every original segment and guest arena.
        cache_address = 0x400000000 - 0x1000
        cache_end = cache_address + 0x1000
        assert all(cache_end <= begin or cache_address >= end for begin, end in ranges)
        assert cache_address >= 0x180000000  # outside the complete guest arena
        dispatch_cache = cache_address - 0x400000000
        assert -0x7FFF0000 <= dispatch_cache < 0x7FFF0000  # signed RIP-relative reach
        segment = struct.pack('<II16sQQQQiiII', 0x19, cache_command_size,
                              b'__A2XDATA', cache_address, 0x1000, 0, 0,
                              3, 3, 1, 0)  # maxprot/initprot READ|WRITE; never EXEC
        section = struct.pack('<16s16sQQIIIIIIII', b'__dispatch', b'__A2XDATA',
                              cache_address, 16, 0, 3, 0, 0, 1, 0, 0, 0)  # S_ZEROFILL, 8-byte alignment
        host[load_end:load_end+cache_command_size] = segment + section
        struct.pack_into('<II', host, 16, ncmds+2, sizeofcmds+command_size+cache_command_size)

    if '--trace-fatal-registers' in sys.argv:
        import runpy
        diagnostic = runpy.run_path(str(root / 'work/fatal-registers-patch-proposal.py'))
        diagnostic['append_fatal_register_hook'](host, code, destination, dispatch_cache)
    if '--trace-swift-async' in sys.argv or '--swift-async-optionals' in sys.argv:
        import runpy
        diagnostic = runpy.run_path(str(root / 'work/swift-boundary-hook-proposal.py'))
        diagnostic['append_swift_async_hooks'](host, code, destination, dispatch_cache, sys.argv)
    if '--trace-native-abort' in sys.argv:
        import runpy
        diagnostic = runpy.run_path(str(root / 'work/native-abort-hook-proposal.py'))
        diagnostic['append_native_abort_hook'](host, code, destination, dispatch_cache)

    def extension_lookup(save, restore, cache_offset):
        # r11 is caller-saved and carries the final tail-call destination.
        # Aligned x86-64 pointer loads/stores are atomic. Racing first calls
        # resolve and publish the same immutable symbol address; no initialized
        # object is published. dlsym failure remains the original NULL target.
        hit = None
        if dispatch_cache is not None:
            relative('4c8b1d', dispatch_cache + cache_offset)
            emit('4d85db')
            hit = len(code); emit('0f8500000000')
        emit(save)
        emit('48c7c7feffffff')
        name_ref = len(code); relative('488d35', 0)
        relative('e8', 0x2591AC)
        if dispatch_cache is not None:
            relative('488905', dispatch_cache + cache_offset)
        emit('4989c3' + restore)
        if hit is not None:
            struct.pack_into('<i', code, hit+2, len(code)-hit-6)
        return name_ref

    for entry, trampoline in ((0x24FBF0, 0xF00), (0x24C350, 0xF20)):
        trampoline += trampoline_shift
        original = bytes.fromhex('554889e54157')
        assert host[entry:entry+6] == original
        assert host[trampoline:trampoline+11] == bytes(11)
        host[trampoline:trampoline+11] = original + b'\xe9' + struct.pack('<i', entry+6-trampoline-11)

    def ld_dispatch(operation):
        start = destination + len(code)
        if operation == 3:
            # Pack abi/nargs so all original arguments fit a native tail call.
            emit('48c1e2204809d64889ca4c89c1')
        if operation == 5:
            emit('488b8dd0feffff')  # native matcher from r27 LSDA-reader frame
        if operation == 8:
            emit('4c89e7498d77e4488b9580faffff488b8d98faffff')
            # cls=r12, ivar entry=r15-28, ivar list / guest RO from caller frame
        if operation == 10:
            emit('4c89f74889de31d231c9')  # native category class=r14, record=rbx
        name_ref = extension_lookup('575652514883ec08', '4883c408595a5e5f', 0)
        emit('4989c94989d04889f14889fa')
        emit('be' + struct.pack('<I', operation).hex())
        relative('488d3d', 0)       # actual host base, including ASLR slide
        emit('41ffe3')               # preserve native unwind chain: tail call
        address = destination + len(code)
        struct.pack_into('<i', code, name_ref+3, address-(destination+name_ref+7))
        code.extend(b'a2x_ld_dispatch\0')
        return start

    for entry, operation in ((0x24FBF0, 0), (0x24C350, 1)):
        target = ld_dispatch(operation)
        host[entry:entry+6] = b'\xe9' + struct.pack('<i', target-entry-5) + b'\x90'
    if '--caller-relative-dlopen' in sys.argv:
        # op17 uses the guest LR to select the asking image, resolves its
        # LC_RPATH before NOLOAD, and calls this untouched entry trampoline.
        # op18 serializes every resolver caller: both dependency scanning and
        # lazy binding share its static rps buffer with explicit dlopen calls.
        for entry, trampoline, operation in ((0xF680, 0xEC0, 17), (0xB4F0, 0xEA0, 18)):
            trampoline += trampoline_shift
            original = bytes.fromhex('554889e54157')
            assert host[entry:entry+6] == original
            assert host[trampoline:trampoline+11] == bytes(11)
            host[trampoline:trampoline+11] = original+b'\xe9'+struct.pack('<i', entry+6-trampoline-11)
            target = ld_dispatch(operation)
            host[entry:entry+6] = b'\xe9'+struct.pack('<i', target-entry-5)+b'\x90'
    if '--bundle-owner-paths' in sys.argv:
        import runpy
        owner = runpy.run_path(str(root / 'work/bundle-owner-hook-proposal.py'))
        owner['append_bundle_owner_hooks'](host, code, destination, ld_dispatch(25))
    if '--dynamic-method-abi' in sys.argv:
        # Dynamic Objective-C method APIs carry an IMP's complete encoding.
        # The generic C callback door discards that signature and cannot place
        # x86 memory returns into ARM x8. Route these calls through make_imp.
        for entry,trampoline in ((0x2ab20,0xfe0),(0x2a889,0xee0)):
            trampoline += trampoline_shift
            original=bytes.fromhex('554889e54157')
            assert host[entry:entry+6]==original
            assert host[trampoline:trampoline+11]==bytes(11)
            host[trampoline:trampoline+11]=original+b'\xe9'+struct.pack('<i',entry+6-trampoline-11)
        target=ld_dispatch(15)
        host[0x2a889:0x2a88f]=b'\xe9'+struct.pack('<i',target-0x2a88e)+b'\x90'
        start=destination+len(code)
        name_ref=extension_lookup('575652514150', '4158595a5e5f', 8)
        relative('4c8d0d',0)  # sixth arg: actual host base
        emit('41ffe3')
        address=destination+len(code)
        struct.pack_into('<i',code,name_ref+3,address-(destination+name_ref+7))
        code.extend(b'a2x_dynamic_sig_door\0')
        host[0x2ab20:0x2ab26]=b'\xe9'+struct.pack('<i',start-0x2ab25)+b'\x90'
    if '--half-storage-unions' in sys.argv:
        entry, trampoline = 0x2511A0, 0xF60
        trampoline += trampoline_shift
        original=bytes.fromhex('554889e54157')
        assert host[entry:entry+6]==original
        assert host[trampoline:trampoline+11]==bytes(11)
        host[trampoline:trampoline+11]=original+b'\xe9'+struct.pack('<i',entry+6-trampoline-11)
        target=ld_dispatch(6)
        host[entry:entry+6]=b'\xe9'+struct.pack('<i',target-entry-5)+b'\x90'
    if '--empty-cxx-records' in sys.argv:
        entry, trampoline = 0x251B90, 0xF80
        trampoline += trampoline_shift
        original=bytes.fromhex('554889e54157')
        assert host[entry:entry+6]==original
        assert host[trampoline:trampoline+11]==bytes(11)
        host[trampoline:trampoline+11]=original+b'\xe9'+struct.pack('<i',entry+6-trampoline-11)
        target=ld_dispatch(7)
        host[entry:entry+6]=b'\xe9'+struct.pack('<i',target-entry-5)+b'\x90'
    if '--objc-destructors' in sys.argv:
        # add_methods already built the typed guest IMP, but discards every
        # .cxx_destruct. Redirect only its matching JZ; the constructor still
        # follows the existing capture/manual-construction path.
        branch = 0x24F617
        assert host[branch-2:branch+6] == bytes.fromhex('85c00f8453ffffff')
        assert host[0x24F620:0x24F62A] == bytes.fromhex('837dd4000f8430ffffff')
        wrapper = ld_dispatch(19)
        body = destination + len(code)
        host[branch:branch+6] = b'\x0f\x84' + struct.pack('<i', body-branch-6)
        # rsp is 16-byte aligned here. The remaining live state is callee-
        # saved or in add_methods' frame; ordinary C calls preserve it.
        # a=typed IMP, b=fixed SEL, c=Class, d=original method encoding.
        emit('4c89f7488b75b8488b55c04c89e9')
        relative('e8', wrapper)
        emit('4989c6')                       # r14 = one-argument native IMP
        relative('e9', 0x24F620)             # original add/replace selection

        # Only rebuilt classes pass this registration call. Set their native
        # destructor flag before registration and any instance allocation;
        # the companion calls objc_registerClassPair after synchronizing it.
        callsite = 0x24E673
        assert host[callsite-3:callsite+5] == bytes.fromhex('4c89e7e8a2ac0000')
        register = ld_dispatch(20)
        host[callsite:callsite+5] = b'\xe8' + struct.pack('<i', register-callsite-5)
    if '--packed-bitfield-ivars' in sys.argv:
        callsite=0x24E2BB
        assert host[callsite:callsite+5]==bytes.fromhex('e850ae0000')
        target=ld_dispatch(8)
        host[callsite:callsite+5]=b'\xe8'+struct.pack('<i',target-callsite-5)
        if '--trace-stores' in sys.argv:
            entry,trampoline=0x17290,0xFC0
            trampoline += trampoline_shift
            original=bytes.fromhex('554889e54157')
            assert host[entry:entry+6]==original
            assert host[trampoline:trampoline+11]==bytes(11)
            host[trampoline:trampoline+11]=original+b'\xe9'+struct.pack('<i',entry+6-trampoline-11)
            target=ld_dispatch(13)
            host[entry:entry+6]=b'\xe9'+struct.pack('<i',target-entry-5)+b'\x90'
    if '--trace-class-names' in sys.argv:
        # A read-only diagnostic before the pending-class name lookup. The
        # original 0x253920 prologue leaves rsp 16-byte aligned at this site.
        # Preserve all caller-saved GPRs and flags, plus x87/MXCSR/XMM0..15;
        # this baseline x86_64 host does not use AVX extension registers.
        entry = 0x253979
        original = bytes.fromhex('4b8b043c488b4020')
        assert host[entry:entry+8] == original
        target = ld_dispatch(16)
        probe = destination + len(code)
        host[entry:entry+8] = b'\xe9' + struct.pack('<i', probe-entry-5) + b'\x90'*3
        emit('9c50515256574150415141524153')  # flags + 9 GPRs = 80 bytes
        emit('4881ec00020000480fae0424')      # 512-byte aligned FXSAVE64
        emit('4b8d3c3c4c89f631d231c9')        # a=&gCls[i], b=requested name, c=d=0
        relative('e8', target)
        emit('480fae0c244881c400020000')      # FXRSTOR64, release save area
        emit('415b415a415941585f5e5a59589d')  # reverse GPR order, restore flags
        code.extend(original)
        relative('e9', entry+8)              # retain the original mask/name read
    if '--trace-assertions' in sys.argv:
        entry,trampoline=0x232060,0xFA0
        trampoline += trampoline_shift
        original=bytes.fromhex('554889e54157')
        assert host[entry:entry+6]==original
        assert host[trampoline:trampoline+11]==bytes(11)
        host[trampoline:trampoline+11]=original+b'\xe9'+struct.pack('<i',entry+6-trampoline-11)
        target=ld_dispatch(9)
        host[entry:entry+6]=b'\xe9'+struct.pack('<i',target-entry-5)+b'\x90'
        callsite=0x2346AD
        assert host[callsite:callsite+5]==bytes.fromhex('e81e4b0200')
        target=ld_dispatch(11)
        host[callsite:callsite+5]=b'\xe8'+struct.pack('<i',target-callsite-5)
    if '--category-properties' in sys.argv:
        callsite=0x24ECF9
        assert host[callsite:callsite+5]==bytes.fromhex('e812080000')
        target=ld_dispatch(10)
        host[callsite:callsite+5]=b'\xe8'+struct.pack('<i',target-callsite-5)
    if '--trace-exceptions' in sys.argv:
        entry, trampoline = 0x264E0, 0xF40
        trampoline += trampoline_shift
        original = bytes.fromhex('554889e54157')
        assert host[entry:entry+6] == original
        assert host[trampoline:trampoline+11] == bytes(11)
        host[trampoline:trampoline+11] = original+b'\xe9'+struct.pack('<i',entry+6-trampoline-11)
        target = ld_dispatch(4)
        host[entry:entry+6] = b'\xe9'+struct.pack('<i',target-entry-5)+b'\x90'
    send_dispatch = ld_dispatch(12 if '--stable-send-encodings' in sys.argv else 2)
    prep_dispatch = ld_dispatch(3)
    for callsite in (0x233C72, 0x233CC5, 0x24FAED, 0x251DCB):
        assert host[callsite] == 0xE8
        assert callsite+5+struct.unpack_from('<i', host, callsite+1)[0] == 0x2591DC
        host[callsite:callsite+5] = b'\xe8' + struct.pack('<i', prep_dispatch-callsite-5)
    if '--objc-typed-exceptions' in sys.argv:
        matcher_dispatch = ld_dispatch(5)
        assert host[0x26329:0x2632F] == bytes.fromhex('ff95d0feffff')
        host[0x26329:0x2632F] = b'\xe8'+struct.pack('<i',matcher_dispatch-0x2632E)+b'\x90'
    resume = destination + len(code)
    original = bytes.fromhex('4585ed4c89bd50f7ffff0f8ee20700004589ed4d89ee')
    assert host[0x233CE0:0x233CF6] == original
    code.extend(original[:10])
    relative('0f8e', 0x2344D2)
    code.extend(original[16:])
    relative('e9', 0x233CF6)
    # Keep the potentially throwing call's return PC inside msg_send's own
    # unwind range. Header-padding stubs have no native unwind metadata.
    native_call = bytearray.fromhex('4889efe8')
    native_call.extend(struct.pack('<i', send_dispatch-0x233CE8))
    native_call.extend(bytes.fromhex('85c00f85'))
    native_call.extend(struct.pack('<i', 0x234863-0x233CF0))
    native_call.extend(b'\xe9'+struct.pack('<i', resume-0x233CF5)+b'\x90')
    assert len(native_call) == 22
    host[0x233CE0:0x233CF6] = native_call

if '--map-trace' in sys.argv:
    assert '--trace' not in sys.argv
    # Workspace-only diagnostics: record actual requested mapping addresses.
    # Use native snprintf/write, not the guest variadic bridge being tested.
    start = destination + len(code)
    for callsite in (0x4670, 0x6832, 0x6B34, 0x9E03, 0xA1B9):
        assert host[callsite] == 0xE8
        assert callsite + 5 + struct.unpack_from('<i', host, callsite + 1)[0] == 0x4900
        host[callsite:callsite+5] = b'\xe8' + struct.pack('<i', start-callsite-5)
    emit('554889e54881ec8004000048897df8488975f0')
    relative('e8', 0x4900)
    emit('8945e0488dbd80fbffffbe40040000')
    fmt_ref = len(code)
    relative('488d15', 0)
    emit('488b4df0448b45e04c8b4df831c0')
    relative('e8', 0x259434)
    emit('89c2b83f04000039c20f47d0bf02000000488db580fbffff')
    relative('e8', 0x2594BE)
    emit('8b45e0c9c3')
    fmt_address = destination + len(code)
    struct.pack_into('<i', code, fmt_ref+3, fmt_address-(destination+fmt_ref+7))
    code.extend(b'\nA2XMAP request=%llx result=%d %s\n\0')

if '--trace' in sys.argv:
    # Record the exact image and mapper result when a dependency cannot be
    # mapped. The stage's owner pathname alone may name its parent framework.
    start = destination + len(code)
    for callsite in (0x6832, 0x6B34):
        assert host[callsite] == 0xE8
        assert callsite + 5 + struct.unpack_from('<i', host, callsite + 1)[0] == 0x4900
        host[callsite:callsite+5] = b'\xe8' + struct.pack('<i', start-callsite-5)
    emit('554889e54883ec2048897df8')
    relative('e8', 0x4900)
    emit('488945f085c0')
    map_ok=len(code)
    emit('0f8400000000')
    emit('488b7df8')
    relative('e8', 0x25945E)
    emit('4889c2bf02000000488b75f8')
    relative('e8', 0x2594BE)
    emit('8b45f083c0308845e0bf02000000488d75e0ba01000000')
    relative('e8', 0x2594BE)
    struct.pack_into('<i',code,map_ok+2,len(code)-map_ok-6)
    emit('488b45f0c9c3')
    for callsite, original, message in (
        (0x4670, 0x4900, b' root map returned '),
        (0x46DD, 0x5EB0, b' dependencies returned '),
        (0x4852, 0x6CD0, b' fixups returned '),
    ):
        start = destination + len(code)
        assert host[callsite] == 0xE8
        assert callsite + 5 + struct.unpack_from('<i', host, callsite + 1)[0] == original
        host[callsite:callsite + 5] = b'\xe8' + struct.pack('<i', start - callsite - 5)
        emit('554889e5')
        relative('e8', original)
        emit('504883ec08')
        emit('bf02000000')
        position = len(code)
        relative('488d35', 0)         # diagnostic prefix, filled below
        emit('ba' + struct.pack('<I', len(message)).hex())
        relative('e8', 0x2594BE)
        emit('488b44240883c03088442408')
        emit('bf02000000488d742408ba01000000')
        relative('e8', 0x2594BE)
        emit('48816c240830000000')    # undo ASCII bias
        emit('4883c408585dc3')
        string_address = destination + len(code)
        struct.pack_into('<i', code, position + 3, string_address - (destination + position + 7))
        code.extend(message)
    # Show the path recorded by the existing loader at the point it refuses
    # a required dependency, without changing that refusal.
    start = destination + len(code)
    assert host[0x6BA2:0x6BA7] == bytes.fromhex('b803000000')
    host[0x6BA2:0x6BA7] = b'\xe9' + struct.pack('<i', start - 0x6BA7)
    relative('488b3d', 0x3195C8)
    relative('e8', 0x25945E)
    emit('4889c2bf02000000')
    relative('488b35', 0x3195C8)
    relative('e8', 0x2594BE)
    emit('b803000000')
    relative('e9', 0x6BA7)

if '--receiver-block-probe' in sys.argv:
    import runpy
    receiver_probe = runpy.run_path(str(root / 'work/block-probe-binary-proposal.py'))
    receiver_probe['stage_receiver_block_probe'](host, destination, code)

if '--trace-plan-cache' in sys.argv:
    assert '--swift-async-optionals' in sys.argv
    # Read-only diagnostic assumes the original r27 4096-slot table. Keep
    # its two inlined find/add references pinned before observing it.
    assert host[0x232DD3:0x232DDA] == bytes.fromhex('488d0d96d08502')
    assert host[0x23493A:0x234941] == bytes.fromhex('488d052fb58502')
    assert host[0x232DCD:0x232DD3] == bytes.fromhex('81e2ff0f0000')
    assert host[0x234934:0x23493A] == bytes.fromhex('81e1ff0f0000')

if '--plan-cache-slots' in sys.argv:
    import runpy
    assert '--cache-bridge-dispatch' in sys.argv
    plan_slots = int(value_option('--plan-cache-slots', '0'))
    assert plan_slots in (8192, 16384, 32768)
    plan_capacity = runpy.run_path(str(root / 'work/plan-cache-capacity-proposal.py'))
    plan_capacity['stage_plan_cache_capacity'](host, plan_slots)

if '--preserve-tlv-registers' in sys.argv:
    import runpy
    tlv_door = runpy.run_path(str(root / 'work/tlv-preserving-door.py'))
    tlv_door['append_tlv_preserving_door'](host, code, destination)
if separate_header_code:
    import runpy
    layout = runpy.run_path(str(root / 'work/header-code-layout.py'))
    layout['stage_header_code_layout'](host, destination, len(code))
assert destination + len(code) <= (0x26A0 if separate_header_code else 0x2A80)
assert host[destination:destination + len(code)] == bytes(len(code))
host[destination:destination + len(code)] = code
if '--caller-relative-dlopen' not in sys.argv:
    host[hook:hook + 9] = b'\xe9' + struct.pack('<i', destination - hook - 5) + b'\x90' * 4
(root / 'candidate').mkdir(exist_ok=True)
name = 'a2xhost-mac-swift-first.unsigned' if '--early-swift' in sys.argv else 'a2xhost-mac.unsigned'
if '--batch-classes' in sys.argv:
    assert '--early-swift' in sys.argv
    name = 'a2xhost-mac-batch.unsigned'
if '--early-tlv' in sys.argv:
    assert '--early-swift' in sys.argv and '--batch-classes' in sys.argv
    name = 'a2xhost-mac-batch-tlv.unsigned'
if '--defer-load' in sys.argv:
    name = 'a2xhost-mac-defer-load.unsigned'
if '--batch-categories' in sys.argv:
    assert '--defer-load' in sys.argv
    name = 'a2xhost-mac-batch-categories.unsigned'
if '--direct-load' in sys.argv:
    name = 'a2xhost-mac-direct-load.unsigned'
if '--preload-cxx' in sys.argv:
    name = 'a2xhost-mac-preload-cxx.unsigned'
if '--complete-metaclass-super' in sys.argv:
    name = 'a2xhost-mac-meta-super.unsigned'
if '--wait-for-swift-super' in sys.argv:
    name = 'a2xhost-mac-wait-swift.unsigned'
if '--bridge-frame-pointers' in sys.argv:
    name = 'a2xhost-mac-frame-bridge.unsigned'
if '--compact-images' in sys.argv:
    name = 'a2xhost-mac-compact-images.unsigned'
if '--fat-guest-dependencies' in sys.argv:
    name = 'a2xhost-mac-fat-dependencies.unsigned'
if '--long-double-abi' in sys.argv:
    name = 'a2xhost-mac-long-double.unsigned'
if '--objc-typed-exceptions' in sys.argv:
    name = name.replace('.unsigned', '.objc-eh.unsigned')
if '--half-storage-unions' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.half-unions.unsigned')
if '--empty-cxx-records' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.empty-cxx.unsigned')
if '--objc-destructors' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.objc-destructors.unsigned')
if '--packed-bitfield-ivars' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.packed-ivars.unsigned')
if '--category-properties' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.category-properties.unsigned')
if '--cache-bridge-dispatch' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.dispatch-cache.unsigned')
if '--caller-relative-dlopen' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.caller-paths.unsigned')
if '--realized-class-names' in sys.argv:
    name = name.replace('.unsigned', '.realized-names.unsigned')
if '--trace-exceptions' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.eh-trace.unsigned')
if '--trace-class-names' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.class-name-trace.unsigned')
if '--trace-assertions' in sys.argv:
    assert '--long-double-abi' in sys.argv
    name = name.replace('.unsigned', '.assert-trace.unsigned')
if '--trace' in sys.argv:
    name = name.replace('.unsigned', '.trace.unsigned')
if '--map-trace' in sys.argv:
    name = name.replace('.unsigned', '.map-trace.unsigned')
output = Path(value_option('--output-file', str(root / 'candidate' / name))).resolve()
assert root in output.parents  # this generator never writes to installed locations
output.write_bytes(host)
print(f'Staged {len(code)} bytes of runtime fixes; no installed files changed; candidate requires validation')
