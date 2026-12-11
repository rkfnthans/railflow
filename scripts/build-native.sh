#!/bin/bash
set -e
root="$(cd "$(dirname "$0")/.." && pwd)"
camera=ON
if [ "${1:-}" = --help ]; then
    echo "Usage: BUILD_RAILFLOW.command [--core] [CMake -D options]"
    echo "Default: build all programs, fetch OpenCV if needed, run tests."
    exit 0
fi
if [ "${1:-}" = --core ]; then camera=OFF; shift; fi
builder="$(command -v cmake || true)"
if [ -z "$builder" ] && [ -x /Applications/CMake.app/Contents/bin/cmake ]; then
    builder=/Applications/CMake.app/Contents/bin/cmake
fi
if [ -z "$builder" ]; then
    echo "Install CMake and Xcode Command Line Tools (Mac), or a C++20 compiler (Linux)." >&2
    exit 1
fi
exec "$builder" "-DRAILFLOW_BUILD_CAMERA=$camera" "$@" -P "$root/scripts/build-native.cmake"
