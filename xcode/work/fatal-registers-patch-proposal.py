"""Offline integration fragment; importing this file never edits a binary.

Inside patch-runtime-r27.py's --long-double-abi block, after dispatch_cache is
created, gate this call with a new --trace-fatal-registers option:

    append_fatal_register_hook(host, code, destination, dispatch_cache)

Include fatal-registers-helper.inc in the extension and reserve op 21:
    if (op == 21) return a2x_log_fatal_registers(base, a);

The normal final code-capacity checks/signing/wrapper assembly remain required.
This fragment does not write, sign, install, run, or trigger a failure.
"""
import struct


def append_fatal_register_hook(host, code, destination, dispatch_cache):
    if dispatch_cache != -0x1000:
        raise ValueError("requires the verified r27 --cache-bridge-dispatch slot 0")
    entry = 0x3DF2
    original = bytes.fromhex("4d85e40f95c1")  # test r12,r12; setne cl
    if host[entry:entry + len(original)] != original:
        raise ValueError("r27 stop-record register hook bytes mismatch")

    # The stop reporter has already set its once guard and resolved
    # a64_cur_state into R12. RSP is 16-byte aligned at this exact site.
    start = destination + len(code)
    probe = bytearray()

    def emit(hex_bytes):
        probe.extend(bytes.fromhex(hex_bytes))

    def relative(hex_opcode, target):
        emit(hex_opcode)
        displacement = target - (start + len(probe) + 4)
        probe.extend(struct.pack("<i", displacement))

    # flags + RAX RCX RDX RSI RDI R8 R9 R10 R11 = 80 bytes, still aligned.
    emit("9c50515256574150415141524153")
    # Merely load the existing slot. NO call to ld_dispatch/extension_lookup:
    # those helpers could perform a first-use dlsym on this fatal path.
    relative("4c8b1d", dispatch_cache)
    emit("4d85db")
    empty_cache = len(probe)
    emit("0f8400000000")
    # The baseline host uses no AVX. Preserve x87, MXCSR and XMM0..15 with a
    # 16-byte-aligned 512-byte area, including when the diagnostic is disabled.
    emit("4881ec00020000480fae0424")
    relative("488d3d", 0)             # RDI: actual host base, including ASLR
    emit("be15000000")                # RSI: op 21
    emit("4c89e2")                    # RDX: a = published current a64* (R12)
    emit("31c94531c04531c9")           # RCX/R8/R9: b/c/d = NULL
    emit("41ffd3")                    # call existing dispatcher through R11
    emit("480fae0c244881c400020000")    # FXRSTOR64, release area
    restore = len(probe)
    struct.pack_into("<i", probe, empty_cache + 2, restore - empty_cache - 6)
    emit("415b415a415941585f5e5a59589d")
    probe.extend(original)             # replay original flags and CL result
    relative("e9", entry + len(original))

    # Construct completely before touching the caller's mutable buffers.
    replacement = b"\xe9" + struct.pack("<i", start - entry - 5) + b"\x90"
    host[entry:entry + len(original)] = replacement
    code.extend(probe)
    return {
        "entry_offset": entry, "original_hex": original.hex(),
        "probe_offset": start, "probe_size": len(probe),
        "cache_relative_offset": dispatch_cache,
        "resume_offset": entry + len(original), "operation": 21,
        "saved_gprs_and_flags_bytes": 80, "saved_fp_bytes": 512,
        "empty_cache_branch_destination": start + restore,
    }
