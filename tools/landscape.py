#!/usr/bin/env python3
"""Compile the world-locked pigment, bank mask and canopy shadows to flash.
No images or third-party Python packages required. World Y is foreshortened.
"""
from math import sin,cos,pi,sqrt,exp
from pathlib import Path
from random import Random
main=Path(__file__).resolve().parents[1]/'main'
rng=Random(1138)
width,height=800,432
# x, y of each trunk foot, sprite. 8 = windsock, 9 = sapling
grove=[
 (2,76,3),(23,71,5),(54,83,2),(85,57,4),(77,94,3),(47,103,0),(13,125,5),
 (100,59,9),(121,62,3),(152,53,6),(184,49,5),(201,61,4),(219,55,2),(249,81,3),
 (279,67,0),(273,102,5),(310,68,3),(316,91,9),(238,101,8),(343,76,1),(334,84,5),
 (369,42,3),(343,85,7),(457,64,9),(482,52,5),(7,225,9),(16,257,4),(44,247,6),
 (9,273,0),(68,295,3),(91,301,2),(121,312,5),(158,309,2),(192,284,3),(212,281,1),
 (221,248,7),(215,270,4),(318,265,9),(322,301,0),(331,266,5),(363,306,2),(387,293,3),
 (352,239,7),(368,249,9),(412,310,0),(418,333,4),(457,336,1),(471,372,5),
 (451,85,9),(469,87,3),(495,72,1),(514,99,5),(546,90,3),(573,109,1),
 (604,111,5),(618,86,4),(637,126,3),(653,132,0),(685,120,4),(703,136,1),
 (508,110,7),(530,141,10),(570,141,9),(621,153,6),(718,151,3),(675,176,9),
 (694,189,4),(677,221,7),(710,247,1),(732,241,5),(755,229,1),
 (691,282,4),(707,274,9),(728,292,3),(684,315,7),(721,347,2),(699,370,3),
 (669,373,4),(645,359,0),(620,385,3),(606,395,2),(571,362,4),(537,364,2),
 (511,345,5),(474,309,7),(439,282,3),(426,259,2),(407,223,5),(392,213,9),
 (402,143,7),(420,122,1),(440,111,4),(455,126,9),(433,91,5),
]
grove.sort(key=lambda a:a[1])
def rows(f, values, columns=32):
    for start in range(0,len(values),columns):
        print('  '+','.join(map(str,values[start:start+columns]))+',',file=f)
with (main/'sine.inc').open('w') as f:
    rows(f,[round(1024*sin(i*pi/512)) for i in range(1024)],16)
with (main/'plants.inc').open('w') as f:
    for x,y,k in grove: print('    {%d,%d,%d},'%(x,y,k),file=f)
# Several scales of low-frequency noise tie individual shoots into long,
# sunlit strokes, each with an irregular silhouette.
grid=[[rng.uniform(-1,1) for _ in range(502)] for _ in range(252)]
def noise(x,y):
    i,j=int(x),int(y)
    a,b=x-i,y-j
    p,q=grid[j],grid[j+1]
    return (p[i]*(1-a)+p[i+1]*a)*(1-b)+(q[i]*(1-a)+q[i+1]*a)*b
def bed(y):
    center=340-(y-170)*.603+sin(y*.045)*10+sin(y*.083)*3+sin(y*.32)*1.5
    radius=36+4*sin(y*.037)+1.6*sin(y*.235)
    return round(center-radius+noise(24,y/3)*3), round(center+radius+noise(42,y/4)*3)
data=[]
banks=[]
for y in range(height):
    l,r=bed(y)
    banks.append((l,r))
    a=[]
    for x in range(width):
        n=noise(x/42,y/29)
        m=noise((x+y*.49)/14,y/7)
        h=noise(x/3,y/3)
        jitter=rng.randint(-2,2)
        d=min(x-l,r-x)
        if d < -5:
            # Tufts of 3-6 px, low grass on the bank. Values 0..63
            v=28+8*n+5*m+4*h+jitter
            a.append(min(47,max(6,round(v))))
        elif d < 0:
            a.append(64+max(0,min(23,round(7-d*2+5*h+jitter*2))))
        else:
            v=10+min(d,15)*.64+5*n+4*m+4*h+jitter*.45
            a.append(96+min(31,max(0,round(v))))
    data.append(a)
