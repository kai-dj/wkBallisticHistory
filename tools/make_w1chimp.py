#!/usr/bin/env python3
"""Builds the worms1 look's own graphics ("chimp mode", no Worms 1 copy needed) – pixel worms *in the style of* a 1995
DOS worms game, drawn here from scratch (spines + discs, nothing traced or taken from the original):

  looks/worms1/w1chimp.bin        W1S1 sheet ("W1S1", u16 w, h, pixels, 256 × RGB), 16×16 cells, worms face right
  looks/worms1/w1chimp-map.txt    W:A sprite → cell (format: see worms1-map.txt)
  looks/worms1/w1chimp-water.bin  "W1W1" + 5 layers × 8 frames × (264 × 9) wave strips (index 128 = clear, 80..95 =
                                  water colours) + 16 × RGB water blues

  python3 tools/make_w1chimp.py [--preview out.png]
"""
import math, os, struct, sys

HERE = os.path.dirname(os.path.abspath(__file__))
LOOK = os.path.join(HERE, '..', 'wkBallisticHistory', 'worms1')

# ---- palette (index 0 = background, 8 is the hat slot in all our sheets → unused here)
RGB = {0: (255, 0, 255), 1: (255, 255, 255), 2: (24, 16, 24), 3: (247, 150, 140), 4: (196, 88, 96), 5: (150, 150, 160),
       6: (84, 84, 96), 7: (166, 104, 44), 9: (214, 36, 28), 10: (255, 222, 40), 11: (255, 140, 20), 12: (56, 168, 64),
       13: (196, 196, 184), 14: (110, 110, 100), 15: (70, 120, 255), 16: (120, 70, 24), 17: (32, 96, 40)}
K = {'.': 0, 'W': 1, 'k': 2, 'P': 3, 'p': 4, 'g': 5, 'G': 6, 'b': 7, 'R': 9, 'Y': 10, 'O': 11, 'E': 12, 'S': 13,
     's': 14, 'B': 15, 'n': 16, 'e': 17}

W, H = 320, 224
pix = bytearray(W * H)


def put(x, y, c):
    if 0 <= x < W and 0 <= y < H: pix[y * W + x] = c


def get(x, y):
    return pix[y * W + x] if 0 <= x < W and 0 <= y < H else 0


def art(rows, x0, y0):
    for y, row in enumerate(rows):
        for x, c in enumerate(row):
            if c != '.': put(x0 + x, y0 + y, K[c])


# ---- worms: a spine from tail to head, discs growing towards the head, shade on the lower/back side, 2-px eye
def worm(cx, cy, spine, eye=True, look=(1, 0), body=3, shade=4, band=None):
    cell = set()
    n = len(spine)
    for i in range(n - 1):
        (x1, y1), (x2, y2) = spine[i], spine[i + 1]
        steps = int(max(abs(x2 - x1), abs(y2 - y1)) * 4) + 1
        for s in range(steps + 1):
            t = (i + s / steps) / (n - 1)
            x, y = x1 + (x2 - x1) * s / steps, y1 + (y2 - y1) * s / steps
            r = 1.3 + 1.5 * t ** 1.3                        # thin tail, round head
            for yy in range(int(y - r - 1), int(y + r + 2)):
                for xx in range(int(x - r - 1), int(x + r + 2)):
                    if (xx + .5 - x - .5) ** 2 + (yy + .5 - y - .5) ** 2 <= r * r: cell.add((xx, yy))
    cell = {(x, y) for x, y in cell if 0 <= x < 16 and 0 <= y < 16}
    for x, y in cell:
        lower = (x, y + 1) not in cell or (x - look[0], y) not in cell     # bottom / back edge darker
        put(cx + x, cy + y, shade if lower else body)
    if band:
        hx, hy = spine[-1]
        for dx in (-1, 0, 1, 2):
            if (round(hx) + dx, round(hy) + 1) in cell: put(cx + round(hx) + dx, cy + round(hy) + 1, band)
    if eye:
        hx, hy = round(spine[-1][0]), round(spine[-1][1])
        ex, ey = hx + (1 if look[0] > 0 else -1 if look[0] < 0 else 0), hy - 1 + look[1]
        put(cx + ex, cy + ey, 1); put(cx + ex, cy + ey - 1, 1)   # 2 white pixels, one above the other
        put(cx + ex + (1 if look[0] >= 0 else -1), cy + ey, 2)   # pupil in front
    return cell


