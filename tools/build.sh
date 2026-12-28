#!/bin/sh
# Builds the program on Windows (from Git Bash, with VS 2022 Build Tools). BUILD_DIR selects the build folder (default: build).
set -e
cd "$(dirname "$0")/.."
py -3 tools/make_lang.py
CM="/c/Program Files (x86)/Microsoft Visual Studio/2022/BuildTools/Common7/IDE/CommonExtensions/Microsoft/CMake/CMake/bin/cmake.exe"
[ -d "${BUILD_DIR:-build}" ] || "$CM" -S . -B "${BUILD_DIR:-build}" -G "Visual Studio 17 2022" -A x64
"$CM" --build "${BUILD_DIR:-build}" --config Release -- -m
