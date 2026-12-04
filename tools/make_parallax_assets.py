# Generates the demo's parallax scene: PARALLAX.PCX tile sheet and three maps:
# FAR.BIN (mountains, 20x4), NEAR.BIN (hills, 20x3), LEVEL.BIN (60x12).
# Mountain and hill strips are drawn seamless (period 320 px) and cut into 16x16 tiles.
import math, random, sys
from PIL import Image, ImageDraw

out = sys.argv[1]
T = 16
pal = [(0, 0, 0)] * 256
def P(i, r, g, b): pal[i] = (r, g, b)
for i in range(32):                                   # sky gradient 64..95
    t = i / 31
    P(64 + i, int(10 + 40 * t), int(14 + 34 * t), int(36 + 24 * t))
P(96, 22, 20, 40); P(97, 28, 26, 48); P(98, 50, 52, 60)          # far mountains + snow
P(100, 8, 28, 16); P(101, 12, 36, 20); P(102, 6, 20, 12)         # hills
for i, c in enumerate([(10, 40, 10), (16, 50, 14), (24, 58, 18), (8, 30, 8)]): P(16 + i, *c)
for i, c in enumerate([(30, 18, 8), (36, 22, 10), (24, 14, 6), (40, 28, 14)]): P(20 + i, *c)
for i, c in enumerate([(40, 12, 8), (48, 18, 12), (28, 8, 6), (52, 30, 24)]): P(24 + i, *c)
for i, c in enumerate([(40, 40, 44), (30, 30, 34), (22, 22, 26), (50, 50, 54)]): P(28 + i, *c)
P(14, 63, 58, 20); P(15, 63, 63, 63)

def strip(h, height_fn, fill, edge, extra=None):
    im = Image.new('P', (320, h), 0); d = ImageDraw.Draw(im)
    for x in range(320):
        top = int(height_fn(x))
        if top < h: d.line([x, top, x, h - 1], fill=fill); d.point((x, top), fill=edge)
        if extra: extra(d, x, top)
    return im

TAU = 2 * math.pi
far = strip(64, lambda x: 30 - 18 * math.sin(TAU * x / 320 * 2) - 10 * math.sin(TAU * x / 320 * 5 + 1) + 6 * abs(math.sin(TAU * x / 320 * 9)),
            96, 97, lambda d, x, top: d.line([x, top, x, min(63, top + 3)], fill=98) if top < 18 else None)
near = strip(48, lambda x: 22 - 10 * math.sin(TAU * x / 320 * 3 + 2) - 6 * math.sin(TAU * x / 320 * 7), 101, 100)
nd = ImageDraw.Draw(near)
for x in range(8, 320, 37):                               # pine trees on the hills
    top = int(22 - 10 * math.sin(TAU * x / 320 * 3 + 2) - 6 * math.sin(TAU * x / 320 * 7))
    nd.polygon([(x, top - 14), (x - 5, top + 2), (x + 5, top + 2)], fill=102)

tiles, index = [], {}
def tile_id(img):
    key = img.tobytes()
    if key not in index: index[key] = len(tiles); tiles.append(img)
    return index[key]
tile_id(Image.new('P', (T, T), 0))                       # tile 0 = fully transparent

def cut(im):
    cols, rows = im.width // T, im.height // T
    return [tile_id(im.crop((c * T, r * T, c * T + T, r * T + T))) for r in range(rows) for c in range(cols)]
far_map, near_map = cut(far), cut(near)

# foreground tiles: grass, dirt, brick, stone (as in the demo sheet)
random.seed(7)
def fg(draw_fn):
    im = Image.new('P', (T, T), 0); draw_fn(ImageDraw.Draw(im)); return tile_id(im)
def grass(d):
    d.rectangle([0, 0, 15, 15], fill=20); d.rectangle([0, 0, 15, 3], fill=17)
    for i in range(0, 16, 3): d.point((i, 4), fill=16)
    for _ in range(6): d.point((random.randrange(16), 6 + random.randrange(10)), fill=22)
def dirt(d):
    d.rectangle([0, 0, 15, 15], fill=20)
    for _ in range(10): d.point((random.randrange(16), random.randrange(16)), fill=random.choice([21, 22, 23]))
def brick(d):
    d.rectangle([0, 0, 15, 15], fill=26)
    for r in range(4):
        off = 0 if r % 2 == 0 else 4
        for c in range(-1, 3):
            x0, x1 = max(0, off + c * 8), min(15, off + c * 8 + 6)
            if x1 >= x0: d.rectangle([x0, r * 4, x1, r * 4 + 2], fill=24); d.line([x0, r * 4, x1, r * 4], fill=27)
def stone(d):
    d.rectangle([0, 0, 15, 15], fill=29); d.rectangle([1, 1, 14, 14], fill=28)
    d.line([1, 1, 14, 1], fill=31); d.line([1, 1, 1, 14], fill=31); d.line([2, 14, 14, 14], fill=30); d.line([14, 2, 14, 14], fill=30)
GRASS, DIRT, BRICK, STONE = fg(grass), fg(dirt), fg(brick), fg(stone)

per_row = 20
sheet = Image.new('P', (per_row * T, ((len(tiles) + per_row - 1) // per_row) * T), 0)
for i, t in enumerate(tiles): sheet.paste(t, ((i % per_row) * T, (i // per_row) * T))
sheet.putpalette([v * 4 + v // 16 for rgb in pal for v in rgb])
sheet.save(out + '/PARALLAX.PCX')

W, H = 60, 12
lv = [[0] * W for _ in range(H)]
for c in range(W):
    gap = c in (22, 23, 41)
    if not gap: lv[10][c] = GRASS; lv[11][c] = DIRT
for c0, r, n, t in [(5, 7, 4, BRICK), (14, 5, 3, BRICK), (26, 7, 5, STONE), (34, 4, 3, BRICK), (44, 6, 4, BRICK), (52, 8, 3, STONE)]:
    for c in range(c0, c0 + n): lv[r][c] = t
for r in (8, 9): lv[r][30] = STONE; lv[r][48] = STONE
open(out + '/FAR.BIN', 'wb').write(bytes(far_map))
open(out + '/NEAR.BIN', 'wb').write(bytes(near_map))
open(out + '/LEVEL.BIN', 'wb').write(bytes(v for row in lv for v in row))
print('tiles', len(tiles), 'far', len(far_map), 'near', len(near_map), 'level', W * H, 'sheet', sheet.size)
