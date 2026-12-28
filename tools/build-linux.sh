#!/bin/sh
# Builds the program on Linux -> build-linux/
# Needs: a C compiler, CMake, python3, SDL3 development files (libsdl3-dev), and gen/ (tools/recompile.py).
set -e
cd "$(dirname "$0")/.."
cmake -S . -B "${BUILD_DIR:-build-linux}" -DCMAKE_BUILD_TYPE=Release
cmake --build "${BUILD_DIR:-build-linux}" -j "$(nproc 2>/dev/null || echo 4)"
