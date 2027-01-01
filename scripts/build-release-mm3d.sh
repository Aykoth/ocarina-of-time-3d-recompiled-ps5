#!/usr/bin/env bash
# Builds Moonfall Curse for the PS5 from this source tree, from nothing.
# usage: build-release-mm3d.sh TITLE_SOURCE_DIR DUMP_DIR
#   TITLE_SOURCE_DIR  from extract-release.sh: the translated source inside the official TriAevum package
#   DUMP_DIR          code.bin and exheader.bin of your own European Majora's Mask 3D (TriAevum: data/sources/<id>/)
# PS5_KIT names the PS5 kit when it is not in /opt/ps5-sdk. JOBS (1) is for the large runtime files.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); T=$(realpath "$1"); D=$(realpath "$2"); mkdir -p "$R/logs" "$R/build"
K=(); [ -z "${PS5_KIT:-}" ] || K=("-DPS5_KIT=$PS5_KIT")
say() { echo "$(date +%H:%M:%S) $*"; }
say SDL
cmake -S "$R/ps5/sdl" -B "$R/build/sdl" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_LIBDIR=lib "${K[@]}" \
  -DCMAKE_TOOLCHAIN_FILE="$R/ps5/cmake/ps5-toolchain.cmake" -DCMAKE_INSTALL_PREFIX="$R/build/sdl-install" > "$R/logs/sdl.log" 2>&1
ninja -C "$R/build/sdl" -j2 install >> "$R/logs/sdl.log" 2>&1
say "translated title"
cmake -S "$R/ps5/title" -B "$R/build/title-mm3d" -G Ninja -DCMAKE_BUILD_TYPE=Release "${K[@]}" \
  -DCMAKE_TOOLCHAIN_FILE="$R/ps5/cmake/ps5-toolchain.cmake" -DTRIAEVUM_TRANSLATED_TITLE_DIR="$T" > "$R/logs/title.log" 2>&1
nice -n 5 ninja -C "$R/build/title-mm3d" -j2 triaevum_ps5_title >> "$R/logs/title.log" 2>&1
say "registry and runtime"
mkdir -p "$R/private"; ln -sfn "$D" "$R/private/mm3d"
JOBS=${JOBS:-1} bash "$R/scripts/build-mm3d.sh" > "$R/logs/runtime.log" 2>&1 || { tail -n 30 "$R/logs/runtime.log"; exit 1; }
say package
python3 "$R/scripts/package.py" mm3d "$R/build/runtime-mm3d/product/eboot.bin" "$R/out"
say RELEASE_BUILT
