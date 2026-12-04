#!/usr/bin/env bash
# Build the capability lab sketch. A successful build is a software path, not a hardware capability.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SKETCH="$ROOT/esp-capability"
VER=$(grep -E '^#define[[:space:]]+FW_VERSION' "$SKETCH/ProjectConfig.h" | head -1 | sed -E 's/.*"([^"]+)".*/\1/')
if [[ -z "$VER" || "$VER" == *FW_VERSION* ]]; then
  echo "ERROR: could not parse FW_VERSION from ProjectConfig.h" >&2
  exit 1
fi
GIT=$(git -C "$ROOT" rev-parse --short=12 HEAD 2>/dev/null || echo unknown)
UTC=$(date -u +%Y-%m-%dT%H:%M:%SZ)
echo "FW_VERSION=$VER FW_GIT=$GIT FW_BUILD_UTC=$UTC"

if [[ ! -f "$SKETCH/src/core/AppCore.h" ]]; then
  echo "ERROR: esp-hub-base core not vendored (missing src/core/AppCore.h)." >&2
  exit 1
fi

CAP_OVERRIDE="${CAPABILITY:-}"
FLAGS=""
SUFFIX=""
if [[ -n "$CAP_OVERRIDE" ]]; then
  FLAGS="-DESPHUB_ENABLE_CAPABILITY=${CAP_OVERRIDE}"
  SUFFIX=".cap${CAP_OVERRIDE}"
  echo "ESPHUB_ENABLE_CAPABILITY override=$CAP_OVERRIDE"
fi
cat > "$SKETCH/BuildStamp.h" <<EOF
#pragma once
#define FW_GIT "${GIT}"
#define FW_BUILD_UTC "${UTC}"
EOF

build_one() {
  local fqbn="$1" outname="$2" buildpath="$3"
  echo "==> $outname ($fqbn)"
  mkdir -p "$(dirname "$buildpath")"
  local -a extra=()
  if [[ -n "$FLAGS" ]]; then
    extra+=(--build-property "compiler.cpp.extra_flags=${FLAGS}")
    extra+=(--build-property "compiler.c.extra_flags=${FLAGS}")
  fi
  arduino-cli compile --fqbn "$fqbn" \
    --build-path "$buildpath" \
    "${extra[@]+"${extra[@]}"}" \
    "$SKETCH"
  cp -a "$buildpath"/*.ino.bin "$ROOT/$outname"
  ls -la "$ROOT/$outname"
}

mkdir -p "$SKETCH/build"
case "${1:-esp32s3}" in
  esp32)
    echo "WARN: Classic ESP32 is not the capability-lab target. Compile-only smoke." >&2
    build_one 'esp32:esp32:esp32:PartitionScheme=min_spiffs' \
      "capability.${VER}${SUFFIX}.esp32.bin" "$SKETCH/build/esp32.esp32.esp32${SUFFIX}"
    ;;
  esp32s3)
    build_one 'esp32:esp32:esp32s3:PSRAM=enabled,FlashSize=8M,PartitionScheme=min_spiffs' \
      "capability.${VER}${SUFFIX}.esp32s3.bin" "$SKETCH/build/esp32.esp32.esp32s3${SUFFIX}"
    ;;
  all)
    "$0" esp32s3
    "$0" esp32
    ;;
  *)
    echo "usage: CAPABILITY=0|1 $0 [esp32s3|esp32|all]" >&2
    exit 2
    ;;
esac
