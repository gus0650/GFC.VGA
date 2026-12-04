# Generates the demo's world: WORLD.PCX (one palette for everything), NEAR.BIN,
# LEVEL.BIN, the sound effects JUMP.WAV, LAND.WAV, SPARK.WAV and the song SONG.GFM.
#
# WORLD.PCX: 16x16 tiles, 20 per row.
#   0        empty (transparent)
#   1..4     grass, dirt, brick, stone   -> the only tiles in LEVEL.BIN; solid = tile > 0
#   5..      mountain and hill tiles, cut from seamless 320 px strips
#   80..87   hero frames: stand R, walk R 1-2, stand L, walk L 1-2, jump R, jump L
# Palette: 14/15 text, 16-31 ground, 32-38 hero, 64-95 sky, 96-98 mountains, 100-102 hills,
#          240-255 spark ramp (hot to cold).
import math, random, struct, sys, wave
from PIL import Image, ImageDraw

out = sys.argv[1]
T = 16
HERO_FIRST = 80
random.seed(7)

pal = [(0, 0, 0)] * 256
def P(i, r, g, b): pal[i] = (r, g, b)                 # 6-bit VGA values
P(14, 63, 58, 20); P(15, 63, 63, 63)
for i, c in enumerate([(10, 40, 10), (16, 50, 14), (24, 58, 18), (8, 30, 8)]): P(16 + i, *c)
for i, c in enumerate([(30, 18, 8), (36, 22, 10), (24, 14, 6), (40, 28, 14)]): P(20 + i, *c)
for i, c in enumerate([(40, 12, 8), (48, 18, 12), (28, 8, 6), (52, 30, 24)]): P(24 + i, *c)
for i, c in enumerate([(40, 40, 44), (30, 30, 34), (22, 22, 26), (50, 50, 54)]): P(28 + i, *c)
P(32, 60, 44, 32); P(33, 30, 16, 6); P(34, 12, 24, 56); P(35, 6, 14, 36); P(36, 20, 16, 30); P(37, 10, 6, 4)
for i in range(32):
    t = i / 31
    P(64 + i, int(10 + 40 * t), int(14 + 34 * t), int(36 + 24 * t))
P(96, 22, 20, 40); P(97, 28, 26, 48); P(98, 50, 52, 60)
P(100, 8, 28, 16); P(101, 12, 36, 20); P(102, 6, 20, 12)
P(104, 36, 10, 40); P(105, 52, 20, 54); P(106, 62, 44, 62); P(107, 63, 63, 63); P(108, 10, 2, 14)   # blob
ramp = [(63, 63, 63), (63, 63, 40), (63, 60, 20), (63, 52, 8), (63, 44, 0), (63, 36, 0), (60, 28, 0), (56, 20, 0),
        (50, 14, 0), (44, 10, 0), (38, 6, 0), (32, 4, 0), (26, 2, 0), (20, 0, 0), (14, 0, 0), (8, 0, 0)]
for i, c in enumerate(ramp): P(240 + i, *c)

tiles, index = [], {}
def tile_id(img):
    key = img.tobytes()
    if key not in index: index[key] = len(tiles); tiles.append(img)
    return index[key]
def new_tile(): return Image.new('P', (T, T), 0)
tile_id(new_tile())                                     # 0 empty

def fg(draw_fn):
    im = new_tile(); draw_fn(ImageDraw.Draw(im)); return tile_id(im)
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
assert (GRASS, DIRT, BRICK, STONE) == (1, 2, 3, 4)

def strip(h, height_fn, fill, edge, extra=None):
    im = Image.new('P', (320, h), 0); d = ImageDraw.Draw(im)
    for x in range(320):
        top = int(height_fn(x))
        if top < h: d.line([x, top, x, h - 1], fill=fill); d.point((x, top), fill=edge)
        if extra: extra(d, x, top)
    return im
