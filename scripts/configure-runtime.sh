#!/usr/bin/env bash
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
cmake -S "$R/ps5/runtime" -B "$R/build/runtime" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_TOOLCHAIN_FILE="$R/ps5/cmake/ps5-toolchain.cmake" "$@"