STAND = [(3, 15), (6, 15), (8, 14), (9, 12), (9, 10), (9, 8), (9, 6)]
WALK = [STAND,
        [(4, 15), (6, 14), (7, 12.5), (8.5, 12), (9.5, 10), (9.5, 8), (9.5, 6.5)],
        [(5, 15), (6.5, 13), (8, 12), (9.5, 12.5), (10, 10.5), (10, 8.5), (10, 7)],
        [(4, 15), (6, 14), (7, 12.5), (8.5, 12), (9.5, 10), (9.5, 8), (9.5, 6.5)],
        [(2, 15), (5, 15), (8, 14.5), (9.5, 12.5), (9.5, 10), (9.5, 8), (9.5, 6)]]
LEAN = lambda dy: [(x, y + (x - 8) * dy) for x, y in STAND]


def gun(cx, cy, ang, kind):
    """weapon in front of the head row: ang 0 flat, + down, − up (deg)"""
    a = math.radians(ang)
    L, thick, col = {'baz': (7, 2, 'G'), 'small': (4, 1, 'g'), 'shot': (6, 1, 'G'), 'torch': (4, 2, 'O'),
                     'drill': (4, 2, 'g')}[kind]
    for i in range(L):
        for j in range(thick):
            put(cx + round(9 + i * math.cos(a) - j * math.sin(a)), cy + round(10 + i * math.sin(a) + j * math.cos(a)), K[col])


def ring(cx, cy, n, colours):
    r = n / 2
    for yy in range(n):
        for xx in range(n):
            d = math.hypot(xx + .5 - r, yy + .5 - r)
            if d <= r and d >= r - 2: put(cx + xx, cy + yy, K[colours[int(d) % len(colours)]])


cells = {}                                                  # name → (x, y) for the map comments
# row 0: walk ×5 (0..64), stand (80), big eyes ×2 (96, 112), fist/headband (128), throw-hold (144), dyn (160)
for i, sp in enumerate(WALK): worm(16 * i, 0, sp)
worm(80, 0, STAND)
worm(96, 0, STAND, look=(1, -1)); worm(112, 0, STAND, look=(-1, -1))
worm(128, 0, STAND, band=9)
worm(144, 0, STAND); art(['.EE.', 'EEEE', '.EE.'], 144 + 11, 10)          # grenade in front
worm(160, 0, STAND); art(['R', 'R', 'R', 'R'], 160 + 12, 9); put(160 + 12, 8, K['Y'])   # dynamite stick
# rows 16/32/48 = aim bands flat / down / up: bazooka (0), small gun (16), shotgun (32), firing flash (48), torch (64), drill (80)
for b, ang in enumerate((0, 30, -30)):
    y = 16 * (b + 1)
    for k, kind in enumerate(('baz', 'small', 'shot', 'small', 'torch', 'drill')):
        worm(16 * k, y, STAND); gun(16 * k, y, ang, kind)
    a = math.radians(ang)                                    # flash for the firing cell (48)
    put(48 + round(9 + 5 * math.cos(a)), y + round(10 + 5 * math.sin(a)), K['Y'])
    put(48 + round(9 + 6 * math.cos(a)), y + round(10 + 6 * math.sin(a)), K['O'])
# row 64: throw ×4 (0..48): grenade going up and away; jump (64), fall (80), slide (96)
for i in range(4):
    worm(16 * i, 64, STAND if i % 2 == 0 else WALK[2]); art(['EE', 'EE'], 16 * i + 11 + i, 64 + 9 - 2 * i)
worm(64, 64, [(4, 13), (6, 12), (8, 10), (9, 8), (10, 6), (11, 4)])
worm(80, 64, [(4, 9), (6, 11), (8, 12), (10, 11), (11, 9), (11, 7)])
worm(96, 64, [(1, 15), (4, 15), (7, 15), (10, 14), (12, 13), (13, 12)])
# row 80: roll ×8 (0..112) – the standing worm turned in 45° steps around the cell centre; bungee head-down (128)
for i in range(8):
    a = math.radians(45 * i)
    sp = [(8 + (x - 8) * math.cos(a) - (y - 9) * math.sin(a), 9 + (x - 8) * math.sin(a) + (y - 9) * math.cos(a)) for x, y in STAND]
    worm(16 * i, 80, sp, eye=False)
