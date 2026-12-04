#!/usr/bin/env bash
# Host classification tests for the capability engine. Not a hardware run.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$ROOT/esp-capability/src"
if grep -R -n -E 'Arduino\.h|WebServer|REG_READ|REG_WRITE|0x6003' "$SRC/capability" --include='*.h' --include='*.cpp'; then
  echo "ERROR: capability engine references hub or MMIO" >&2
  exit 1
fi
mkdir -p "$ROOT/esp-capability/build"
g++ -std=c++17 -Wall -Wextra -Werror -I "$SRC" \
  "$ROOT/test/engine_test.cpp" \
  "$SRC/capability/Registry.cpp" \
  "$SRC/capability/SystemInfo.cpp" \
  "$SRC/capability/Clock.cpp" \
  "$SRC/capability/Timer.cpp" \
  "$SRC/capability/I2s.cpp" \
  "$SRC/capability/Mem.cpp" \
  "$SRC/capability/Stream.cpp" \
  "$SRC/capability/Rf.cpp" \
  "$SRC/capability/Route.cpp" \
  "$SRC/capability/EvidenceJson.cpp" \
  -o "$ROOT/esp-capability/build/engine-test"
"$ROOT/esp-capability/build/engine-test"
