#!/usr/bin/env python3
"""Mini QBasic graphics interpreter: runs the drawing SUBs of a GORILLA.BAS directly from the source text
(no DOSBox) and renders them into an indexed canvas – for research and comparison with real screenshots.

Supports just what the drawing code needs: LINE [B|BF], PSET, CIRCLE (arcs, aspect), PAINT, GET (records the
rectangle), PUT of the banana DATA, FOR/NEXT, SELECT CASE, IF/ELSE (block + single line), assignments.

  qbdraw.py GORILLA.BAS --mode 9 --out sheet.png
"""
import math, re, sys, argparse

# EGA: 16 attributes → 64-colour palette (6 bit rgbRGB); SetScreen in GORILLA.BAS remaps some attributes
def ega64(v):
    r = ((v >> 2) & 1) * 2 + ((v >> 5) & 1)
    g = ((v >> 1) & 1) * 2 + ((v >> 4) & 1)
    b = (v & 1) * 2 + ((v >> 3) & 1)
    return (r * 85, g * 85, b * 85)
EGA_DEFAULT = [0, 1, 2, 3, 4, 5, 20, 7, 56, 57, 58, 59, 60, 61, 62, 63]
CGA1 = [(0, 0, 0), (0, 170, 0), (170, 0, 0), (170, 85, 0)]   # SCREEN 1, COLOR 0, 2 → palette 0, low intensity (green/red/brown)


class Canvas:
    def __init__(self, w, h, mode):
        self.w, self.h, self.mode = w, h, mode
        self.px = [[0] * w for _ in range(h)]
        self.aspect = 4 / 3 * h / w
        self.gets = {}

    def pset(self, x, y, c):
        x, y = int(round(x)), int(round(y))
        if 0 <= x < self.w and 0 <= y < self.h:
            self.px[y][x] = c

    def line(self, x1, y1, x2, y2, c, box=None):
        x1, y1, x2, y2 = (int(round(v)) for v in (x1, y1, x2, y2))
        if box == 'BF':
            for y in range(min(y1, y2), max(y1, y2) + 1):
                for x in range(min(x1, x2), max(x1, x2) + 1):
                    self.pset(x, y, c)
            return
        if box == 'B':
            for a, b, cc, d in ((x1, y1, x2, y1), (x2, y1, x2, y2), (x2, y2, x1, y2), (x1, y2, x1, y1)):
                self.line(a, b, cc, d, c)
            return
        # QBasic rounds the minor axis *away from the start point* (ceil of the progress) – found by comparing the
        # sun's rays with DOSBox shots (42 → 18 px off; the rest is at the far ends of some rays, still open)
        dx, dy = x2 - x1, y2 - y1
        n = max(abs(dx), abs(dy))
        for i in range(n + 1):
            if abs(dx) >= abs(dy):
                X = x1 + (i if dx >= 0 else -i)
                Y = y1 + (1 if dy >= 0 else -1) * (math.ceil(abs(dy) * i / n - 1e-9) if n else 0)
            else:
                Y = y1 + (i if dy >= 0 else -i)
                X = x1 + (1 if dx >= 0 else -1) * math.ceil(abs(dx) * i / n - 1e-9)
            self.pset(X, Y, c)

    CIRCLE_ALGO = 'bres'
    def circle(self, cx, cy, r, c, start=None, end=None, aspect=None):
        a = self.aspect if aspect is None else aspect
        cx, cy = int(round(cx)), int(round(cy))
        R = int(round(r))
        # Bresenham/midpoint circle of radius R in "circle space", one octant, mirrored to 8
        oct8 = []
        x, y, d = 0, R, 1 - R
        while x <= y:
            oct8.append((x, y))
            if d < 0: d += 2 * x + 3
            else: d += 2 * (x - y) + 5; y -= 1
            x += 1
        pts = set()
        for x, y in oct8:
            for px, py in ((x, y), (y, x)):
                for sx in (1, -1):
                    for sy in (1, -1):
                        pts.add((px * sx, py * sy))
        def scr(px, py):     # aspect: <1 squashes y, >1 squashes x
            return (px, py * a) if a <= 1 else (px / a, py)
        if start is None:
            for px, py in pts:
                X, Y = scr(px, py); self.pset(cx + X, cy + Y, c)
            return
        s, e = abs(start) % (2 * math.pi), abs(end) % (2 * math.pi)
        for px, py in pts:
            X, Y = scr(px, py); t = math.atan2(-Y, X) % (2 * math.pi)
            inside = (s <= t <= e) if s <= e else (t >= s or t <= e)
            if inside:
                X, Y = scr(px, py); self.pset(cx + X, cy + Y, c)

    def paint(self, x, y, c, border=None):
        x, y = int(round(x)), int(round(y))
        b = c if border is None else border
        if not (0 <= x < self.w and 0 <= y < self.h) or self.px[y][x] == b: return
        stack = [(x, y)]
        while stack:
            x, y = stack.pop()
            if not (0 <= x < self.w and 0 <= y < self.h): continue
            v = self.px[y][x]
            if v == b or v == c: continue
            self.px[y][x] = c
            stack += [(x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)]

    def crop(self, x1, y1, x2, y2):
        return [row[x1:x2 + 1] for row in self.px[y1:y2 + 1]]


