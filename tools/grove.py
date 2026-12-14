#!/usr/bin/env python3
"""Draw and pack the meadow's trees and stones. Run with python3 tools/grove.py.

Coordinates start at the base of a tree, with positive Y pointing up the trunk.
Only opaque spans are stored, in native RGB565 for sun and cloud shade.
"""
from math import floor, sqrt
from pathlib import Path
from random import Random

PALETTE = ['000000']


def ramp(colors):
    start = len(PALETTE)
    PALETTE.extend(colors.split())
    return start


INK = ramp('141a2b 202035 292538 38203a')
BARK = ramp('241b30 3b2439 553247 784152 966156 b98069 f3be88')
PINK = ramp('49233f 6e304c 923c5b b84968 d9637c f47e91 ff9fae ffbac9 ffd8da fff0ec fffef1')
PINE = ramp('0b192a 102333 102e38 173c3e 1b4d46 28624e 3c7951 5d9657 82b44c b4d552 e8ed75')
STONE = ramp('171e32 2b2b42 3f3f52 575264 6d6a78 8a8285 a29c94 bbb9a8 eadbb4 fff2d5')
MOSS = ramp('263533 425437 65723b 919e3c aec336 d5df50 f6fa97')


IVORY = ramp('535061 7b7980 9b9893 bdb9ab dbd6bc eee9d3 fff7de fffff3')
BLUE = ramp('121d36 183058 224377 2f639f 4e97cc 8cdceb f0fffb')
ORANGE = ramp('7c2631 c43825 e94d21 ff782c ffac45 ffea96')


def limit(v, bottom, top):
    return max(bottom, min(v, top))


