#!/bin/bash
# Checks finished macOS bundles: a valid signature, both processor types, and macOS 11 as the oldest.
# Usage: check-mac-bundles.sh <the Release folder of a plugin build>
set -euo pipefail
cd "$1"
found=0
for bundle in VST3/*.vst3 AU/*.component Standalone/*.app; do
  codesign --verify --deep --strict --verbose=2 "$bundle"
  binary=$(find "$bundle/Contents/MacOS" -type f)
  for arch in arm64 x86_64; do
    lipo "$binary" -verify_arch "$arch" || { echo "$bundle: no $arch"; exit 1; }
    oldest=$(vtool -arch "$arch" -show-build "$binary" | awk '$1 == "minos" || $1 == "version" { print $2; exit }')
    echo "$bundle: $arch, macOS $oldest or newer"
    [ "$oldest" = 11.0 ] || exit 1
  done
  found=$((found + 1))
done
[ "$found" = 3 ] || { echo "expected 3 bundles, found $found"; exit 1; }
