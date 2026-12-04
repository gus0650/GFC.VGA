#!/bin/sh
# Builds libgfc.a and every example into dist/<example>.jsdos.
set -e
CC=${CC:-i586-pc-msdosdjgpp-gcc}
AR=${AR:-i586-pc-msdosdjgpp-ar}
CFLAGS="-Os -Wall -Iinclude"
mkdir -p build/obj dist
for f in src/gfc_*.c; do
    $CC $CFLAGS -c "$f" -o "build/obj/$(basename "$f" .c).o"
done
rm -f build/libgfc.a
$AR rcs build/libgfc.a build/obj/*.o

# build_example <folder> <EXE name>: examples/<folder>/<folder>.c + DATA/ -> dist/<folder>.jsdos
build_example() {
    out=build/$1
    rm -rf "$out"
    mkdir -p "$out/.jsdos" "$out/DATA"
    $CC $CFLAGS -s -o "$out/$2" "examples/$1/$1.c" build/libgfc.a -lm
    rm -f "$out/$(basename "$2" .EXE).exe" "$out/$(basename "$2" .EXE)"
    cp third_party/cwsdpmi/CWSDPMI.EXE "$out/"
    cp examples/$1/DATA/* "$out/DATA/"
    sed "s/^GAME.EXE\$/$2/" web/dosbox.conf > "$out/.jsdos/dosbox.conf"
    rm -f "dist/$1.jsdos"
    (cd "$out" && zip -q -9 -r "../../dist/$1.jsdos" .jsdos "$2" CWSDPMI.EXE DATA)
    echo "built dist/$1.jsdos"
}

build_example demo DEMO.EXE
build_example parallax PARALLAX.EXE

# VHD: FreeDOS hard disk with the examples (needs mtools and qemu-img)
tools/make_vhd.sh
