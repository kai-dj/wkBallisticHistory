#!/usr/bin/env python3
"""Builds looks/scorch/scorch.bin – own pixel art in the style of a 1991 DOS tank artillery game (small dome tanks,
fire-coloured explosions). Drawn here from scratch. Index 8 ('H') is painted in the team colour by the module.
Cells (16×16, feet at the bottom): (0,0) tank · (16,0) wrecked tank · row 16: shell (0,16), mine (16,16), drum (32,16),
crate (48,16), cursor (64,16) · row 32: explosion discs 9/21/25/41 at x 0/11/34/61 (red outside → yellow inside)."""
import os, struct
OUT = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'wkBallisticHistory', 'scorch', 'scorch.bin')
PAL = {'.': 0, 'R': 1, 'O': 2, 'Y': 3, 'W': 4, 'D': 5, 'g': 6, 'H': 8}
RGB = {0: (255, 0, 255), 1: (220, 30, 20), 2: (250, 140, 20), 3: (255, 240, 80), 4: (255, 255, 255), 5: (90, 90, 90),
       6: (150, 150, 150), 8: (200, 200, 200)}
TANK = ['................'] * 10 + ['......HHHH......', '.....HHHHHH.....', '...HHHHHHHHHH...', '..DDDDDDDDDDDD..',
        '..DgDgDgDgDgDD..', '...DDDDDDDDDD...']
WRECK = ['................'] * 12 + ['....D..DDD.D....', '..DDDDDDDDDDDD..', '..DgDgDgDgDgDD..', '...DDDDDDDDDD...']
SHELL = ['WW', 'WW']
MINE = ['.DDDD.', 'DDRRDD', 'DDDDDD']
DRUM = ['DDDDDDDD', 'RRRRRRRR', 'RRRRRRRR', 'DDDDDDDD', 'RRRRRRRR', 'RRRRRRRR', 'DDDDDDDD', 'RRRRRRRR', 'RRRRRRRR', 'DDDDDDDD']
CRATE = ['ggggggggg', 'gDDDgDDDg', 'gDDDgDDDg', 'ggggggggg', 'gDDDgDDDg', 'gDDDgDDDg', 'ggggggggg']
CROSS = ['...W...', '...W...', '.......', 'WW...WW', '.......', '...W...', '...W...']
RINGS = [9, 21, 25, 41]
W, H = 320, 80
pix = bytearray(W * H)
def put(g, x0, y0):
    for y, row in enumerate(g):
        for x, c in enumerate(row):
            if c != '.': pix[(y0 + y) * W + x0 + x] = PAL[c]
put(TANK, 0, 0); put(WRECK, 16, 0)
put(SHELL, 7, 23); put(MINE, 21, 22); put(DRUM, 36, 19); put(CRATE, 51, 20); put(CROSS, 68, 20)
x = 0
for n in RINGS:                     # filled disc: red rim, orange, yellow core
    r = n / 2
    for yy in range(n):
        for xx in range(n):
            d = ((xx + .5 - r) ** 2 + (yy + .5 - r) ** 2) ** .5
            if d <= r: pix[(32 + yy) * W + x + xx] = PAL['R'] if d > r * .7 else PAL['O'] if d > r * .35 else PAL['Y']
    x += n + 2
rgb = bytearray(768)
for k, (r, g, b) in RGB.items(): rgb[3 * k:3 * k + 3] = bytes((r, g, b))
open(OUT, 'wb').write(b'W1S1' + struct.pack('<HH', W, H) + bytes(pix) + bytes(rgb))
print(OUT)
