#!/usr/bin/env python3
"""Bake two seamless indexed layers and three sets of light for the arcade flight.

Reuses the cinematic grove's hand-built trees. Run with python3 tools/valley.py.
"""
import math
from pathlib import Path
from random import Random
import grove

W, H = 2048, 256
FORE_W, FORE_H = 1024, 50
rng = Random(2377)
ground = [bytearray(W) for _ in range(H)]
foreground = [bytearray(FORE_W) for _ in range(FORE_H)]
trees = [grove.cherry(i) for i in range(4)] + [grove.pine(i) for i in range(3)]
trees += [grove.rock(0), grove.rock(1), grove.observatory()]

# Ordered material bands: grass, stream, stone, wood, tree art.
grass = ['062833 0c4535 197544 5d9c37 a5ba49 ffe671',
         '12182e 162840 1f4158 21606e 428783 8eafa9',
         '2c1838 533053 794052 985459 c77d57 f7ac71']
water = ['062637 064765 076c8c 1daabb a7f1eb',
         '101125 1a2450 2b4291 4973ba 87c4e7',
         '261e3e 382c5d 52447c 966598 ea9a95']
stone = ['101c2a 2c3741 4c5659 707877 9c9e90',
         '10132d 21253e 323857 525475 827590',
         '2b1936 412640 663d52 956260 b58671']
wood = ['201c2a 513839 956046 c68c5e e4b988',
        '10172c 282643 503957 795976 a48696',
        '281732 54243a 973e45 c26055 ec9e6a']


def palette(stage):
    out = []

    def append(r, g, b):
        r, g, b = (min(255, max(0, round(v))) for v in (r, g, b))
        out.append((r >> 3) << 11 | (g >> 2) << 5 | (b >> 3))

    def ramp(colors, count):
        stops = [bytes.fromhex(c) for c in colors[stage].split()]
        for i in range(count):
            t = i * (len(stops) - 1) / (count - 1)
            k = min(int(t), len(stops)-2)
            append(*(a+(b-a)*(t-k) for a, b in zip(stops[k], stops[k+1])))

    ramp(grass, 32)
    ramp(water, 32)
    ramp(stone, 16)
    ramp(wood, 16)
    # Reserve the brightest colors for gameplay. Keep canopy highlights
    # below the much smaller moving foreground sprites.
    for index, hexcolor in enumerate(grove.PALETTE):
        r, g, b = bytes.fromhex(hexcolor)
        if grove.PINK <= index < grove.PINE:
            r, g, b = r*.95, g*.93+4, b*.97+4
        if stage == 0:
            append(r*.95, g*.95+3, b*.93+6)
        elif stage == 1:
            append(r*.50+2, g*.57+4, b*.65+26+g*.08)
        else:
            append(r*.88+18, g*.64+5, b*.61+24)
    return out


# Periodic lattice noise in world coordinates. Each octave groups the tufts
# at a different scale, including the direction in which the grass is bent.
grain = [[rng.uniform(-1, 1) for _ in range(512)] for _ in range(84)]