worm(128, 80, [(8, 1), (8, 3), (8, 5), (8, 7), (8, 9), (8, 11)], look=(1, 1))
# row 96: dying ×6 (0..80: worm squashes, then a small blast), teleport sparkle ×3 (96..128)
for i in range(4):
    s = 1 - i * 0.2
    worm(16 * i, 96, [(x, 15 - (15 - y) * s) for x, y in STAND], eye=i < 3)
ring(64 + 3, 96 + 6, 10, 'YO'); ring(80 + 1, 96 + 2, 14, 'OR')
for i in range(3):
    worm(96 + 16 * i, 96, STAND, eye=True)
    for (dx, dy) in ((2, 4), (13, 6), (5, 2), (12, 12), (3, 11))[i:i + 3]: put(96 + 16 * i + dx, 96 + dy, K['W'])
# row 112: missile ×16 angles (frame 0 = up, clockwise)
for i in range(16):
    a = math.radians(22.5 * i - 90)
    for t in range(-3, 4):
        for w in (-0.5, 0.5):
            put(16 * i + round(8 + t * math.cos(a) - w * math.sin(a)), 112 + round(8 + t * math.sin(a) + w * math.cos(a)),
                K['R'] if t >= 2 else K['G'])
# row 128: small objects
art(['.EE.', 'EEEE', 'EEEE', '.EE.'], 0, 128)                 # grenade 4×4 at (0,128)
art(['.GG.', 'GsGG', 'GGGG', '.GG.'], 4, 128)                 # cluster 4×4 at (4,128)
art(['ee', 'ee'], 8, 128)                                     # cluster bits 2×2 at (8,128)
art(['.sssss.', 'sgggggs', '.sRsss.'], 16, 128)               # mine 7×3 at (16,128)
art(['.sssss.', 'sgggggs', '.sssss.'], 16, 132)               # mine off 7×3 at (16,132)
art(['RRRRRR', 'ROOOOR', 'RRRRRR', 'RRRRRR', 'ROOOOR', 'RRRRRR', 'RRRRRR', 'ROOOOR'], 24, 128)   # oil drum 6×8
art(['.WWWW..', 'WWWWWWk', 'WWWWWWW', '.WWWWW.', '.k..k..'], 32, 128)   # sheep 7×5 at (32,128)
art(['.WWWW..', 'WWWWWWk', 'WWWWWWW', '.WWWWW.', 'k....k.'], 40, 128)   # sheep step 7×5 at (40,128)
art(['bbbbbbbbbbbbb', 'bnnnnnbnnnnnb', 'bnnnnnbnnnnnb', 'bnnnnnbnnnnnb', 'bbbbbbbbbbbbb', 'bnnnnnbnnnnnb',
     'bnnnnnbnnnnnb', 'bnnnnnbnnnnnb', 'bnnnnnbnnnnnb', 'bnnnnnbnnnnnb', 'bnnnnnbnnnnnb', 'bbbbbbbbbbbbb'], 48, 128)  # crate 13×12
art(['WWWWWWWWWWWWW', 'WWWWWRRRWWWWW', 'WWWWWRRRWWWWW', 'WWWWWRRRWWWWW', 'WRRRRRRRRRRRW', 'WRRRRRRRRRRRW',
     'WRRRRRRRRRRRW', 'WWWWWRRRWWWWW', 'WWWWWRRRWWWWW', 'WWWWWRRRWWWWW', 'WWWWWWWWWWWWW', 'sssssssssssss'], 64, 128)  # health 13×12
art(['ee.', 'eee'], 80, 128)                                  # air bomb 3×2
art(['...W...', '...W...', '.......', 'WW...WW', '.......', '...W...', '...W...'], 88, 128)   # crosshair 7×7 at (88,128)
for i in range(8):                                            # banana ×8 turns, 16×16 at (96 + 16i, 128)? → row 144
    a = math.radians(45 * i)
    for t in range(-3, 4):
        b = 1.2 * (1 - (t / 3.5) ** 2)
        put(16 * i + round(8 + t * math.cos(a) - b * math.sin(a)), 144 + round(8 + t * math.sin(a) + b * math.cos(a)), K['Y'])
for i in range(4):                                            # fire ball ×4 at (128 + 16i, 144)
    ring(128 + 16 * i + 4, 144 + 4, 8 - i, 'BW')
for i in range(3):                                            # flames ×3, 16×11 at (192 + 16i, 144)
    for x in range(16):
        h = int(4 + 4 * abs(math.sin((x + 3 * i) * 0.9)))
        for y in range(h): put(192 + 16 * i + x, 144 + 10 - y, K['Y' if y < 2 else 'O' if y < 5 else 'R'])