def pebble(cx,cy,rad,moss):
    for j in range(-rad,rad+1):
        for i in range(-rad,rad+1):
            if not (0<=cy+j<height and 0<=cx+i<width):continue
            v=(i*i+1.64*j*j)/rad**2
            if v>1.18:continue
            tone=1 if v>.93 else int(17-8*(i+1.45*j)/rad-6*v+rng.uniform(-2.5,2.5))
            if moss and tone>13 and rng.randrange(4)!=0:tone=24+rng.randrange(8)
            data[cy+j][cx+i]=64+min(31,max(0,tone))
for y in range(height):
    l,r=banks[y]
    if rng.random()<.35:pebble(rng.randrange(l+2,r-1),y,rng.choice([1,2,2,3]),False)
    for side,b in ((-1,l),(1,r)):
        if rng.random()<.79:pebble(b+rng.randint(-5,2)*side,y,rng.randint(1,3),False)
        if rng.random()<.20:pebble(b+rng.randint(-4,3)*side,y,rng.randint(3,6),True)
# Dappled ambient occlusion underneath the crowns
for x,y,k in grove:
    w=[24,25,24,15,16,15,10,9,4,14,22][k]
    for j in range(-w//2,w):
        for i in range(-w,2*w):
            u,v=x+i,y+j
            if not (0<=u<width and 0<=v<height) or data[v][u]>=64:continue
            d=((i-w*.35)**2+2.2*(j-w*.15)**2)**.5/w
            shade=min(1,max(0,1.65-1.34*d+.3*noise(u/6,v/5)))
            data[v][u]=max(2,data[v][u]-round(14*shade))
# Bake the short undergrowth into the indexed grass itself. It receives
# the same cloud/shadow ramp as the ground. Taller blades are still bent
# in real time. Keep all stone and stream indices untouched.
under=[row[:] for row in data]
rng=Random(1047)
for y in range(5,height-2,2):
    for x in range(2,width-3,2):
        if rng.randrange(6)==0: continue
        u=x+rng.randrange(2)
        v=y+rng.randrange(2)
        base=data[v][u]
        if base>=64: continue
        lean=round(1+sin(x/15+y/19)+rng.random()-.5)
        for dx,dy,tint in [(0,0,-2),(lean//2,1,2),(lean,rng.choice((2,3,4)),rng.randrange(5,11))]:
            if data[v-dy][u+dx]<64:
                under[v-dy][u+dx]=max(1,min(63,base+tint))
data=under
with (main/'meadow_map.inc').open('w') as f:
    print('static FAST_DATA const int16_t banks[MAP_H][2]={',file=f)
    for a,b in banks: print('    {%d,%d},'%(a,b),file=f)
    # Row-major inside each 8x8 patch, so a single wind/light sample
    # consumes a contiguous 64 bytes. Encode RGB565 palette byte offsets.
    print('};\n_Alignas(64) static const uint8_t tiles[MAP_H/8][MAP_W/8][64]={',file=f)
    for v in range(0,height,8):
        print(' {',file=f)
        for u in range(0,width,8):
            tile=[data[v+y][u+x]*2 for y in range(8) for x in range(8)]
            assert all(0<=b<256 and b%2==0 for b in tile)
            print('  {'+','.join(map(str,tile))+'},',file=f)
        print(' },',file=f)
    print('};',file=f)
    print('static FAST_DATA const struct Ring rings[1024]={',file=f)
    for i in range(1024):
        r=sqrt(i*8+4)
        # The interior is dark, and a raised golden rim catches the sunlight.
        a=min(1,r/15)*max(0,min(1,(80-r)/29))
        rim=exp(-((r-60)/8)**2)
        light=11*rim-10*min(1,max(0,(57-r)/19))
        print('    {%d,%d,%d},'%(round(1300*a/max(1,r)),round(light),round(8*rim)),file=f)
    print('};',file=f)

for x,y,k in grove:
    assert x<banks[y][0] or x>banks[y][1], (x,y)
