#!/bin/bash
# Post-install checks (run after reboot).
set -uo pipefail
echo "== carrier marker in the x86_64 cache:"
python3 - <<'PY'
import struct
path = '/System/Library/dyld/dyld_shared_cache_x86_64'
head = open(path, 'rb').read(0x400)
off, count = struct.unpack_from('<II', head, 16)
f = open(path, 'rb'); f.seek(off)
maps = [struct.unpack('<QQQII', f.read(32)) for _ in range(count)]
addr = 0x7ff827f71ec0
for m in maps:
    if m[0] <= addr < m[0] + m[1]:
        f.seek(m[2] + addr - m[0]); print('first bytes:', f.read(16)); break
else:
    print('carrier address not mapped (cache rebuilt?)')
PY
echo "== identity list:"
ls -la /usr/lib/hao/native-identities 2>&1
cat /usr/lib/hao/native-identities 2>/dev/null
echo "== reference satisfies anchor apple:"
codesign --verify --arch arm64e -R='anchor apple' /usr/lib/hao/originals/usr/libexec/airportd 2>&1 | tail -1
echo "== Security entry jumps (x86_64):"
cat > /tmp/_wifi_identity_check.c <<'C'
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
clang -arch x86_64 -o /tmp/_wifi_identity_check /tmp/_wifi_identity_check.c 2>/dev/null && /tmp/_wifi_identity_check
