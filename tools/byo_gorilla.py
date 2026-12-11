#!/usr/bin/env python3
"""Bring your own GORILLA.BAS: draws the original gorillas and bananas from YOUR copy of the file (it is run by
qbdraw.py, a tiny QBasic graphics interpreter – nothing of Microsoft's is shipped with wkBallisticHistory) into a
copy of the module's sheet. The result stays on your machine.

  python3 tools/byo_gorilla.py path/to/GORILLA.BAS [--colours ega|cga]
  → wkBallisticHistory/gorilla/gorilla-byo.bin – the gorilla look uses it (Ctrl+J in a match: BYO <-> chimps)

"Pure MS style": the CGA gorillas (16×16 – they fit the chimp cells), three poses only; idle poses, headband,
juggling fall back to them. Colours: EGA tan (default) or CGA green. Pixel hats, mines, crates, fire, rings,
the mouse arrow stay ours.
"""
import argparse, os, re, struct, sys
sys.path.insert(0, os.path.dirname(__file__))
import qbdraw as q

HERE = os.path.dirname(os.path.abspath(__file__))
DIR = next((d for d in (os.path.join(HERE, '..', 'wkBallisticHistory', 'gorilla'), os.path.join(HERE, '..', 'gorilla'))   # repo / release zip
            if os.path.isfile(os.path.join(d, 'gorilla.bin'))), os.path.join(HERE, '..', 'wkBallisticHistory', 'gorilla'))

def main():
    ap = argparse.ArgumentParser()
    ap.add_argument('bas'); ap.add_argument('--colours', choices=('ega', 'cga'), default='ega')
    a = ap.parse_args()
    src = open(a.bas, 'rb').read().decode('cp437').replace('\r', '')
    if not re.search(r'^SUB DrawGorilla', src, re.M | re.I) or not re.search(r'CGABanana', src, re.I):
        sys.exit('this does not look like GORILLA.BAS (no SUB DrawGorilla / CGA banana data)')
    data = open(os.path.join(DIR, 'gorilla.bin'), 'rb').read()
    W, H = struct.unpack_from('<HH', data, 4)
    pix = bytearray(data[8:8 + W * H]); rgb = data[8 + W * H:]
    body = 2 if a.colours == 'ega' else 13              # sheet palette: 2 = tan (255,170,85) = EGA gorilla, 13 = CGA green
    yellow = 4 if a.colours == 'ega' else 7             # bananas: EGA yellow / CGA brown-red
    poses = {}
    for arms in (3, 2, 1):                              # ARMSDOWN, LEFTUP, RIGHTUP
        cv = q.Canvas(320, 200, 1); it = q.Interp(src, cv, 1)
        it.vars.update(OBJECTCOLOR=1, BACKATTR=0, SUNATTR=3)
        it.run_sub('DrawGorilla', x=100, y=100, arms=arms)
        poses[arms] = cv.crop(*next(iter(cv.gets.values())))
    def put(img, x0, y0, colour, h=16):
        for y in range(h):
            for x in range(16): pix[(y0 + y) * W + x0 + x] = 0
        oy = y0 + h - len(img)
        for y, row in enumerate(img):
            for x, v in enumerate(row[:16]):
                if v: pix[(oy + y) * W + x0 + x] = colour
    down, left, right = poses[3], poses[2], poses[1]
    for x, img in ((0, down), (16, left), (32, right), (48, right), (80, down), (96, down), (160, down)):
        put(img, x, 0, body)
    for k, img in enumerate((left, right, left, right)):        # "juggling" cells 16×24 → plain arm swing
        put(img, 160 + 16 * k, 32, body, h=24)
    bd = q.banana_data(src, 1)
    for i, k in enumerate(('Left', 'Up', 'Right', 'Down')):
        b = q.put_cga(bd[k]); bx, by = 16 * i, 16
        for y in range(16):
            for x in range(16): pix[(by + y) * W + bx + x] = 0
        ox, oy = bx + (16 - len(b[0])) // 2, by + (16 - len(b)) // 2
        for y, row in enumerate(b):
            for x, v in enumerate(row):
                if v: pix[(oy + y) * W + ox + x] = yellow
    out = os.path.join(DIR, 'gorilla-byo.bin')
    open(out, 'wb').write(data[:8] + bytes(pix) + rgb)
    print(f'{out} written ({a.colours} colours). The gorilla look picks it up at the next start of W:A.')

if __name__ == '__main__':
    main()
