#!/bin/sh
# Builds dist/GFCVGA.vhd: a small (4 MB) bootable FreeDOS hard disk that starts the demo.
# Needs: curl, unzip, mtools, qemu-img, python3. Run after build.sh.
#
# Only three things are taken from the FreeDOS 1.3 Lite USB image (downloaded once into
# build/cache): the FAT16 boot sector, KERNEL.SYS and COMMAND.COM. The disk is a fresh
# 4 MB FAT16 partition with those, FDCONFIG.SYS, FDAUTO.BAT and the demo in C:\GFCVGA.
set -e
FD_URL=https://www.ibiblio.org/pub/micro/pc-stuff/freedos/files/distributions/1.3/official/FD13-LiteUSB.zip
CACHE=build/cache
OUT=build/vhd
IMG=$OUT/gfcvga.img

for t in curl unzip mcopy mformat qemu-img python3; do
    command -v $t >/dev/null || { echo "make_vhd: $t not found, skipping VHD"; exit 0; }
done
[ -f build/demo/DEMO.EXE ] || { echo "make_vhd: run build.sh first"; exit 1; }

mkdir -p "$CACHE" "$OUT" dist
if [ ! -f "$CACHE/FD13LITE.img" ]; then
    curl -sL -o "$CACHE/FD13-LiteUSB.zip" "$FD_URL"
    unzip -o -q "$CACHE/FD13-LiteUSB.zip" FD13LITE.img -d "$CACHE"
fi

export MTOOLS_SKIP_CHECK=1 MTOOLSRC=$OUT/mtoolsrc
FD_START=$(od -An -tu4 -j454 -N4 "$CACHE/FD13LITE.img" | tr -d ' ')
cat > "$MTOOLSRC" <<EOF
drive f: file="$CACHE/FD13LITE.img" offset=$((FD_START * 512))
drive c: file="$IMG" offset=32256
EOF

# FreeDOS pieces: boot sector (first sector of its partition), kernel, shell
dd if="$CACHE/FD13LITE.img" of=$OUT/vbr.bin bs=512 skip="$FD_START" count=1 2>/dev/null
rm -f $OUT/KERNEL.SYS $OUT/COMMAND.COM
mcopy f:/KERNEL.SYS f:/COMMAND.COM $OUT/

# empty disk: 8 cylinders x 16 heads x 63 sectors, one active FAT16 partition from sector 63
python3 - "$IMG" "$CACHE/FD13LITE.img" <<'EOF'
import struct, sys
img_path, fd_path = sys.argv[1], sys.argv[2]
SECT, START = 8 * 16 * 63, 63
def chs(lba):
    c, h, s = lba // (16 * 63), (lba // 63) % 16, lba % 63 + 1
    return bytes([h, s | ((c >> 2) & 0xC0), c & 0xFF])
mbr = bytearray(open(fd_path, 'rb').read(512))          # FreeDOS MBR boot code
mbr[446:510] = bytes(64)
mbr[446:462] = bytes([0x80]) + chs(START) + bytes([0x04]) + chs(SECT - 1) + struct.pack('<II', START, SECT - START)
mbr[510:512] = b'\x55\xaa'
img = bytearray(SECT * 512)
img[0:512] = mbr
open(img_path, 'wb').write(img)
EOF
mformat -T 8001 -h 16 -s 63 -H 63 -c 1 -B $OUT/vbr.bin -v GFCVGA c:
printf '\200' | dd of="$IMG" bs=1 seek=$((32256 + 36)) conv=notrunc 2>/dev/null   # boot drive 80h

mcopy $OUT/KERNEL.SYS $OUT/COMMAND.COM c:/
mcopy web/fdconfig.sys c:/FDCONFIG.SYS      # no boot delay, shell runs FDAUTO.BAT
mcopy web/fdauto.bat c:/FDAUTO.BAT          # starts the demo after boot
mmd c:/GFCVGA c:/GFCVGA/DATA
mcopy build/demo/DEMO.EXE third_party/cwsdpmi/CWSDPMI.EXE c:/GFCVGA/
mcopy build/demo/DATA/* c:/GFCVGA/DATA/

rm -f dist/GFCVGA.vhd
qemu-img convert -f raw -O vpc -o subformat=fixed "$IMG" dist/GFCVGA.vhd
echo "built dist/GFCVGA.vhd"
