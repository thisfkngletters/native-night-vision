#!/bin/sh
# Builds NativeNightVision.asi with mingw-w64 (Linux, or MSYS2 on Windows).
set -e
cd "$(dirname "$0")"
mkdir -p build
x86_64-w64-mingw32-g++ -std=c++17 -O2 -s -shared -static -static-libgcc -static-libstdc++ \
    -Wall -Wextra -Wno-unused-parameter -Ithird_party/kerosene \
    -o build/NativeNightVision.asi src/native_night_vision.cpp
echo "build/NativeNightVision.asi"
