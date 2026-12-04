#!/bin/sh
# Builds dist/GFCVGA.vhd: a bootable FreeDOS 1.3 hard disk that starts the demo.
# Needs: curl, unzip, mtools, qemu-img. Run after build.sh.
# The FreeDOS 1.3 Lite USB image is downloaded once into build/cache.
set -e
FD_URL=https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.3/official/FD13-LiteUSB.zip
CACHE=build/cache
IMG=build/vhd/gfcvga.img

for t in curl unzip mcopy qemu-img; do
    command -v $t >/dev/null || { echo "make_vhd: $t not found, skipping VHD"; exit 0; }
done
[ -f build/demo/DEMO.EXE ] && [ -f build/parallax/PARALLAX.EXE ] || { echo "make_vhd: run build.sh first"; exit 1; }

mkdir -p "$CACHE" build/vhd dist
if [ ! -f "$CACHE/FD13LITE.img" ]; then
    curl -sL -o "$CACHE/FD13-LiteUSB.zip" "$FD_URL"
    unzip -o -q "$CACHE/FD13-LiteUSB.zip" FD13LITE.img -d "$CACHE"
fi
cp "$CACHE/FD13LITE.img" "$IMG"

# FAT partition offset = start LBA of partition 1 (MBR byte 454) * 512
START=$(od -An -tu4 -j454 -N4 "$IMG" | tr -d ' ')
export MTOOLSRC=build/vhd/mtoolsrc MTOOLS_SKIP_CHECK=1
echo "drive c: file=\"$IMG\" offset=$((START * 512))" > "$MTOOLSRC"

mdel c:/SETUP.BAT                          # FreeDOS installer, not needed
mdeltree c:/PACKAGES
mcopy -o web/fdauto.bat c:/FDAUTO.BAT      # starts the demo after boot
mmd c:/GFCVGA c:/GFCVGA/DATA
mcopy build/demo/DEMO.EXE build/parallax/PARALLAX.EXE third_party/cwsdpmi/CWSDPMI.EXE c:/GFCVGA/
mcopy build/demo/DATA/* build/parallax/DATA/* c:/GFCVGA/DATA/

rm -f dist/GFCVGA.vhd
qemu-img convert -f raw -O vpc -o subformat=fixed "$IMG" dist/GFCVGA.vhd
echo "built dist/GFCVGA.vhd"
