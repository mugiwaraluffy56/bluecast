#!/usr/bin/env bash
set -euo pipefail

echo "==> installing bluecast macOS dependencies"

if ! command -v brew &>/dev/null; then
    echo "homebrew not found — install from https://brew.sh"
    exit 1
fi

brew install cmake ninja pkg-config

echo "==> macOS: IOBluetooth + CoreAudio are system frameworks (no brew install needed)"
echo "==> done"