TAU = 2 * math.pi
hill = lambda x: 22 - 10 * math.sin(TAU * x / 320 * 3 + 2) - 6 * math.sin(TAU * x / 320 * 7)
near = strip(48, hill, 101, 100)
nd = ImageDraw.Draw(near)
for x in range(8, 320, 37):
    top = int(hill(x)); nd.polygon([(x, top - 14), (x - 5, top + 2), (x + 5, top + 2)], fill=102)
def cut(im):
    return [tile_id(im.crop((c * T, r * T, c * T + T, r * T + T))) for r in range(im.height // T) for c in range(im.width // T)]
def solid(colour): return tile_id(Image.new('P', (T, T), colour))
near_map = cut(near) + [solid(101)] * 20 * 3           # 20x6: strip + hill body below
assert len(tiles) <= HERO_FIRST, len(tiles)

# hero frames
def hero(flip, leg, jump=False):
    im = new_tile(); d = ImageDraw.Draw(im)
    def rect(a0, b0, a1, b1, c):
        for a in range(a0, a1 + 1):
            for b in range(b0, b1 + 1): d.point((15 - a if flip else a, b), fill=c)
    rect(5, 1, 10, 2, 33); rect(5, 3, 10, 6, 32); rect(9, 4, 9, 4, 37)
    rect(4, 7, 11, 11, 34); rect(4, 7, 4, 11, 35)
    if jump:
        rect(2, 5, 3, 7, 32); rect(12, 5, 13, 7, 32)
        rect(5, 12, 7, 13, 36); rect(9, 12, 10, 14, 36); rect(4, 14, 6, 14, 37); rect(9, 15, 11, 15, 37)
        return im
    rect(3, 8, 3, 10, 32); rect(12, 8, 12, 10, 32)
    if leg == 0: rect(5, 12, 6, 14, 36); rect(9, 12, 10, 14, 36); rect(5, 15, 7, 15, 37); rect(9, 15, 11, 15, 37)
    if leg == 1: rect(4, 12, 5, 14, 36); rect(10, 12, 11, 13, 36); rect(3, 15, 5, 15, 37); rect(11, 14, 13, 14, 37)
    if leg == 2: rect(6, 12, 7, 14, 36); rect(8, 12, 9, 14, 36); rect(6, 15, 7, 15, 37); rect(9, 15, 10, 15, 37)
    return im
hero_frames = [hero(0, 0), hero(0, 1), hero(0, 2), hero(1, 0), hero(1, 1), hero(1, 2), hero(0, 0, True), hero(1, 0, True)]

# flying blob, 2 frames (round, squashed); the box in the demo is 14 x 12 at (1, 2)
def blob(squash):
    im = new_tile(); d = ImageDraw.Draw(im)
    box = (1, 3, 14, 13) if squash else (2, 2, 13, 13)
    d.ellipse(box, fill=104); d.ellipse((box[0] + 1, box[1] + 1, box[2] - 2, box[3] - 2), fill=105)
    d.ellipse((box[0] + 3, box[1] + 2, box[0] + 5, box[1] + 3), fill=106)
    for ex in (6, 9): d.rectangle((ex, 6 + squash, ex, 8), fill=108); d.point((ex, 6 + squash), fill=107)
    return im
hero_frames += [blob(0), blob(1)]                       # frames 88 and 89

rows = (HERO_FIRST + len(hero_frames) + 19) // 20
sheet = Image.new('P', (20 * T, rows * T), 0)
for i, t in enumerate(tiles): sheet.paste(t, ((i % 20) * T, (i // 20) * T))
for i, t in enumerate(hero_frames):
    n = HERO_FIRST + i; sheet.paste(t, ((n % 20) * T, (n // 20) * T))
sheet.putpalette([v * 4 + v // 16 for rgb in pal for v in rgb])
sheet.save(out + '/WORLD.PCX')

# level: 60 x 24 tiles, two screens high
W, H = 60, 24
lv = [[0] * W for _ in range(H)]
for c in range(W):
    if c not in (22, 23, 41): lv[22][c] = GRASS; lv[23][c] = DIRT
for c in (0, W - 1):
    for r in range(H): lv[r][c] = STONE                 # side walls keep the hero inside
platforms = [(5, 19, 4, BRICK), (14, 17, 3, BRICK), (26, 19, 5, STONE), (34, 16, 3, BRICK), (44, 18, 4, BRICK),
             (52, 20, 3, STONE), (8, 14, 4, STONE), (19, 13, 3, BRICK), (28, 11, 4, BRICK), (38, 13, 4, STONE),
             (47, 10, 5, BRICK), (55, 15, 3, BRICK), (3, 9, 3, BRICK), (14, 7, 4, STONE), (33, 6, 3, BRICK),
             (42, 4, 4, STONE), (24, 3, 3, BRICK)]
for c0, r, n, t in platforms:
    for c in range(c0, c0 + n): lv[r][c] = t
for r in (20, 21): lv[r][30] = STONE; lv[r][48] = STONE
open(out + '/NEAR.BIN', 'wb').write(bytes(near_map))
open(out + '/LEVEL.BIN', 'wb').write(bytes(v for row in lv for v in row))

# sound effects: 11025 Hz, 8-bit mono
RATE = 11025
def write_wav(name, samples):
    w = wave.open(out + '/' + name, 'wb'); w.setnchannels(1); w.setsampwidth(1); w.setframerate(RATE)
    w.writeframes(bytes(max(0, min(255, int(128 + s * 100))) for s in samples)); w.close()
def jump():
    n, ph = int(RATE * 0.16), 0.0
    for i in range(n):
        t = i / n; ph += (260 + 520 * t) / RATE
        yield (1 if (ph % 1) < 0.5 else -1) * (1 - t) * 0.7
def land():
    n, lp = int(RATE * 0.10), 0.0
    for i in range(n):
        lp += (random.uniform(-1, 1) - lp) * 0.15
        yield lp * 3 * (1 - i / n) ** 2
def spark():
    n = int(RATE * 0.30)
    for i in range(n):
        t = i / n
        yield (random.uniform(-1, 1) if random.random() < 0.35 * (1 - t) + 0.05 else 0) * (1 - t)
write_wav('JUMP.WAV', jump()); write_wav('LAND.WAV', land()); write_wav('SPARK.WAV', spark())

# song: GFM1, 3 channels (lead, bass, bell), 64 steps of 140 ms, chords Am F C G
#   header "GFM1", channels, ms per step (16 bit), steps (16 bit), instrument per channel,
#   then steps x channels bytes: 0 = hold, 1..127 = note on (MIDI number), 128 = note off
chords = [(57, 60, 64), (53, 57, 60), (48, 52, 55), (55, 59, 62)]
lead_pattern = [0, None, 1, 2, None, 0, 1, 'off', 2, None, 1, 0, None, 2, 1, 'off']
song = []
for root, third, fifth in chords:
    tones = [root + 12, third + 12, fifth + 12]
    for s in range(16):
        p = lead_pattern[s]
        lead = 128 if p == 'off' else (0 if p is None else tones[p])
        bass = (root - 12 if s % 8 == 0 else root - 12 + 7 if s % 8 == 4 else 0) if s % 4 == 0 else (128 if s % 4 == 3 else 0)
        bell = third + 12 if s == 0 else (fifth + 12 if s == 8 else 0)
        song.append((lead, bass, bell))
data = b'GFM1' + struct.pack('<BHH', 3, 140, len(song)) + bytes([2, 1, 3])
data += bytes(v for row in song for v in row)
open(out + '/SONG.GFM', 'wb').write(data)
print('tiles', len(tiles), 'sheet', sheet.size, 'level', W, 'x', H, 'song steps', len(song))
