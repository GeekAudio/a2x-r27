"""Build real ARM callbacks beyond the former function-start capacity.

Each four-byte ret in the assembly is a complete callable function. Its
LC_FUNCTION_STARTS entry needs no symbol. Enumerate them in the linked dylib,
then sign the resulting valid Mach-O. The final comparator must be retained.
"""
from pathlib import Path
import json
import struct
import subprocess

root = Path(__file__).resolve().parent.parent
tests = root / "tests"
bundle = tests / "DenseFunctions.app/Contents"
(bundle / "MacOS").mkdir(parents=True, exist_ok=True)
(bundle / "Frameworks").mkdir(exist_ok=True)
clang = str(root / "tools/clang")
common = [clang, "-target", "arm64-apple-ios26.2-macabi", "-isysroot",
          "/Library/Developer/CommandLineTools/SDKs/MacOSX27.2.sdk",
          "-B/Library/Developer/CommandLineTools/usr/bin",
          "-fuse-ld=/Library/Developer/CommandLineTools/usr/bin/ld"]
lib = bundle / "Frameworks/libdense.dylib"
subprocess.run(common + ["-dynamiclib", str(tests / "dense-functions.s"),
                        "-Wl,-install_name,@rpath/libdense.dylib", "-o", str(lib)], check=True)
data = bytearray(lib.read_bytes())
cmds = []
pos = 32
text_addr = code_addr = code_size = link = starts = symbols = None
for _ in range(struct.unpack_from("<I", data, 16)[0]):
    cmd, size = struct.unpack_from("<II", data, pos)
    if cmd == 0x19:
        name = bytes(data[pos + 8:pos + 24]).rstrip(b"\0")
        if name == b"__TEXT":
            text_addr = struct.unpack_from("<Q", data, pos + 24)[0]
            for i in range(struct.unpack_from("<I", data, pos + 64)[0]):
                sec = pos + 72 + 80 * i
                if bytes(data[sec:sec + 16]).rstrip(b"\0") == b"__text":
                    code_addr, code_size = struct.unpack_from("<QQ", data, sec + 32)
        if name == b"__LINKEDIT":
            link = len(cmds)
    if cmd == 0x26:
        starts = len(cmds)
    if cmd == 2:
        symbols = struct.unpack_from("<IIII", data, pos + 8)
    if cmd != 0x1d:  # the old signature is replaced after load-command edits
        cmds.append(bytearray(data[pos:pos + size]))
    pos += size
assert None not in (text_addr, code_addr, code_size, link, starts, symbols)
symoff, nsyms, stroff, strsize = symbols
compare = None
for i in range(nsyms):
    off, _, _, _, val = struct.unpack_from("<IBBHQ", data, symoff + 16 * i)
    end = data.find(0, stroff + off)
    if bytes(data[stroff + off:end]) == b"_dense_compare":
        compare = val
assert compare == code_addr + 4 * 4194305, (hex(compare or 0), hex(code_addr))
def uleb(value):
    out = bytearray()
    while value > 127:
        out.append((value & 127) | 128)
        value >>= 7
    out.append(value)
    return out
blob = uleb(code_addr - text_addr) + bytes([4]) * 4194305 + b"\0"
offset = (len(data) + 7) & ~7
data.extend(bytes(offset - len(data)))
data.extend(blob)
struct.pack_into("<II", cmds[starts], 8, offset, len(blob))
linkoff = struct.unpack_from("<Q", cmds[link], 40)[0]
linksize = len(data) - linkoff
struct.pack_into("<Q", cmds[link], 32, (linksize + 16383) & ~16383)
struct.pack_into("<Q", cmds[link], 48, linksize)
joined = b"".join(cmds)
struct.pack_into("<II", data, 16, len(cmds), len(joined))
data[32:pos] = joined + bytes(pos - 32 - len(joined))
lib.write_bytes(data)
subprocess.run(["/usr/bin/codesign", "-f", "-s", "-", str(lib)], check=True)
subprocess.run(["/usr/bin/codesign", "--verify", "--strict", str(lib)], check=True)
for late in (False, True):
    output = bundle / "MacOS" / ("LateMain" if late else "Main")
    command = common + ["-O1", str(tests / "dense-main.c"), "-o", str(output)]
    if late:
        command += ["-DLATE_LOAD"]
    else:
        command += ["-L" + str(lib.parent), "-ldense", "-Wl,-rpath,@loader_path/../Frameworks"]
    subprocess.run(command, check=True)
(root / "evidence/dense-fixture.json").write_text(json.dumps({
    "function_starts_in_library": 4194306,
    "final_callback": hex(compare), "code_start": hex(code_addr),
    "file_size": lib.stat().st_size,
    "metadata": "Each enumerated entry is a real ARM function; final entry is the qsort comparator."
}, indent=2))
