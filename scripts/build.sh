#!/usr/bin/env bash
set -euo pipefail

BUILD_DIR="${BUILD_DIR:-build}"
BUILD_TYPE="${BUILD_TYPE:-Debug}"
SANITIZE="${SANITIZE:-OFF}"

echo "==> bluecast build"
echo "    type    : $BUILD_TYPE"
echo "    san     : $SANITIZE"
echo "    dir     : $BUILD_DIR"

cmake -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE="$BUILD_TYPE" \
    -DBLUECAST_SANITIZE="$SANITIZE" \
    -DCMAKE_EXPORT_COMPILE_COMMANDS=ON \
    "$@"

cmake --build "$BUILD_DIR" --parallel "$(nproc 2>/dev/null || sysctl -n hw.ncpu)"

echo ""
echo "==> binaries:"
ls -lh "$BUILD_DIR"/bcctl "$BUILD_DIR"/bcscan 2>/dev/null || true
