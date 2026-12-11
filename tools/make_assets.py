#!/usr/bin/env python3
"""Builds the module's own data files (nothing Microsoft-derived):
  module/gorilla.bin      W1S1 sheet (wkWormsOne format: "W1S1", u16 w, h, pixels, 256 × RGB) from our own draft
                          sprites in draft_sprites.py: cell (0,0) chimp arms down, (16,0) left up, (32,0) right up,
                          row 16: banana in 4 turns, row 32+: red explosion rings (sizes of W:A's circle sprites)
  module/ibm-ega-8x14.bin 8×14 glyphs 0..255 (14 bytes each, bit 7 = left) from VileR's Bm437_IBM_EGA_8x14.FON
                          (Ultimate Oldschool PC Font Pack, CC BY-SA 4.0 – see module/third_party/)
  tools/make_assets.py [path/to/Bm437_IBM_EGA_8x14.FON]
"""
import os, struct, sys
sys.path.insert(0, os.path.dirname(__file__))
import draft_sprites as d

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, '..', 'wkBallisticHistory', 'gorilla')

PAL = {'.': 0, 'B': 1, 'F': 2, 'e': 3, 'Y': 4, 't': 5, 'R': 6, 'r': 7, 'H': 8, 'G': 9, 'D': 10, 'W': 11, 'L': 12, 'g': 13}
RGB = {0: (255, 0, 255), 1: (170, 85, 0), 2: (255, 170, 85), 3: (0, 0, 0), 4: (255, 255, 85), 5: (85, 85, 0),
       6: (255, 85, 85), 7: (170, 0, 0), 8: (85, 85, 85), 9: (170, 170, 170), 10: (85, 85, 85), 11: (255, 255, 255), 12: (85, 255, 85), 13: (0, 170, 0)}
# index 8 'H' = hat: the module paints it in the hat's own colour (keyword in the wkHatFun hat name)
BOTH_UP = '''
.FFF.......FFF..
.BB..BBBBB..BB..
.BB.BBBBBBB.BB..
.BB.BFeFeFB.BB..
.BB.BFFFFFB.BB..
.BB..BFFFB..BB..
.BBBBBBBBBBBBB..
..BBBBBBBBBBB...
.....BBBBB......
.....BBBBB......
.....BBBBB......
.....BB.BB......
....BB...BB.....
....BB...BB.....
....FFF.FFF.....
................
'''
HAT = '''
......HHH.......
......HHH.......
....HHHHHHH.....
'''
MINE = '''
.GGGG.
GGRRGG
DDDDDD
'''
DRUM = '''
DDDDDDDD
RRRRRRRR
rrrrrrrr
RRRRRRRR
RRRRRRRR
rrrrrrrr
RRRRRRRR
RRRRRRRR
rrrrrrrr
DDDDDDDD
'''
WCRATE = '''
BBBBBBBB
BFFFFFFB
BFBFFBFB
BFFBBFFB
BFFBBFFB
BFBFFBFB
BFFFFFFB
BFFFFFFB
BBBBBBBB
'''
HCRATE = '''
GGGGGGGG
GWWRRWWG
GWWRRWWG
GRRRRRRG
GRRRRRRG
GWWRRWWG
GWWRRWWG
GWWWWWWG
GGGGGGGG
'''
BLINK = '''
................
.....BBBBB......
....BBBBBBB.....
....BFBFBFB.....
....BFFFFFB.....
.....BFFFB......
...BBBBBBBBB....
..BBBBBBBBBBB...
.BBB.BBBBB.BBB..
.BB..BBBBB..BB..
.BB..BBBBB..BB..
.BB..BB.BB..BB..
.BB.BB...BB.BB..
FFF.BB...BB.FFF.
....FFF.FFF.....
................
'''
MUNCH = '''
................
.....BBBBB......
....BBBBBBB.Y...
....BFeFeFB.Y...
....BFFFFFBYt...
.....BFFFBFF....
...BBBBBBBBB....
..BBBBBBBBBBB...
.BBB.BBBBB......
.BB..BBBBB......
.BB..BBBBB......
.BB..BB.BB......
.BB.BB...BB.....
FFF.BB...BB.....
....FFF.FFF.....
................
'''
ARROW = '''
e.......
ee......
eWe.....
eWWe....
eWWWe...
eWWWWe..
eWWWWWe.
eWWWWWWe
eWWWeeee
eWeWe...
ee.eWe..
e...ee..
'''
FIRE1 = '''
.R..
.RR.
RRR.
RRRR
.RR.
'''
FIRE2 = '''
..R.
.RR.
.RRR
RRRR
.RR.
'''
def juggle(bananas):     # 16 × 24: chimp with both arms up in rows 8–23, small bananas (2×2) above
    g = [list('.' * 16) for _ in range(8)] + [list(r) for r in BOTH_UP.strip('\n').split('\n')]
    for bx, by in bananas:
        g[by][bx] = 'Y'; g[by][bx + 1] = 'Y'; g[by + 1][bx + 1] = 't'
    return '\n'.join(''.join(r) for r in g)
