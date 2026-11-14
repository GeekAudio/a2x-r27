#!/usr/bin/env python3
"""Build a bundle-aware A2X route in the workspace; never write system files."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import plistlib
import struct
import subprocess
import tempfile

p = argparse.ArgumentParser()
p.add_argument("--host", type=Path, required=True)
p.add_argument("--guest", type=Path, required=True)
p.add_argument("--app", type=Path, required=True)
p.add_argument("--guest-entitlements", type=Path, required=True,
               help="entitlements read from the original app, never from the generic A2X host")
a = p.parse_args()
root = Path(__file__).resolve().parent.parent
app = a.app.resolve()
if root not in app.parents:
    p.error("output app must remain in this isolated workspace")
info = plistlib.loads((app / "Contents/Info.plist").read_bytes())
exe = app / "Contents/MacOS" / info["CFBundleExecutable"]
payload = plistlib.dumps(info, fmt=plistlib.FMT_BINARY)
original_rights = plistlib.loads(a.guest_entitlements.read_bytes())
if not isinstance(original_rights, dict):
    p.error("original app entitlements must be a dictionary")
rights = dict(original_rights)
runtime_keys = ["com.apple.private.memorystatus", "com.apple.security.cs.allow-jit",
                "com.apple.security.cs.allow-unsigned-executable-memory",
                "com.apple.security.cs.disable-executable-page-protection",
                "com.apple.security.cs.disable-library-validation"]
for key in runtime_keys:
    rights[key] = True
image = bytearray(a.host.read_bytes())
if struct.unpack_from("<II", image) != (0xfeedfacf, 0x1000007):
    p.error("host must be thin x86_64")
guest_image = a.guest.read_bytes()
if struct.unpack_from("<II", guest_image) != (0xfeedfacf, 0x100000c):
    p.error("guest must be a converted thin arm64 app")
guest_sdk = None
pos = 32
for _ in range(struct.unpack_from("<I", guest_image, 16)[0]):
    cmd, size = struct.unpack_from("<II", guest_image, pos)
    if cmd == 0x32:
        if struct.unpack_from("<I", guest_image, pos + 8)[0] != 6:
            p.error("guest must use the Catalyst platform")
        guest_sdk = struct.unpack_from("<I", guest_image, pos + 16)[0]
    pos += size
if guest_sdk is None:
    p.error("guest has no SDK version")
pos, found = 32, False
host_sdk = None
embedded_info = False
for _ in range(struct.unpack_from("<I", image, 16)[0]):
    cmd, size = struct.unpack_from("<II", image, pos)
    if cmd == 0x32:
        if struct.unpack_from("<I", image, pos + 8)[0] != 6:
            p.error("host must use the Catalyst platform")
        host_sdk = struct.unpack_from("<I", image, pos + 16)[0]
        # UIKit's linked-on-or-after decisions belong to the app being run.
        # Preserve the native runtime's minimum OS; only its app-facing SDK
        # identity follows the guest, as it does for an untranslated program.
        struct.pack_into("<I", image, pos + 16, guest_sdk)
    if cmd == 0x19:
        for j in range(struct.unpack_from("<I", image, pos + 64)[0]):
            sec = pos + 72 + j * 80
            if image[sec:sec + 16].split(b"\0")[0] == b"__info_plist":
                reserve, off = struct.unpack_from("<QI", image, sec + 40)
                if len(payload) <= reserve:
                    image[off:off + reserve] = payload + bytes(reserve - len(payload))
                    struct.pack_into("<Q", image, sec + 40, len(payload))
                    embedded_info = True
                # This route is installed as the executable of a real .app,
                # whose complete Contents/Info.plist is CF's authority. Keep
                # the original empty fallback when its reserve is smaller;
                # never truncate or replace the app's actual dictionary.
                found = True
    pos += size
if not found:
    p.error("host has no Info.plist reserve")
if host_sdk is None:
    p.error("host has no SDK version")
with tempfile.TemporaryDirectory(dir=root / "candidate", prefix="route-") as tmp:
    host, fat, entitlements = Path(tmp) / "host", Path(tmp) / "fat", Path(tmp) / "entitlements.plist"
    host.write_bytes(image)
    entitlements.write_bytes(plistlib.dumps(rights))
    subprocess.run(["/usr/libexec/a2x/a2xroute", str(host), str(a.guest), str(fat)], check=True)
    fat.chmod(0o755)
    os.replace(fat, exe)
    subprocess.run(["/usr/bin/codesign", "--force", "--sign", "-", "--identifier", ".a2xhost-cat",
                    "--entitlements", str(entitlements), str(app)], check=True)
subprocess.run(["/usr/bin/codesign", "--verify", "--deep", "--strict", str(app)], check=True)
for arch in ["x86_64", "arm64"]:
    actual = subprocess.check_output(["/usr/bin/codesign", "--display", "--entitlements", ":-", "--arch", arch, str(exe)], stderr=subprocess.DEVNULL)
    if plistlib.loads(actual) != rights:
        raise RuntimeError("route entitlements do not match the original app plus runtime requirements")
app.with_suffix(".route.json").write_text(json.dumps({
    "original_app_entitlements": original_rights, "runtime_requirements": runtime_keys,
    "effective_entitlements": rights, "host_entitlements_imported": False,
    "original_host_sdk": host_sdk, "app_compatibility_sdk": guest_sdk,
    "embedded_info_copy": embedded_info, "full_bundle_info_authoritative": True,
    "host_sha256": hashlib.sha256(a.host.read_bytes()).hexdigest(),
    "guest_sha256": hashlib.sha256(a.guest.read_bytes()).hexdigest(),
    "executable_sha256": hashlib.sha256(exe.read_bytes()).hexdigest()}, indent=2))
print(exe)
