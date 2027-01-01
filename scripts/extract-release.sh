#!/usr/bin/env bash
# Extract published translated source from an official TriAevum AppImage, without executing it.
# usage: extract-release.sh APPIMAGE PKGDIR TITLESRC_DIR
set -euo pipefail
app=$1; pkg=$2; out=$3
off=$(python3 -I - "$app" <<'P'
import struct,sys
h=open(sys.argv[1],'rb').read(64)
print(struct.unpack_from('<Q',h,0x28)[0]+struct.unpack_from('<H',h,0x3A)[0]*struct.unpack_from('<H',h,0x3C)[0])
P
)
test ! -e "$pkg"; test ! -e "$out"
unsquashfs -q -n -o "$off" -d "$pkg" "$app" usr/lib/triaevum/source usr/lib/triaevum/recipes usr/lib/triaevum/docs usr/lib/triaevum/LICENSES >/dev/null
zip=$(ls "$pkg"/usr/lib/triaevum/source/titles/*translated*.zip); echo "$zip"
mkdir -p "$out"; python3 -I -m zipfile -e "$zip" "$out"