JUGGLE = [juggle([(1, 5), (6, 0)]), juggle([(3, 2), (10, 1)]), juggle([(7, 0), (12, 5)]), juggle([(10, 2), (2, 2)])]
BAND = '''
................
.....BBBBB......
....RRRRRRRRR...
....BFeFeFB.RR..
....BFFFFFB.....
.....BFFFB......
...BBBBBBBBB....
..BBBBBBBBBBB...
.BBB.BBBBB.BBB..
.BB..BBBBB..BB..
.BB..BBBBB..BB..
.BB..BB.BB..BB..
.BB.BB...BB.BB..
FFF.BB...BB.FFF.
....FFF.FFF.....
................
'''
# extra cells: (art, x, y) – positions are used by gorilla-map.txt
EXTRA = [(BOTH_UP, 48, 0), (HAT, 64, 0), (BLINK, 80, 0), (MUNCH, 96, 0), (ARROW, 112, 0), (FIRE1, 128, 0), (FIRE2, 136, 0),
         (BAND, 160, 0), (JUGGLE[0], 160, 32), (JUGGLE[1], 176, 32), (JUGGLE[2], 192, 32), (JUGGLE[3], 208, 32), (MINE, 110, 32), (DRUM, 120, 32), (WCRATE, 130, 32), (HCRATE, 140, 32)]
RINGS = [9, 21, 25, 41]          # W:A circle25/50/75/100 sprite sizes

def sheet():
    W, H = 320, 32 + 48
    pix = bytearray(W * H)
    def put(g, x0, y0):
        for y, row in enumerate(g):
            for x, c in enumerate(row):
                if c != '.': pix[(y0 + y) * W + x0 + x] = PAL[c]
    own16, _ = d.own_sets()
    for i in range(3): put(own16[i], 16 * i, 0)
    for art, ex, ey in EXTRA: put(d.grid(art), ex, ey)
    pix[0 * W + 32 + 12] = pix[0 * W + 32 + 13] = PAL['Y']     # the throwing hand holds a banana (fixed, no angle)
    for i in range(4):                               # bananas centred in 16×16 cells
        b = own16[3 + i]; put(b, 16 * i + (16 - len(b[0])) // 2, 16 + (16 - len(b)) // 2)
    x = 0                                            # explosion: concentric rings, light red outside, dark inside
    for n in RINGS:
        r = n / 2
        for yy in range(n):
            for xx in range(n):
                dist = ((xx + .5 - r) ** 2 + (yy + .5 - r) ** 2) ** .5
                if dist <= r: pix[(32 + yy) * W + x + xx] = 6 if int((r - dist) / 2) % 2 == 0 else 7
        x += n + 2
    n = 41; r = n / 2                                  # poison gas: the same rings in greens at (224,32)
    for yy in range(n):
        for xx in range(n):
            dist = ((xx + .5 - r) ** 2 + (yy + .5 - r) ** 2) ** .5
            if dist <= r: pix[(32 + yy) * W + 224 + xx] = 12 if int((r - dist) / 2) % 2 == 0 else 13
    rgb = bytearray(768)
    for k, (r, g, b) in RGB.items(): rgb[3 * k:3 * k + 3] = bytes((r, g, b))
    open(os.path.join(OUT, 'gorilla.bin'), 'wb').write(b'W1S1' + struct.pack('<HH', W, H) + bytes(pix) + bytes(rgb))
    print('gorilla.bin', W, H, 'rings at y 32, x', [sum(RINGS[:i]) + 2 * i for i in range(4)])

def font(path):
    data = open(path, 'rb').read()
    ne = struct.unpack_from('<I', data, 0x3C)[0]
    assert data[ne:ne + 2] == b'NE'
    rt = ne + struct.unpack_from('<H', data, ne + 0x24)[0]
    shift = struct.unpack_from('<H', data, rt)[0]; p = rt + 2
    while True:                                       # resource table: find RT_FONT (0x8008)
        typ, cnt = struct.unpack_from('<HH', data, p); p += 8
        if typ == 0: raise SystemExit('no font resource')
        if typ == 0x8008:
            off = struct.unpack_from('<H', data, p)[0] << shift; break
        p += 12 * cnt
    f = data[off:]
    ver, = struct.unpack_from('<H', f, 0)
    h, = struct.unpack_from('<H', f, 88); first, last = f[95], f[96]
    ct = 118 if ver == 0x200 else 148
    out = bytearray(256 * 14)
    for ch in range(first, last + 1):
        w, o = struct.unpack_from('<HH' if ver == 0x200 else '<HI', f, ct + (ch - first) * (4 if ver == 0x200 else 6))
        assert w == 8 and h == 14, (w, h)
        out[ch * 14:ch * 14 + 14] = f[o:o + 14]
    open(os.path.join(OUT, 'ibm-ega-8x14.bin'), 'wb').write(bytes(out))
    print('ibm-ega-8x14.bin, chars', first, '..', last, '| A =', [format(b, '08b') for b in out[65 * 14:66 * 14]])

sheet()
if len(sys.argv) > 1: font(sys.argv[1])
