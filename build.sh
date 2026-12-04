#!/bin/sh
# Builds libgfc.a, the demo, and dist/demo.jsdos.
set -e
CC=${CC:-i586-pc-msdosdjgpp-gcc}
AR=${AR:-i586-pc-msdosdjgpp-ar}
CFLAGS="-Os -Wall -Iinclude"
mkdir -p build/obj build/demo/.jsdos build/demo/DATA dist
for f in src/gfc_*.c; do
    $CC $CFLAGS -c "$f" -o "build/obj/$(basename "$f" .c).o"
done
rm -f build/libgfc.a
$AR rcs build/libgfc.a build/obj/*.o
$CC $CFLAGS -s -o build/demo/DEMO.EXE examples/demo/demo.c build/libgfc.a -lm
rm -f build/demo/DEMO.exe build/demo/DEMO
cp third_party/cwsdpmi/CWSDPMI.EXE build/demo/
cp examples/demo/DATA/* build/demo/DATA/
cp web/dosbox.conf build/demo/.jsdos/dosbox.conf
sed -i 's/^GAME.EXE$/DEMO.EXE/' build/demo/.jsdos/dosbox.conf
rm -f dist/demo.jsdos
(cd build/demo && zip -q -9 -r ../../dist/demo.jsdos .jsdos DEMO.EXE CWSDPMI.EXE DATA)
echo "built build/libgfc.a and dist/demo.jsdos"
