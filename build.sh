#!/bin/sh
# Build GAME.EXE with DJGPP and pack dist/vgatest.jsdos for js-dos.
set -e
CC=${CC:-i586-pc-msdosdjgpp-gcc}
mkdir -p build/pkg/.jsdos dist
$CC -Os -s -Wall -o build/pkg/GAME.EXE src/main.c src/pcx.c -lm
cp third_party/cwsdpmi/CWSDPMI.EXE build/pkg/
cp assets/IMAGE.PCX build/pkg/
cp web/dosbox.conf build/pkg/.jsdos/dosbox.conf
rm -f dist/vgatest.jsdos
(cd build/pkg && zip -q -9 -r ../../dist/vgatest.jsdos .jsdos GAME.EXE CWSDPMI.EXE IMAGE.PCX)
echo "built dist/vgatest.jsdos"
