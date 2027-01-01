#!/usr/bin/env bash
# Build both translated titles as PS5 static archives (max two compile jobs).
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd)
for t in oot3d mm3d; do
  nice -n 10 ninja -C "$R/build/title-$t" -j2 triaevum_ps5_title
  ls -l "$R/build/title-$t/libtriaevum_ps5_title.a"
done
echo ALL_TITLES_BUILT
