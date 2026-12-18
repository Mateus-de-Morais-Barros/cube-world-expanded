#!/usr/bin/env bash
# Compila tudo com MinGW (Linux ou WSL) e monta o pacote em dist/CubeWorldExpanded.
#   sudo apt install mingw-w64 cmake
set -euo pipefail
cd "$(dirname "$0")"
cmake -S . -B build -DCMAKE_TOOLCHAIN_FILE=cmake/mingw-i686.cmake -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build build -j"$(nproc)"
./package.sh build