class Canvas(dict):
    def __init__(self, seed):
        super().__init__()
        self.rng = Random(seed)
        self.grain = [self.rng.uniform(-1, 1) for _ in range(64*64)]

    def noise(self, x, y, scale=3):
        """Interpolated noise for clumps of flowers, needles, and moss."""
        i, j = floor(x/scale), floor(y/scale)
        dx, dy = x/scale - i, y/scale - j
        k = 64*j + i
        a, b, c, d = (self.grain[(k+t) % len(self.grain)] for t in (0, 1, 64, 65))
        return (a*(1-dx) + b*dx)*(1-dy) + (c*(1-dx) + d*dx)*dy

    def outline(self):
        # Broken rim on the lit edge. A continuous silhouette on the shaded side.
        for x, y in list(self):
            for dx, dy in ((1, 0), (0, -1), (-1, 0), (0, 1)):
                if dy == 1 and self.rng.random() < .48:
                    continue
                p = (x+dx, y+dy)
                if p not in self and y+dy >= 0:
                    self[p] = INK + (0 if dy < 0 or dx == 1 else 2)

    def grass(self, width):
        """Break up the lower contour where the tree meets the ground."""
        for _ in range(width*2):
            x = self.rng.randrange(-width, width)
            if not x or self.rng.random() < .30:
                continue
            h = self.rng.randrange(1,4)
            for y in range(h):
                self[x+y//2,y] = PINE + 2 + y + self.rng.randrange(2)
            if x < 0:
                self[x+h//2,h] = PINE + self.rng.randrange(5,9)

    def limb(self, x0, y0, x1, y1, size):
        n = max(abs(y1-y0), abs(x1-x0), 1)
        for i in range(n+1):
            x = round(x0+(x1-x0)*i/n)
            y = round(y0+(y1-y0)*i/n)
            w = round(size*(1-.6*i/n))
            for dx in range(w):
                tone = (2 if dx == 0 else 0) + (1 if dx <= w//2 else 0)
                self[x+dx-w//2, y] = BARK + tone + self.rng.randrange(2)

    def blossom(self, cx, cy, rx, ry, tilt, light):
        """A scalloped crown with a few spots where sunlight comes through."""
        seed = self.rng.randrange(100)
        dots = []
        for y in range(cy-ry-4, cy+ry+5):
            for x in range(cx-rx-3, cx+rx+4):
                u = (x-cx)/rx
                v = (y-cy-tilt*u)/ry
                puff = self.noise(x, y+seed, 3.1)
                tuft = self.noise(x-2, y+seed-2, 2)
                r = u*u + v*v - .40*puff - .23*tuft + self.rng.uniform(-.07,.07)
                if r > 1.03:
                    continue
                nz = sqrt(max(1.-r, 0))
                # Steep value transitions give the crown an overhanging lip.
                lightness = -.23*u + .75*v + .48*nz + .35*tuft + .21*puff
                grain = self.rng.uniform(-.86,.86)
                tone = round(3.1 + lightness*5 + light + grain)
                if r > .87 and v < -.18:
                    tone -= 1
                self[x,y] = PINK + limit(tone, 0, 10)
                if lightness > .04 and self.rng.random() < .068:
                    dots.append((x, y, tone))
        for x, y, tone in dots:
            self[x,y] = PINK + limit(tone+3, 5, 10)
            if self.rng.random() < .62 and (x-1,y-1) in self:
                self[x-1,y-1] = PINK + limit(tone+2, 5, 10)

    def spray(self):
        """A few stray petals and glints on flower tips."""
        for (x,y),color in list(self.items()):
            if color < PINK+4:
                continue
            if (x-1,y+1) not in self or (x+1,y+1) not in self:
                if self.rng.random() < .42:
                    self[x+self.rng.choice((-1,1)), y+1] = PINK+self.rng.randrange(7,11)
                if self.rng.random() < .09:
                    self[x, y+2] = PINK+8
            elif self.rng.random() < .09:
                self[x,y] = PINK + 10

    def bough(self, cx, cy, width, height, lean, sun):
        """Conifer sprays taper toward the top and split into small hanging tips."""
        seed = self.rng.randrange(64)
        for y in range(cy-3, cy+height+2):
            v = (y-cy)/height
            for x in range(cx-width-3, cx+width+4):
                u = (x-cx-lean*(1-v))/width
                tuft = self.noise(x, y+seed, 2.3)
                grain = self.rng.uniform(-1, 1)
                edge = 1-abs(u)**1.75 - (v-.2)**2*1.54 - max(0,.25-v)*2.2
                if edge + .37*tuft + .16*grain < .09:
                    continue
                lightness = v + .16 - .43*u + .52*tuft + .19*grain
                tone = round(sun + lightness*3.6 + 1.35)
                if v < .15:
                    tone -= 3
                self[x,y] = PINE + limit(tone, 0, 10)
                if grain > .84 and v > .28:
                    self[x,y] = PINE + limit(tone+2, 3, 10)
                if self.rng.random() < .18 and y > 2:
                    self[x,y-1] = PINE + limit(tone-1, 0, 9)


# (x, y, width radius, height radius, rise, light bias), in painter's order.
CROWNS = [
    [(-14,29,10,9,2,-1), (7,32,12,10,1,-1), (16,29,8,7,1,-1),
     (14,41,9,7,-1,0), (5,43,9,9,2,0), (-5,47,10,8,2,1),
     (-12,39,11,7,2,0), (-18,30,8,6,0,0), (1,36,10,6,3,0),
     (9,26,11,7,3,0), (-8,24,10,8,3,0), (-3,20,8,6,2,-1)],
    [(-15,24,9,8,-2,-1), (3,27,12,8,1,-1), (12,38,9,9,-2,0),
     (-8,39,10,9,2,0), (1,45,11,8,3,1), (3,37,11,8,2,0),
     (-15,33,9,7,2,0), (-7,24,10,6,3,0), (15,29,9,7,-1,0),
     (2,21,10,7,1,-1)],
    [(12,27,11,9,2,-1), (-10,29,10,11,-2,-1), (6,37,12,10,3,-1),
     (-14,40,10,7,1,0), (-6,45,10,8,2,0), (2,49,8,7,1,1),
     (14,41,10,7,3,1), (-2,37,10,8,3,0), (-16,26,10,7,2,0),
     (12,28,11,7,3,0), (1,22,9,8,2,-1), (-7,19,7,5,2,-1)],
    [(-7,16,6,5,-1,-1), (6,18,7,7,1,-1), (0,26,8,6,1,0),
     (-6,21,7,5,2,0), (7,22,6,5,0,0), (0,14,8,5,2,0)],
]


def cherry(kind):
    c = Canvas(835+kind)
    size = 3 if kind == 3 else 5
    h = 8 if kind == 3 else 13
    shift = [-2, 1, 2, -1][kind]
    for x in (-size, size):
        c.limb(x, 0, 0, 4, 2)
    c.limb(0, 0, shift, h, size)
    c.limb(shift, h, -h-1, 2*h, size-1)
    c.limb(shift, h-4, h-1, 2*h, size-2)
    for cluster in CROWNS[kind]:
        c.blossom(*cluster)
    c.spray()
    c.outline()
    c.grass(size+2)
    return c


def pine(kind):
    c = Canvas(402+kind)
    height, width, lean = [(68,17,2), (59,15,-2), (72,16,-1)][kind]
    c.limb(0, 0, 0, height-6, 4)
    for k in range(9):
        f = k/8
        x = round(lean*f)
        y = round(4+(height-13)*f)
        w = round(width*(1-.8*f))
        h = round(14-5*f)
        for j in (-1, 1, 0):
            x0 = x + round(.56*w*j) + c.rng.randrange(-1, 2)
            y0 = y + c.rng.randrange(-2, 2) + (2 if not j else 0)
            shade = (j == -1) - (j == 1) + round(f**5*2) + c.rng.randrange(-1, 1)
            c.bough(x0, y0, round(.49*w)+1, h, j*2, shade)
    c.bough(lean, height-9, 3, 9, 0, [4, 3, 2][kind])
    c.outline()
    for p, index in c.items():
        if PINE+2 <= index <= PINE+6 and c.rng.random() < .028:
            c[p] = PINE + c.rng.randrange(6, 10)
    c.grass(5)
    return c


def rock(kind):
    c = Canvas(917+kind)
    for y in range(17):
        for x in range(-10, 11):
            u, v = x/9, (y-7)/8
            n = c.noise(x,y,3)
            if abs(u+.1*v)**2.5 + abs(v-.1*u)**2.5 > 1.+.19*n:
                continue
            tone = 7 if v > .25+.21*u+.21*n else 5 if u+.15*v < -.28 else 3
            if u > .6-.25*v: tone -= 2
            if v < -.34-abs(u)*.36: tone -= 2
            tone += round(n + c.rng.uniform(-1.2, 1.2))
            if abs(u + .23*v - .23*n) < .07 and v < .46: tone -= 3
            if abs(v - .52 - .11*u + .11*n) < .07: tone -= 2
            c[x,y] = STONE + limit(tone, 0, 9)
            if (v > .73 or v > .04 and abs(u) > .45 or v < -.46) and n > -.16:
                c[x,y] = MOSS + limit(round(2+v*2-u+2*n), 0, 6)
    c.outline()
    return c


def observatory():
    """Low stone building, rotating observatory dome and solar array."""
    c = Canvas(101)

    def box(x0, y0, x1, y1, color):
        for y in range(y0, y1+1):
            for x in range(x0, x1+1):
                c[x,y] = color

    # Slate facade, staggered weathered masonry and a pale roof deck.
    for y in range(1, 25):
        inset = max(0, (y-13)//4)
        for x in range(-20+inset, 11-inset):
            tone = (3 if y < 13 else 7) - (x >= 9)*2
            if y < 13:
                tone -= (y%4 == 0 or (x+3*(y//4))%8 == 0)
            c[x,y] = STONE + limit(tone + c.rng.choice([0,0,0,1,-1]),0,9)
    box(-20,1,11,2,STONE+1)
    box(-20,12,11,12,STONE+2)
    box(-20,13,11,13,IVORY+3)
    box(-19,14,10,14,IVORY+6)
    for x in (-19, 8):
        box(x,2,x+2,12,STONE+2)
        box(x,4,x,13,STONE+6)
        box(x+1,4,x+1,11,STONE+4)

    # Windows, recessed door, porch light and steps.
    for x in (-15,2):
        box(x-1,5,x+5,10,INK)
        box(x,6,x+4,8,BLUE+1)
        box(x,8,x+4,8,BLUE+3)
        box(x+2,6,x+2,8,INK)
        box(x,5,x+4,5,STONE+6)
        c[x,8] = BLUE+5
    box(-9,1,0,11,INK)
    box(-7,2,-2,9,BLUE+1)
    box(-7,7,-2,9,BLUE+2)
    box(-7,9,-4,9,BLUE+4)
    box(-5,2,-5,9,INK)
    c[-3,5] = ORANGE+5
    box(-6,11,-3,11,ORANGE+4)
    box(-5,11,-4,11,ORANGE+5)
    for y in (1,3):
        box(-11+y,y-1,2-y,y-1,STONE+2)
        box(-11+y,y,2-y,y,STONE+5)

    # Dome and circular base. Foreshortened bands run along the equator.
    for u in range(-12,13):
        x = u-5
        rise = round(4*(1-sqrt(1-(u/12)**2)))
        tint = limit(round(2.8-u/7-abs(u)/12),0,4)
        for y in range(16,29):
            col = IVORY+tint
            if y == 16 or y == 26:
                col = STONE+2
            if 19 <= y <= 22 and (u+2)%6 and abs(u)<11:
                col = BLUE + (2 if y == 22 else 0)
            if y == 24:
                col = IVORY+tint+2
            if y >= 27:
                col = ORANGE+tint
            c[x,y+rise] = col
        for y in range(29+rise, 45):
            v = y-32
            d = 12*12-u*u-v*v
            if d < 0:
                continue
            light = -.42*u+.58*v+.55*sqrt(d)
            tone = limit(round(2.65+light*.43+c.rng.uniform(-.48,.48)),0,7)
            col = IVORY+tone
            slit = u+4-round(max(0,v)**2/36)
            if abs(slit)<=3 and y>=31:
                col = INK if abs(slit)==3 or y==31 else BLUE+limit(2-slit,1,4)
                if slit == -2 and y > 35:
                    col = BLUE+5
                if y in (34,40):
                    col = BLUE
            c[x,y] = col

    # Instrument mast and angled two-module solar panel.
    box(10,18,11,38,STONE+2)
    box(10,19,10,38,IVORY+5)
    box(9,38,12,39,ORANGE+1)
    box(10,39,11,40,ORANGE+3)
    box(11,6,17,7,STONE+1)
    box(16,4,17,9,STONE+4)
    for y in range(15):
        for x in range(10):
            tone = BLUE + 1 + (y>6) + ((x+y)%11<3)
            if y%7 == 0 or x in (0,9):
                tone = IVORY+4 if x == 0 or y == 14 else STONE+4
            elif x in (3,6) or y%7 == 4:
                tone = BLUE+4
            c[10+x+y//5,8+y] = tone
    c.outline()
    return c


def emit():
    sprites = [cherry(i) for i in range(3)] + [pine(i) for i in range(3)]
    sprites.extend([rock(0), rock(1), cherry(3), observatory()])
    output = Path(__file__).resolve().parents[1] / 'main' / 'grove_art.inc'
    with output.open('w', encoding='ascii') as out:
        print('// Generated by tools/grove.py', file=out)
        # Pack one or more opaque runs per row. Precompute both native
        # RGB565 variants so the renderer can copy contiguous pixels.
        for i, c in enumerate(sprites):
            h = 1+max(y for x,y in c)
            spans = []
            for y in range(h):
                xs = sorted(x for x,v in c if v == y)
                for x in xs:
                    if (x-1,y) not in c:
                        spans.append((x,y,[]))
                    spans[-1][2].append(c[x,y])
            print(f'static const uint16_t art{i}[2][{2+sum(2+len(row) for x,y,row in spans)}] = {{', file=out)
            for shade in (False, True):
                colors = []
                for color in PALETTE:
                    r,g,b = bytes.fromhex(color)
                    if shade:
                        r, g, b = round(r*.68), round(g*.71), min(255, round(b*.86+9))
                    colors.append(f'0x{(r>>3)<<11 | (g>>2)<<5 | b>>3:04x}')
                print(f'    {{ {h}, {len(spans)},', file=out)
                for x,y,row in spans:
                    assert 0 <= x+64 < 256 and y < 256
                    print(f'        0x{y:02x}{x+64:02x},{len(row)},' +
                          ','.join(colors[v] for v in row) + ',', file=out)
                print('    },', file=out)
            print('};', file=out)
        print('static const uint16_t *const sprites[][2] = {', file=out)
        for i in range(len(sprites)):
            if i == 8:
                print('    {0, 0},', file=out)
            print(f'    {{art{i}[0], art{i}[1]}},', file=out)
        print('};', file=out)


if __name__ == '__main__':
    emit()
