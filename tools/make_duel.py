#!/usr/bin/env python3
"""Builds looks/duel/duel.bin – own pixel art in the style of a 1983 console artillery duel (beige cannons on stepped
hills). Nothing taken from the original game: drawn here from scratch. W1S1 sheet: "W1S1", u16 w, h, pixels, 256 × RGB.
Cells (16×16, feet at the bottom): (0,0) barrel level · (16,0) barrel down · (32,0) barrel up (the 'aim' bands) ·
(48,0) idle 45° · (64,0) cannon tipped over (dead/hurt) · row 16: shell 2×2 (0,16), mine (16,16), drum (32,16),
crate (48,16), cursor cross (64,16) · row 32: explosion rings 9/21/25/41 at x 0/11/34/61."""
import os, struct
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'wkBallisticHistory', 'duel', 'duel.bin')
PAL = {'.': 0, 'Y': 1, 'y': 2, 'R': 3, 'O': 4, 'W': 5, 'G': 6, 'D': 7}
RGB = {0: (255, 0, 255), 1: (210, 202, 125), 2: (183, 137, 39), 3: (215, 108, 70), 4: (223, 177, 79), 5: (255, 255, 255),
       6: (128, 144, 0), 7: (93, 11, 146)}
BODY = ['......YYYY......', '....YYYYYYYY....', '...YYYYYYYYYY...', '...YYyYYyYYyY...', '..YYYYYYYYYYYY..', '.YYYYYYYYYYYYYY.']
def cannon(barrel):                 # barrel: list of (x, y) pixels in the 16×16 cell; body on rows 10..15
    g = [list('.' * 16) for _ in range(16)]
    for i, row in enumerate(BODY):
        for x, c in enumerate(row):
            if c != '.': g[10 + i][x] = c
    for x, y in barrel: g[y][x] = 'Y'
    return [''.join(r) for r in g]
LEVEL = [(x, y) for x in range(9, 16) for y in (10, 11)]
DOWN  = [(9 + k, 11 + k // 3) for k in range(7)] + [(9 + k, 12 + k // 3) for k in range(6)]
UP    = [(8 + k, 9 - k) for k in range(7)] + [(9 + k, 9 - k) for k in range(7)]
IDLE  = [(8 + k, 9 - k // 2) for k in range(7)] + [(9 + k, 9 - k // 2) for k in range(7)]
TIPPED = ['................'] * 9 + ['......YYYYYYY...', '....YYYYYYYYYY..', '...YyYYYYYYYYYY.', '..YYYYYYYYYYYYY.',
          '..YYyYYyYYyYYY..', '...YYYYYYYYYY...', '....YYYYYYYY....']
SHELL = ['YY', 'YY']
MINE = ['.RRRR.', 'RRWWRR', 'RRRRRR']
DRUM = ['OOOOOOOO', 'RRRRRRRR', 'RRRRRRRR', 'OOOOOOOO', 'RRRRRRRR', 'RRRRRRRR', 'OOOOOOOO', 'RRRRRRRR', 'RRRRRRRR', 'OOOOOOOO']
CRATE = ['yyyyyyyyy', 'yOOOyOOOy', 'yOOOyOOOy', 'yyyyyyyyy', 'yOOOyOOOy', 'yOOOyOOOy', 'yyyyyyyyy']
CROSS = ['...W...', '...W...', '.......', 'WW...WW', '.......', '...W...', '...W...']
RINGS = [9, 21, 25, 41]
W, H = 320, 80
pix = bytearray(W * H)
def put(g, x0, y0):
    for y, row in enumerate(g):
        for x, c in enumerate(row):
            if c != '.': pix[(y0 + y) * W + x0 + x] = PAL[c]
for i, b in enumerate([LEVEL, DOWN, UP, IDLE]): put(cannon(b), 16 * i, 0)
put(TIPPED, 64, 0)
put(SHELL, 7, 23); put(MINE, 21, 22); put(DRUM, 36, 19); put(CRATE, 51, 20); put(CROSS, 68, 20)
x = 0
for n in RINGS:                     # flash: beige/orange rings, light outside
    r = n / 2
    for yy in range(n):
        for xx in range(n):
            d = ((xx + .5 - r) ** 2 + (yy + .5 - r) ** 2) ** .5
            if d <= r: pix[(32 + yy) * W + x + xx] = PAL['Y'] if int((r - d) / 2) % 2 == 0 else PAL['O']
    x += n + 2
rgb = bytearray(768)
for k, (r, g, b) in RGB.items(): rgb[3 * k:3 * k + 3] = bytes((r, g, b))
open(OUT, 'wb').write(b'W1S1' + struct.pack('<HH', W, H) + bytes(pix) + bytes(rgb))
print(OUT)
