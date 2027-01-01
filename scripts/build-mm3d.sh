#!/usr/bin/env bash
# usage: build-mm3d.sh   Generates Moonfall's A32 registry from private/mm3d, then configures, builds and links build/runtime-mm3d.
set -euo pipefail
R=$(cd "$(dirname "$0")/.." && pwd); U="$R/upstream"; T="$U/titles/mm3d/a32"; P="$R/private/mm3d"; G="$R/build/a32-mm3d"; B="$R/build/runtime-mm3d"
echo "6eec27b1827eab2c87744ac38066d569ffe6fe75790b1eb3300bd91f5099038d  $P/code.bin" | sha256sum -c -
python3 "$U/tools/oot3d/native_a32_runtime/generate_aot.py" --code "$P/code.bin" --exheader "$P/exheader.bin" \
  --inventory "$T/whole_aot_inventory.csv" --boundary-audit "$T/callable_boundary_audit.csv" \
  --supplemental-entries "$T/guest_patch_supplemental.csv" --true-aot-blocks "$T/true_aot_blocks.json" \
  --output "$G" > "$R/logs/a32-mm3d.log" 2>&1 || { tail -15 "$R/logs/a32-mm3d.log"; exit 1; }
tail -5 "$R/logs/a32-mm3d.log" | cut -c1-400; du -sh "$G"
cmake -S "$R/ps5/runtime" -B "$B" -G Ninja -DCMAKE_BUILD_TYPE=Release -DCMAKE_TOOLCHAIN_FILE="$R/ps5/cmake/ps5-toolchain.cmake" \
  ${PS5_KIT:+"-DPS5_KIT=$PS5_KIT"} -DPS5_TITLE=mm3d -DTRIAEVUM_PRODUCT_TITLE=mm3d "-DTRIAEVUM_TITLES=oot3d;mm3d" -DTRIAEVUM_DEVELOPER_TOOLS=OFF \
  -DOOT3D_A32_AOT_GENERATED_DIR="$G" > "$R/logs/conf-mm3d.log" 2>&1 || { grep -A12 "CMake Error" "$R/logs/conf-mm3d.log" | head -40; exit 1; }
grep -E "product title|registry has" "$R/logs/conf-mm3d.log"
rc=0; nice -n 5 ninja -C "$B" -j"${JOBS:-2}" -k 0 oot3d_native_game > "$R/logs/build-mm3d.log" 2>&1 || rc=$?
echo "build rc=$rc"; bash "$R/scripts/errs.sh" "$R/logs/build-mm3d.log" | cut -c1-300 | head -30
ls -la "$B/product/eboot.bin"; exit $rc