def noise(x, y, step):
    i, j = x//step, y//step
    u, v = x % step / step, y % step / step
    a, b = grain[j], grain[j+1]
    i %= W//step
    k = (i+1) % (W//step)
    return (a[i]*(1-u)+a[k]*u)*(1-v) + (b[i]*(1-u)+b[k]*u)*v


def creeks(y):
    s = math.sin
    # Four meanders with different widths and opposite diagonals.
    for n, (cx, slope, rad) in enumerate(((191, -.55, 44), (649, .29, 31),
                                          (1190, -.83, 74), (1740, .48, 39))):
        mid = cx+slope*(y-120)+18*s(y*.026+n*2)+4*s(y*.065-n*3)
        r = rad+6*s(y*.044+n)+1.3*s(y*.24)
        yield round(mid-r), round(mid+r)


banks = [list(creeks(y)) for y in range(H)]


def pebble(cx, cy, radius):
    for v in range(-radius, radius+1):
        y = cy+v
        if y < 0 or y >= H:
            continue
        for u in range(-radius, radius+1):
            d2 = (u*u+v*v*2)/(radius*radius)
            if d2 < 1.2:
                light = 0 if d2 > .89 else round(8-4*(u+v*1.6)/radius+rng.uniform(-1.5, 1.5))
                ground[y][(cx+u) % W] = 64+min(15, max(0, light))


def meadow():
    for y, row in enumerate(ground):
        for x in range(W):
            broad = noise(x, y, 64)
            patch = noise(x+y//2, y, 16)
            tuft = noise(x, y, 4)
            base = 14+6*broad+4*patch+2*tuft
            row[x] = round(base+rng.uniform(-1, 1))
            # Grass clumps: dark roots, a broken, sunlit upper edge.
            if y >= 6 and rng.random() < .22:
                lean = round(2.4*patch+2*broad)
                for dx in range(rng.randint(2, 4)):
                    size = rng.randint(2, 5)
                    for j in range(size):
                        val = round(base-3+8*j/size+dx*.6)
                        ground[y-j][(x+dx+round(j*lean/4)) % W] = max(0, min(31, val))
            if y > 2 and rng.random() < .002:
                row[x] = 26
                ground[y-1][x] = 96+grove.PINK+rng.randrange(6, 10)
                ground[y-2][(x+1) % W] = 30
    for y, row in enumerate(ground):
        for left, right in banks[y]:
            for u in range(left-5, right+5):
                edge = min(u-left, right-u)
                if edge < 0:
                    row[u] = rng.randint(64, 74)
                    continue
                shade = 8+.41*min(edge, 18)+5*noise(u, y, 32)+2*noise(u-y, y, 8)+2*noise(u, y*2, 16)
                shade += rng.uniform(-1, 1)+2*math.sin(y*.19+.03*u)+math.sin(y*.8+.06*u)
                row[u] = 32+min(29, max(0, round(shade)))
    for y in range(H):
        for left, right in banks[y]:
            if rng.random() < .23:
                pebble(rng.randrange(left, right), y, rng.choice([1, 1, 2, 3]))
            for side in (left, right):
                if rng.random() < .83:
                    pebble(side+rng.randint(-5, 4), y, rng.choice([1, 2, 2, 3, 4, 5]))


def bridge(which, y):
    left, right = banks[y][which]
    left -= 18
    right += 18
    for x in range(left, right):
        arch = round(4*math.sin((x-left)*math.pi/(right-left)))
        for j in range(y+7, y+23):
            if 32 <= ground[j][x] < 64:
                ground[j][x] = max(32, ground[j][x]-7)
        for j in range(-10, 13):
            c = 3 if abs(j) > 7 else 8 + (x % 4 == 1)*3 - (x % 4 == 0)*3
            if j in (-9, 4, 12):
                c = 0
            if j in (-10, 5):
                c = 13
            if x % 15 < 3 and not -6 < j < 2:
                c = 1 if x % 15 == 2 else 6
            ground[y+j-arch][x] = 80+c+rng.randrange(2)


def paint(layer, x, y, kind):
    for (dx, dy), color in trees[kind].items():
        if 0 <= y-dy < len(layer):
            layer[y-dy][(x+dx) % len(layer[0])] = color+96


def forest():
    positions = [(405, 65, 9), (1495, 186, 9)]
    for i in range(0, W, 17):
        for y in (rng.randint(28, 93), rng.randint(238, 295)):
            x = i+rng.randint(-10, 10)
            if all(x < l-10 or x > r+10 for l, r in banks[min(H-1, y)]):
                positions.append((x, y, rng.choice([0, 1, 2, 3, 4, 4, 5, 6])))
    for x, y in [(31, 119), (304, 162), (532, 98), (887, 191), (988, 113),
                 (1390, 140), (1610, 98), (1860, 171), (1996, 81)]:
        positions.extend([(x-19, y-6, 7), (x+19, y-5, 4), (x, y, 3), (x+11, y+3, 8)])
    for x, y, kind in positions:
        radius = [25, 26, 26, 12, 18, 17, 17, 9, 9, 20][kind]
        for j in range(-radius//2, radius):
            if 0 <= y+j < H:
                row = ground[y+j]
                for i in range(-radius, radius*2):
                    k = (x+i) % W
                    d = ((i-radius*.35)**2+2.5*(j-radius*.1)**2)/radius**2
                    if d < 1.4 and row[k] < 32:
                        row[k] = max(1, row[k]-round(12-7*d+rng.uniform(-1, 1)))
    for x, y, kind in sorted(positions, key=lambda p: p[1]):
        paint(ground, x, y, kind)
    for x in range(0, FORE_W, 28):
        kind = rng.choice([0, 1, 2, 4, 5, 6])
        y = (48 if kind < 3 else 64) + rng.randrange(30)
        paint(foreground, x, y, kind)


def emit(out, name, rows, typ='uint8_t'):
    print(f'static {typ} {name}[{len(rows)}][{len(rows[0])}]={{', file=out)
    for row in rows:
        print(' {', file=out)
        for x in range(0, len(row), 48):
            print('  '+','.join(map(str, row[x:x+48]))+',', file=out)
        print(' },', file=out)
    print('};', file=out)


if __name__ == '__main__':
    meadow()
    bridge(1, 89)
    bridge(3, 170)
    forest()
    target = Path(__file__).resolve().parents[1]/'main'/'valley.inc'
    temp = target.with_suffix('.inc.tmp')
    with temp.open('w', encoding='ascii') as out:
        print('// Generated by tools/valley.py', file=out)
        emit(out, 'lights', [palette(i) for i in range(3)], 'FAST_DATA const uint16_t')
        # Shear the source once so each perspective scanline is still a
        # contiguous row. A +8 x translation advances y by exactly one texel.
        # 2048 / 8 = 256, so the two wrap phases meet at the join.
        sheared = [bytearray(ground[(v + (x >> 3)) % H][x] for x in range(W))
                   for v in range(H)]
        emit(out, 'field', sheared, 'const uint8_t')
        emit(out, 'nearby', foreground, 'const uint8_t')
    temp.replace(target)
