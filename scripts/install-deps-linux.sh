#!/usr/bin/env bash
set -euo pipefail

echo "==> installing bluecast Linux dependencies"

if command -v apt-get &>/dev/null; then
    sudo apt-get update
    sudo apt-get install -y \
        cmake ninja-build pkg-config \
        libbluetooth-dev \
        libdbus-1-dev \
        libsbc-dev \
        libasound2-dev \
        libpipewire-0.3-dev \
        libspa-0.2-dev
elif command -v dnf &>/dev/null; then
    sudo dnf install -y \
        cmake ninja-build pkg-config \
        bluez-libs-devel \
        dbus-devel \
        sbc-devel \
        alsa-lib-devel \
        pipewire-devel
elif command -v pacman &>/dev/null; then
    sudo pacman -S --needed \
        cmake ninja pkg-config \
        bluez-libs \
        dbus \
        sbc \
        alsa-lib \
        pipewire
else
    echo "unsupported distro — install manually: cmake bluez dbus-1 sbc alsa pipewire"
    exit 1
fi

echo "==> done"
