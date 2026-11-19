#!/bin/bash
# Post-install checks (run after reboot).
set -uo pipefail
echo "== carrier text marker in cache:"
python3 - <<'PY'
data = open('/System/Library/dyld/dyld_shared_cache_x86_64', 'rb').read(0x400)
import struct
off, count = struct.unpack_from('<II', data, 16)
f = open('/System/Library/dyld/dyld_shared_cache_x86_64', 'rb')
f.seek(off)
maps = [struct.unpack('<QQQII', f.read(32)) for _ in range(count)]
addr = 0x7ff827f71ec0
for m in maps:
    if m[0] <= addr < m[0] + m[1]:
        f.seek(m[2] + addr - m[0]); print('carrier:', f.read(16)); break
else:
    print('carrier address not mapped')
PY
echo "== identities list:"
ls -la /usr/lib/hao/native-identities 2>&1
cat /usr/lib/hao/native-identities 2>/dev/null
echo "== reference anchor apple:"
codesign --verify --arch arm64e -R='anchor apple' /usr/lib/hao/originals/usr/libexec/airportd 2>&1 | tail -1
echo "== entry jump check (x86_64):"
cat > /tmp/_wifi_codeid_hook_check.c <<'C'
#include <dlfcn.h>
#include <stdio.h>
int main(void) {
  void *h = dlopen("/System/Library/Frameworks/Security.framework/Versions/A/Security", RTLD_NOW);
  const char *n[] = {"SecCodeCheckValidityWithErrors", "SecStaticCodeCheckValidityWithErrors"};
  for (int i = 0; i < 2; i++) {
    unsigned char *b = (unsigned char *)dlsym(h, n[i]);
    printf("%s: %02x %02x %02x %02x %02x %02x\n", n[i], b[0], b[1], b[2], b[3], b[4], b[5]);
  }
  return 0;
}
C
clang -arch x86_64 -o /tmp/_wifi_codeid_hook_check /tmp/_wifi_codeid_hook_check.c 2>/dev/null && /tmp/_wifi_codeid_hook_check