for i in range(10):                                           # lit dynamite ×10 (fuse burns down) at (16i, 160)
    art(['RR', 'RR', 'RR', 'RR', 'RR', 'RR'], 16 * i + 7, 160 + 9)
    for f in range(5 - i // 2): put(16 * i + 8, 160 + 8 - f, K['s'])
    put(16 * i + 8, 160 + 8 - (5 - i // 2), K['Y' if i % 2 else 'O'])
# row 176: graves ×6 (16×13) and explosion rings 9/21/25/41 + the "pow" star 24×26
GRAVES = [['...SSS...', '..SSSSS..', '.SSsSsSS.', '.SSSSSSS.', '.SSSSSSS.', '.SSSSSSS.', '.SSSSSSS.', '.SSSSSSS.', 'sssssssss'],
          ['....S....', '..SSSSS..', '....S....', '....S....', '....S....', '....S....', '....S....', '...SSS...', 'sssssssss'],
          ['..SSSSS..', '.SSSSSSS.', '.SsSSSsS.', '.SSSSSSS.', '.SSSSSSS.', '.SSSSSSS.', '.SSSSSSS.', 'SSSSSSSSS', 'sssssssss']]
for i in range(6): art(GRAVES[i % 3], 16 * i + 3, 176 + 4)
x = 96
for n in (9, 21, 25, 41):
    ring(x, 176, n, 'YOR'); cells['ring%d' % n] = (x, 176); x += n + 2
for i in range(26):                                           # star burst 24×26 at (296? no room) → (0, 196)
    pass
for k in range(12):
    a = math.radians(30 * k)
    for t in range(4 if k % 2 else 11):
        put(round(12 + t * math.cos(a)), 196 + round(13 + t * math.sin(a)), K['Y' if t < 5 else 'O'])
# turn arrows 15×15 at (32, 196) red, (48, 196) green – team colours come from W:A
for cx, c in ((32, 'R'), (48, 'E')):
    for y in range(8):
        for xx in range(5, 10): put(cx + xx, 196 + y, K[c])
    for y in range(7):
        for xx in range(y, 15 - y): put(cx + xx, 196 + 8 + y, K[c])

rgb = bytearray(768)
for k, (r, g, b) in RGB.items(): rgb[3 * k:3 * k + 3] = bytes((r, g, b))
open(os.path.join(LOOK, 'w1chimp.bin'), 'wb').write(b'W1S1' + struct.pack('<HH', W, H) + bytes(pix) + bytes(rgb))

# ---- water: 5 layers × 8 frames, 264 × 9; pointed crests from summed sines + a hash ripple, brighter crest tips
SW, SH = 264, 9
water = bytearray()
for L in range(5):
    for f in range(8):
        for y in range(SH):
            for xx in range(SW):
                ph = 2 * math.pi * f / 8
                top = 2.2 + 1.3 * math.sin(2 * math.pi * xx / 66 - ph) + 0.7 * math.sin(2 * math.pi * xx / 22 + ph * 2 + L)
                top += ((xx * 7 + L * 13) % 5 == 0) * -1               # a few crest spikes
                if y < top: v = 128
                elif y < top + 1: v = 85 + L * 2 + 3                    # crest highlight
                elif y < top + 2.5: v = 84 + L * 2
                else: v = 82 + L * 2 + (1 if (xx + y * 3 + f) % 7 == 0 else 0)
                water.append(min(v, 95) if v != 128 else 128)
BLUES = [(0, 22, 132), (0, 32, 140), (0, 40, 148), (0, 48, 156), (0, 58, 164), (0, 68, 172), (0, 80, 180), (0, 92, 188),
         (0, 104, 196), (0, 116, 204), (0, 130, 212), (0, 144, 222), (0, 160, 232), (0, 176, 240), (0, 194, 248), (0, 210, 255)]
open(os.path.join(LOOK, 'w1chimp-water.bin'), 'wb').write(b'W1W1' + bytes(water) + bytes(c for rgbt in BLUES for c in rgbt))

if '--preview' in sys.argv:
    from PIL import Image
    im = Image.new('RGB', (W, H))
    im.putdata([RGB.get(v, (0, 0, 0)) if v else (40, 40, 40) for v in pix])
    out = sys.argv[sys.argv.index('--preview') + 1]
    im.resize((W * 4, H * 4), Image.NEAREST).save(out)
    print(out)
print('ok')
