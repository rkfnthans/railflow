#!/bin/bash
set -e

root="$(cd "$(dirname "$0")/.." && pwd)"
program="${1:-railflow}"
if [ "$#" -gt 0 ]; then shift; fi
case "$program" in
    railflow|railflow_serial_monitor|railflow_calibration_record|railflow_camera_preview|railflow_detect) ;;
    *) echo "Unknown RailFlow program: $program" >&2; exit 2 ;;
esac

system="$(uname -s)"
architecture="$(uname -m)"
case "$system" in
    Darwin) platform=macos; binary="$root/bin/macos/$program" ;;
    Linux) platform=linux; binary="$root/bin/linux/$program" ;;
    MINGW*|MSYS*|CYGWIN*)
        platform=windows; binary="$root/bin/windows-x64/$program.exe"
        if [ ! -f "$binary" ]; then binary="$root/$program.exe"; fi
        ;;
    *) echo "Unsupported operating system: $system" >&2; exit 1 ;;
esac

echo "RailFlow host: $system / $architecture"
build="$root/build/native/$platform-$architecture"
if [ "$platform" = windows ]; then build="$root/build/native/windows-x64"; fi
local_binary="$build/$program"
if [ "$platform" = windows ]; then
    local_binary="$build/Release/$program.exe"
    if [ ! -f "$local_binary" ]; then local_binary="$build/$program.exe"; fi
fi
if [ -f "$build/.railflow-building" ]; then
    echo "Local build is unfinished. Run BUILD_RAILFLOW again and fix any reported errors." >&2
    exit 1
elif [ -f "$build/.railflow-ready" ]; then
    if [ ! -x "$local_binary" ]; then
        echo "Local build does not include $program. Run a full BUILD_RAILFLOW build." >&2
        exit 1
    fi
    binary="$local_binary"
    echo "Using local build: $binary"
fi
if [ ! -x "$binary" ]; then
    if [ ! -f "$root/CMakeLists.txt" ]; then
        echo "Missing executable: $binary. Extract the entire runtime ZIP." >&2
        exit 1
    fi
    case "$program" in
        railflow_camera_preview|railflow_detect) /bin/bash "$root/scripts/build-native.sh" ;;
        *) /bin/bash "$root/scripts/build-native.sh" --core ;;
    esac
    binary="$local_binary"
fi

work="${RAILFLOW_WORK_DIR:-$root}"
mkdir -p "$work/data/logs"
cd "$work"
exec "$binary" "$@"
