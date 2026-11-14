"""Declare offline A2X extension code separately from the mutable header page.

The original runtime exposes guest Swift entry sections by extending its own
in-memory header, then makes header-only pages read-only. All continuation
stubs must live beyond that page, and first_content_off must see their code.
Only private candidate bytes are accepted; no file IO or installation here.
"""
import struct

def stage_header_code_layout(host, code_offset, code_size):
    assert isinstance(host, bytearray)
    assert code_offset == 0x1000 and 0 < code_size <= 0x26A0 - code_offset
    before_size = len(host)
    magic, cpu, subtype, kind, count, size = struct.unpack_from('<IIIIII', host)
    assert (magic, cpu, kind) == (0xFEEDFACF, 0x1000007, 2)
    end = 32 + size
    assert end + 80 <= 0xE00, 'retain room for runtime identity commands/signature'
    assert host[end:end + 80] == bytes(80)
    position, section_count, text, symtab = 32, 0, None, None
    for _ in range(count):
        command, length = struct.unpack_from('<II', host, position)
        assert length >= 8 and position + length <= end
        if command == 0x19:
            nsects = struct.unpack_from('<I', host, position + 64)[0]
            assert length == 72 + nsects * 80
            for i in range(nsects):
                section = position + 72 + 80 * i
                # Linked local relocations can encode section ordinals too.
                assert struct.unpack_from('<I', host, section + 60)[0] == 0
            if host[position + 8:position + 24].rstrip(b'\0') == b'__TEXT':
                assert text is None
                assert struct.unpack_from('<QQ', host, position + 24) == (0x400000000, 0x2BA000)
                text = (position, length, nsects, section_count + nsects)
            section_count += nsects
        elif command == 2:
            assert symtab is None
            symtab = struct.unpack_from('<IIII', host, position + 8)
        elif command == 0xB:
            # LC_DYSYMTAB external/local relocation tables are empty too.
            assert struct.unpack_from('<I', host, position + 68)[0] == 0
            assert struct.unpack_from('<I', host, position + 76)[0] == 0
        position += length
    assert position == end and text and symtab
    pos, length, nsects, ordinal = text
    assert section_count < 255 and ordinal == 9
    # Keep file offsets, segment indices, VM addresses, and symbol indices.
    insertion = pos + length
    host[insertion + 80:end + 80] = host[insertion:end]
    descriptor = struct.pack('<16s16sQQIIIIIIII', b'__a2x_code', b'__TEXT',
        0x400001000, 0x2A80 - 0x1000, 0x1000, 4, 0, 0, 0x400, 0, 0, 0)
    host[insertion:insertion + 80] = descriptor
    struct.pack_into('<I', host, pos + 4, length + 80)
    struct.pack_into('<I', host, pos + 64, nsects + 1)
    struct.pack_into('<I', host, 20, size + 80)
    symoff, nsyms, stroff, strsize = symtab
    assert symoff + nsyms * 16 <= len(host) and stroff + strsize <= len(host)
    changed_symbols = 0
    for i in range(nsyms):
        at = symoff + i * 16
        ntype, nsect = host[at + 4], host[at + 5]
        assert not ntype & 0xE0, 'unexpected debug/stab section ordinal'
        if nsect:
            assert (ntype & 0xE) == 0xE and nsect <= section_count
            if nsect > ordinal:
                host[at + 5] = nsect + 1
                changed_symbols += 1
    assert changed_symbols == 22, 'unexpected r27 section-backed symbol set'
    assert len(host) == before_size
    return {'code_section': [0x1000, 0x2A80], 'body_end': code_offset + code_size,
            'trampoline_start': 0x26A0, 'header_end': end + 80,
            'updated_symbol_section_ordinals': changed_symbols}
