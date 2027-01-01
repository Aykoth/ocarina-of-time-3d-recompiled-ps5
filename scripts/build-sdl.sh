#!/usr/bin/env bash
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
cmake -S "$R/ps5/sdl" -B "$R/build/sdl" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib \
  -DCMAKE_TOOLCHAIN_FILE="$R/ps5/cmake/ps5-toolchain.cmake" -DCMAKE_INSTALL_PREFIX="$R/build/sdl-install"
ninja -C "$R/build/sdl" -j1; ninja -C "$R/build/sdl" install
