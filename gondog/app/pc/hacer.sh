#!/bin/sh
# pc/hacer.sh CARPETA_ZSTD: GonDog-Personaje para Windows (MinGW) y Linux, sin dependencias.
set -e
cd "$(dirname "$0")/.."
Z="$1/lib"; O=build-personaje; rm -rf $O
SRC="pc/personaje.cpp source/core.cpp source/diet.cpp source/mods.cpp source/fres.cpp"
for p in win lin; do
  mkdir -p $O/$p
  if [ $p = win ]; then X=x86_64-w64-mingw32-; $X"windres" -Ipc pc/personaje.rc $O/$p/rc.o; E=GonDog-Personaje.exe; L="-static"; else X=; E=gondog-personaje-linux; L="-lpthread"; fi
  D="-DGONDOG_PC -D_FILE_OFFSET_BITS=64 -DZSTD_DISABLE_ASM -include pc/win.h -Iinclude -Isource -I$Z"
  for f in $Z/common/*.c $Z/compress/*.c $Z/decompress/*.c; do ${X}gcc -O2 -DZSTD_DISABLE_ASM -c $f -o $O/$p/z-$(basename $f .c).o & done; wait
  ${X}gcc -O2 $D -c source/texdiet.c -o $O/$p/texdiet.o
  ${X}g++ -std=gnu++20 -O2 -s -Wall -Wno-unused-function $D $SRC $O/$p/*.o $L -o $O/$E
done
ls -la $O
