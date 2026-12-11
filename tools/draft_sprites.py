#!/usr/bin/env python3
"""Own gorilla/banana sprites in the GORILLA.BAS *manner* (draft 1, 2026-12-11) – drawn by hand as text, not derived
from Microsoft's code – imported by make_assets.py.
"""
import os, sys
sys.path.insert(0, os.path.dirname(__file__))
from PIL import Image, ImageDraw

# ---- own art ------------------------------------------------------------------------------------------------
# B body, F face/hands, e eye, t banana tip, Y banana, . transparent
G16_DOWN = """
................
.....BBBBB......
....BBBBBBB.....
....BFeFeFB.....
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
"""
G16_LEFT_UP = """
.FFF............
.BB..BBBBB......
.BB.BBBBBBB.....
.BB.BFeFeFB.....
.BB.BFFFFFB.....
.BB..BFFFB......
.BBBBBBBBBBB....
..BBBBBBBBBBB...
....BBBBBB.BBB..
.....BBBBB..BB..
.....BBBBB..BB..
.....BB.BB..BB..
....BB...BB.BB..
....BB...BB.FFF.
....FFF.FFF.....
................
"""
G8_DOWN = """
..BBBB..
..BeeB..
..BFFB..
BBBBBBBB
B.BBBB.B
F.BBBB.F
..B..B..
.FF..FF.
"""
G8_LEFT_UP = """
F.BBBB..
B.BeeB..
B.BFFB..
BBBBBBBB
..BBBB.B
..BBBB.F
..B..B..
.FF..FF.
"""
BAN = """
......t
.....YY
....YYY
..YYYY.
tYYY...
"""
BAN8 = """
...t
..YY
.YY.
tY..
"""

def grid(s): return [list(r) for r in s.strip('\n').split('\n')]
def mirror(g): return [r[::-1] for r in g]
def shift_mirror16(g):   # 16-wide sprites are 15 wide + 1 spare column: mirror inside the 15
    return [r[:15][::-1] + r[15:] for r in g]
def rot(g): return [list(r) for r in zip(*g[::-1])]   # 90° clockwise

def own_sets():
    d16, l16 = grid(G16_DOWN), grid(G16_LEFT_UP)
    d8, l8 = grid(G8_DOWN), grid(G8_LEFT_UP)
    b, b8 = grid(BAN), grid(BAN8)
    bans = [b, rot(b), rot(rot(b)), rot(rot(rot(b)))]
    bans8 = [b8, rot(b8), rot(rot(b8)), rot(rot(rot(b8)))]
    return ([d16, l16, shift_mirror16(l16)] + bans, [d8, l8, mirror(l8)] + bans8)
