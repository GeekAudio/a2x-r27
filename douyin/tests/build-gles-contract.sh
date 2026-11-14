#!/bin/bash
set -eu
ROOT=$(cd "$(dirname "$0")/.." && pwd)
"$ROOT/tools/clang" -target x86_64-apple-ios26.2-macabi \
  -isysroot /Library/Developer/CommandLineTools/SDKs/MacOSX27.2.sdk \
  -F /Library/Developer/CommandLineTools/SDKs/MacOSX27.2.sdk/System/iOSSupport/System/Library/Frameworks \
  -B/Library/Developer/CommandLineTools/usr/bin -fuse-ld=/Library/Developer/CommandLineTools/usr/bin/ld \
  -fobjc-arc -fblocks -O1 -I "$ROOT/graphics/compat" -I "$ROOT/graphics/angle/include" \
  "$ROOT/tests/gles-contract.m" -L "$ROOT/graphics/build/A2XGLES" -lA2XGLES \
  -Wl,-rpath,@executable_path/../graphics/build -framework Foundation -framework CoreVideo \
  -o "$ROOT/tests/gles-contract"
