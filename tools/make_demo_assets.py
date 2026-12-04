# Generates the demo's SHEET.PCX (tiles + hero frames, one shared palette) and LEVEL1.BIN.
import random, sys
from PIL import Image, ImageDraw

out = sys.argv[1]
pal = [(0, 0, 0)] * 256
def P(i, r, g, b): pal[i] = (r, g, b)              # 6-bit VGA values
P(1, 6, 6, 18); P(2, 9, 9, 24); P(3, 50, 50, 63); P(4, 14, 12, 22); P(5, 22, 20, 32)
P(14, 63, 58, 20); P(15, 63, 63, 63)
for i, c in enumerate([(10, 40, 10), (16, 50, 14), (24, 58, 18), (8, 30, 8)]): P(16 + i, *c)
for i, c in enumerate([(30, 18, 8), (36, 22, 10), (24, 14, 6), (40, 28, 14)]): P(20 + i, *c)
for i, c in enumerate([(40, 12, 8), (48, 18, 12), (28, 8, 6), (52, 30, 24)]): P(24 + i, *c)
for i, c in enumerate([(40, 40, 44), (30, 30, 34), (22, 22, 26), (50, 50, 54)]): P(28 + i, *c)
P(32, 60, 44, 32); P(33, 30, 16, 6); P(34, 12, 24, 56); P(35, 6, 14, 36); P(36, 20, 16, 30); P(37, 10, 6, 4); P(38, 63, 63, 63)
ramp = [(63, 63, 63), (63, 63, 40), (63, 60, 20), (63, 52, 8), (63, 44, 0), (63, 36, 0), (60, 28, 0), (56, 20, 0),
        (50, 14, 0), (44, 10, 0), (38, 6, 0), (32, 4, 0), (26, 2, 0), (20, 0, 0), (14, 0, 0), (8, 0, 0)]
for i, c in enumerate(ramp): P(240 + i, *c)

img = Image.new('P', (320, 48), 0)
img.putpalette([v * 4 + v // 16 for rgb in pal for v in rgb])
d = ImageDraw.Draw(img)
def tile(i): return (i % 20) * 16, (i // 20) * 16
random.seed(7)

def sky(t, star):
    x, y = tile(t); d.rectangle([x, y, x + 15, y + 15], fill=2)
    for j in (0, 8): d.line([x, y + j, x + 15, y + j], fill=1)
    if star: d.point((x + 5, y + 6), fill=3); d.point((x + 12, y + 11), fill=3)
sky(0, False); sky(1, True)
x, y = tile(2); sky(2, False); d.rectangle([x + 4, y, x + 11, y + 15], fill=4); d.line([x + 5, y, x + 5, y + 15], fill=5)
x, y = tile(8)                                      # grass top
d.rectangle([x, y, x + 15, y + 15], fill=20); d.rectangle([x, y, x + 15, y + 3], fill=17)
for i in range(0, 16, 3): d.point((x + i, y + 4), fill=16)
for _ in range(6): d.point((x + random.randrange(16), y + 6 + random.randrange(10)), fill=22)
x, y = tile(9)                                      # dirt
d.rectangle([x, y, x + 15, y + 15], fill=20)
for _ in range(10): d.point((x + random.randrange(16), y + random.randrange(16)), fill=random.choice([21, 22, 23]))
x, y = tile(10)                                     # brick
d.rectangle([x, y, x + 15, y + 15], fill=26)
for r in range(4):
    yy = y + r * 4; off = 0 if r % 2 == 0 else 4
    for c in range(-1, 3):
        x0, x1 = max(x, x + off + c * 8), min(x + 15, x + off + c * 8 + 6)
        if x1 < x0: continue
        d.rectangle([x0, yy, x1, yy + 2], fill=24)
        d.line([x0, yy, x1, yy], fill=27)
x, y = tile(11)                                     # stone block
d.rectangle([x, y, x + 15, y + 15], fill=29); d.rectangle([x + 1, y + 1, x + 14, y + 14], fill=28)
d.line([x + 1, y + 1, x + 14, y + 1], fill=31); d.line([x + 1, y + 1, x + 1, y + 14], fill=31)
d.line([x + 2, y + 14, x + 14, y + 14], fill=30); d.line([x + 14, y + 2, x + 14, y + 14], fill=30)

def hero(f, leg, flip, jump=False):
    x, y = tile(40 + f)
    def px(a, b, c):
        xx = x + (15 - a if flip else a); d.point((xx, y + b), fill=c)
    def rect(a0, b0, a1, b1, c):
        for a in range(a0, a1 + 1):
            for b in range(b0, b1 + 1): px(a, b, c)
    rect(5, 1, 10, 2, 33); rect(5, 3, 10, 6, 32); px(9, 4, 37); rect(4, 7, 11, 11, 34); rect(4, 7, 4, 11, 35)
    rect(3, 8, 3, 10, 32) if not jump else rect(2, 5, 3, 7, 32)
    rect(12, 8, 12, 10, 32) if not jump else rect(12, 5, 13, 7, 32)
    if jump: rect(5, 12, 7, 13, 36); rect(9, 12, 10, 14, 36); rect(4, 14, 6, 14, 37); rect(9, 15, 11, 15, 37); return
    if leg == 0: rect(5, 12, 6, 14, 36); rect(9, 12, 10, 14, 36); rect(5, 15, 7, 15, 37); rect(9, 15, 11, 15, 37)
    if leg == 1: rect(4, 12, 5, 14, 36); rect(10, 12, 11, 13, 36); rect(3, 15, 5, 15, 37); rect(11, 14, 13, 14, 37)
    if leg == 2: rect(6, 12, 7, 14, 36); rect(8, 12, 9, 14, 36); rect(6, 15, 7, 15, 37); rect(9, 15, 10, 15, 37)
for f, (leg, flip) in enumerate([(0, 0), (1, 0), (2, 0), (0, 1), (1, 1), (2, 1)]): hero(f, leg, flip)
hero(6, 0, 0, True); hero(7, 0, 1, True)
img.save(out + '/SHEET.PCX')

W, H = 20, 12
lv = [[0] * W for _ in range(H)]
for r in range(H):
    for c in range(W):
        if r == 0 or c in (0, W - 1): lv[r][c] = 11
        elif r == H - 2: lv[r][c] = 8
        elif r == H - 1: lv[r][c] = 9
        else: lv[r][c] = 1 if random.random() < 0.15 else 0
for c in (3, 9, 16): 
    for r in range(1, H - 2): lv[r][c] = 2 if lv[r][c] in (0, 1) else lv[r][c]
for c in range(4, 8): lv[7][c] = 10
for c in range(11, 15): lv[5][c] = 10
for c in range(15, 19): lv[8][c] = 8
lv[9][12] = 11; lv[8][12] = 11
open(out + '/LEVEL1.BIN', 'wb').write(bytes(v for row in lv for v in row))
print('ok')