def put_ega(data):
    """QBasic GET/PUT array (SCREEN 9): word width(px), word height, then per row 4 planes × ceil(w/8) bytes."""
    raw = b''.join((v & 0xFFFFFFFF).to_bytes(4, 'little') for v in data)
    w, h = int.from_bytes(raw[0:2], 'little'), int.from_bytes(raw[2:4], 'little')
    bpr = (w + 7) // 8
    img, p = [], 4
    for _ in range(h):
        planes = [raw[p + k * bpr: p + (k + 1) * bpr] for k in range(4)]
        p += 4 * bpr
        img.append([sum(((planes[k][x // 8] >> (7 - x % 8)) & 1) << k for k in range(4)) for x in range(w)])
    return img

def put_cga(data):
    """SCREEN 1: word width in *bits* (2 per pixel), word height, then rows of ceil(bits/8) bytes."""
    raw = b''.join((v & 0xFFFFFFFF).to_bytes(4, 'little') for v in data)
    wb, h = int.from_bytes(raw[0:2], 'little'), int.from_bytes(raw[2:4], 'little')
    w, bpr = wb // 2, (wb + 7) // 8
    img, p = [], 4
    for _ in range(h):
        row = raw[p:p + bpr]; p += bpr
        img.append([(row[x // 4] >> (6 - 2 * (x % 4))) & 3 for x in range(w)])
    return img


def take_paren(s):
    """'(a, Scl(2)) - (b, c), rest' → ('(a, Scl(2))', ' - (b, c), rest') – paren-aware."""
    s = s.lstrip(); assert s[0] == '(', s
    d = 0
    for i, ch in enumerate(s):
        d += ch == '('; d -= ch == ')'
        if d == 0: return s[:i + 1], s[i + 1:]
    raise ValueError(s)

def parse_two_points(s):
    p1, rest = take_paren(s)
    rest = rest.lstrip(); assert rest[0] == '-', rest
    p2, rest = take_paren(rest[1:])
    return p1, p2, rest.lstrip().lstrip(',')


class Interp:
    """Runs one SUB body line by line. Expressions are translated to Python and eval'd."""
    def __init__(self, src, canvas, mode):
        self.cv, self.mode = canvas, mode
        self.lines = [l.rstrip('\r\n') for l in src.splitlines()]
        self.vars = {'pi': math.pi, 'Mode': mode}

    def Scl(self, n):
        if n != int(n) and self.mode == 1: n = n - 1
        # CINT = round half to even
        return int(round(n / 2 + .1)) if self.mode == 1 else int(round(n))

    def ev(self, e):
        e = e.strip()
        e = re.sub(r'([A-Za-z]\w*)[#!&%$]', r'\1', e)
        e = e.replace('\\', '//')
        e = re.sub(r'\bMOD\b', '%', e); e = re.sub(r'\bAND\b', ' and ', e); e = re.sub(r'\bOR\b', ' or ', e)
        e = re.sub(r'\bNOT\b', ' not ', e)
        e = re.sub(r'(?<![<>=!])=(?!=)', '==', e).replace('<>', '!=')
        env = dict(self.vars); env['Scl'] = self.Scl; env['INT'] = math.floor; env['CINT'] = lambda v: int(round(v))
        env['ATN'] = math.atan; env['SQR'] = math.sqrt; env['ABS'] = abs
        return eval(e, {}, env)

    def sub(self, name):
        start = next(i for i, l in enumerate(self.lines) if re.match(r'\s*SUB\s+' + name + r'\b', l, re.I))
        end = next(i for i in range(start, len(self.lines)) if re.match(r'\s*END SUB', self.lines[i], re.I))
        return [re.sub(r"'.*$", '', l).strip() for l in self.lines[start + 1:end]]

    def run_sub(self, name, **args):
        self.vars.update(args)
        self.block(self.sub(name))

    def args(self, s):
        out, depth, cur = [], 0, ''
        for ch in s:
            if ch == '(' : depth += 1
            if ch == ')' : depth -= 1
            if ch == ',' and depth == 0: out.append(cur); cur = ''
            else: cur += ch
        out.append(cur)
        return [a.strip() for a in out]

    def point(self, s):
        m = re.match(r'\((.*)\)$', s.strip())
        a = self.args(m.group(1))
        return self.ev(a[0]), self.ev(a[1])

    def block(self, body):
        i = 0
        while i < len(body):
            l = body[i]
            if not l or l.upper().startswith(('DIM ', 'REM')): i += 1; continue
            u = l.upper()
            m = re.match(r'FOR\s+(\w+)\s*=\s*(.+?)\s+TO\s+(.+?)(?:\s+STEP\s+(.+))?$', l, re.I)
            if m:
                j, depth = i + 1, 1
                while depth:
                    if re.match(r'FOR\b', body[j], re.I): depth += 1
                    if re.match(r'NEXT\b', body[j], re.I): depth -= 1
                    j += 1
                v, a, b = m.group(1), self.ev(m.group(2)), self.ev(m.group(3))
                st = self.ev(m.group(4)) if m.group(4) else 1
                x = a
                while (x <= b + 1e-9) if st > 0 else (x >= b - 1e-9):
                    self.vars[v] = x
                    self.block(body[i + 1:j - 1])
                    x += st
                i = j; continue
            m = re.match(r'SELECT CASE\s+(.+)$', l, re.I)
            if m:
                val = self.ev(m.group(1)); j = i + 1; cases = []; depth = 1
                while True:
                    if re.match(r'SELECT CASE', body[j], re.I): depth += 1
                    if re.match(r'END SELECT', body[j], re.I):
                        depth -= 1
                        if depth == 0: break
                    if depth == 1 and re.match(r'CASE\b', body[j], re.I): cases.append(j)
                    j += 1
                cases.append(j)
                for k in range(len(cases) - 1):
                    c = body[cases[k]][4:].strip()
                    if c.upper() == 'ELSE' or self.ev(c) == val:
                        self.block(body[cases[k] + 1:cases[k + 1]]); break
                i = j + 1; continue
            m = re.match(r'IF\s+(.+?)\s+THEN\s*(.*)$', l, re.I)
            if m:
                if m.group(2):    # single line IF … THEN … [ELSE …]
                    parts = re.split(r'\s+ELSE\s+', m.group(2), maxsplit=1, flags=re.I)
                    if self.ev(m.group(1)): self.stmt(parts[0])
                    elif len(parts) > 1: self.stmt(parts[1])
                    i += 1; continue
                j, depth, els = i + 1, 1, None
                while True:
                    if re.match(r'IF\b.*THEN\s*$', body[j], re.I): depth += 1
                    if re.match(r'END IF', body[j], re.I):
                        depth -= 1
                        if depth == 0: break
                    if depth == 1 and re.match(r'ELSE\s*$', body[j], re.I): els = j
                    j += 1
                if self.ev(m.group(1)): self.block(body[i + 1:els if els else j])
                elif els: self.block(body[els + 1:j])
                i = j + 1; continue
            for s in re.split(r':(?=(?:[^"]*"[^"]*")*[^"]*$)', l):
                self.stmt(s)
            i += 1

    def stmt(self, s):
        s = s.strip()
        if not s: return
        u = s.upper()
        V = self.vars
        if u.startswith('LINE'):
            p1, p2, rest = parse_two_points(s[4:])
            a = self.args(rest)
            x1, y1 = self.point(p1); x2, y2 = self.point(p2)
            self.cv.line(x1, y1, x2, y2, self.ev(a[0]), a[1].upper() if len(a) > 1 and a[1] else None)
        elif u.startswith('PSET'):
            p1, rest = take_paren(s[4:])
            x, y = self.point(p1); self.cv.pset(x, y, self.ev(rest.lstrip().lstrip(',')))
        elif u.startswith('CIRCLE'):
            p1, rest = take_paren(s[6:])
            x, y = self.point(p1); a = self.args(rest.lstrip().lstrip(','))
            r, c = self.ev(a[0]), self.ev(a[1])
            st = self.ev(a[2]) if len(a) > 2 and a[2] else None
            en = self.ev(a[3]) if len(a) > 3 and a[3] else None
            asp = self.ev(a[4]) if len(a) > 4 and a[4] else None
            if st is not None and en is None: en = 2 * math.pi
            if en is not None and st is None: st = 0
            self.cv.circle(x, y, r, c, st, en, asp)
        elif u.startswith('PAINT'):
            p1, rest = take_paren(s[5:])
            x, y = self.point(p1); a = self.args(rest.lstrip().lstrip(','))
            self.cv.paint(x, y, self.ev(a[0]), self.ev(a[1]) if len(a) > 1 else None)
        elif u.startswith('GET'):
            p1, p2, rest = parse_two_points(s[3:])
            x1, y1 = self.point(p1); x2, y2 = self.point(p2)
            self.cv.gets[rest.strip().rstrip('&')] = (int(x1), int(y1), int(x2), int(y2))
        elif re.match(r'\w+[#!&%]?\s*=', s):
            k, v = s.split('=', 1)
            V[re.sub(r'[#!&%$]$', '', k.strip())] = self.ev(v)
        # everything else (PLAY, LOCATE, PRINT …) is ignored


def banana_data(src, mode):
    lab = 'EGABanana:' if mode == 9 else 'CGABanana:'
    lines = src.splitlines()
    i = next(k for k, l in enumerate(lines) if l.strip() == lab) + 1
    out = []
    while len(out) < 4:
        l = lines[i].strip(); i += 1
        if l.upper().startswith('DATA'):
            out.append([int(v) for v in l[4:].split(',')])
    return dict(zip(['Left', 'Down', 'Up', 'Right'], out))


def main():
    from PIL import Image   # only for the PNG output; the interpreter itself needs no Pillow
    ap = argparse.ArgumentParser()
    ap.add_argument('bas'); ap.add_argument('--mode', type=int, default=9); ap.add_argument('--out', default='sheet.png')
    ap.add_argument('--scale', type=int, default=4)
    o = ap.parse_args()
    src = open(o.bas, encoding='cp437').read().replace('\r', '')
    mode = o.mode
    W, H = (640, 350) if mode == 9 else (320, 200)
    if mode == 9:
        pal = [ega64(v) for v in EGA_DEFAULT]
        for att, v in ((0, 1), (1, 46), (2, 44), (3, 54), (5, 7), (6, 4), (7, 3), (9, 63)): pal[att] = ega64(v)
    else:
        pal = CGA1
    # colour constants straight from the source (CONST OBJECTCOLOR = 1 …)
    consts = {m.group(1): int(m.group(2)) for m in re.finditer(r'^CONST\s+(\w+)\s*=\s*(-?\d+)\s*$', src, re.M)}
    OBJ, SUN, BACK = consts['OBJECTCOLOR'], consts['SUNATTR'], consts['BACKATTR']
    sprites = {}
    for arms, name in ((3, 'gorilla-down'), (2, 'gorilla-left-up'), (1, 'gorilla-right-up')):
        cv = Canvas(W, H, mode); it = Interp(src, cv, mode)
        it.vars.update(OBJECTCOLOR=OBJ, BACKATTR=BACK, SUNATTR=SUN)
        it.run_sub('DrawGorilla', x=100, y=100, arms=arms)
        g = next(iter(cv.gets.values()))
        sprites[name] = cv.crop(*g)
    for mouth, name in ((0, 'sun'), (1, 'sun-shocked')):
        cv = Canvas(W, H, mode); it = Interp(src, cv, mode)
        it.vars.update(OBJECTCOLOR=OBJ, BACKATTR=BACK, SUNATTR=SUN, ScrWidth=W)
        it.run_sub('DoSun', Mouth=mouth)
        x, y = W // 2, it.Scl(25)
        sprites[name] = cv.crop(x - it.Scl(22), y - it.Scl(18), x + it.Scl(22), y + it.Scl(18))
    for k, d in banana_data(src, mode).items():
        sprites['banana-' + k.lower()] = put_ega(d) if mode == 9 else put_cga(d)
    # sheet: one row, 2 px gaps, background attribute 0
    gap = 4
    sw = sum(len(s[0]) for s in sprites.values()) + gap * (len(sprites) + 1)
    sh = max(len(s) for s in sprites.values()) + 2 * gap
    img = Image.new('RGB', (sw, sh), pal[0])
    x = gap
    for name, s in sprites.items():
        for yy, row in enumerate(s):
            for xx, v in enumerate(row):
                img.putpixel((x + xx, gap + yy), pal[v])
        print(f'{name:18} {len(s[0])}x{len(s)} at x={x}')
        x += len(s[0]) + gap
    img = img.resize((sw * o.scale, sh * o.scale), Image.NEAREST)
    img.save(o.out)
    print('->', o.out)


if __name__ == '__main__':
    main()
