"""Bake jointed voxel flyers into indexed spans for the inclined battle view.

Only the opaque scanlines ship. Runtime bank and wing phase select a projection,
and perspective scaling is shared with the rest of the camera. Standard library.
"""
from math import cos, sin, sqrt, pi
from pathlib import Path

# Dark ink, shaded steel, lacquer, gold, two violet surfaces and hot lenses.
ink, steel, red, amber, purple, plum, fire, ice = range(8)
colors = [
    '090e21 091027 10142c 11182e 151e33 243149 30405a 486083',
    '0d1224 15203a 203051 35496a 536892 889cc2 bfd2e4 f6fcff',
    '410f29 651431 921532 c91b34 ed3433 ff5440 ff9254 ffe5b4',
    '762035 a7361a dd5015 ec711b ff9423 ffbd39 ffea79 fffcdc',
    '271344 351868 552299 7038c8 9856ed ba87ff e1bbff fff0ff',
    '480d39 731762 952380 c8279c e342b8 ff74ce ffaedc ffeef8',
    'fa3138 ff5715 ff7b0e ffae21 fff635 fff7a4 fffff0 ffffff',
    '843aad 9448df af68ee e691ff f8abff ffe1ff fef6ff ffffff'
]
palette = [bytes.fromhex(c) for ramp in colors for c in ramp.split()]


def column(x, y, z, bottom, coat, rim=None):
    lo, hi = round(bottom), round(z)
    for h in range(lo, hi+1):
        voxels[x, y, h] = coat if h == hi or rim is None else rim


def ell(x, y, z, a, b, h, coat, rim=None):
    for u in range(round(x-a), round(x+a)+1):
        for v in range(round(y-b), round(y+b)+1):
            r = ((u-x)/a)**2+((v-y)/b)**2
            if r > 1.001:
                continue
            dz = h*sqrt(max(0, 1-r))
            column(u, v, z+dz, z-dz, coat, rim if r > .8 else None)


def wing(side, rows, coat, bevel, start=0, lift=0):
    # Sections measured along the span give the leading/trailing edges plus
    # root height and camber. Sweep and dihedral are separate per actuator.
    for a, b in zip(rows, rows[1:]):
        for j in range(a[0], b[0]+1):
            t = (j-a[0])/(b[0]-a[0])
            left, right, z, h = (p+(q-p)*t for p, q in zip(a[1:], b[1:]))
            z += (j-start)*lift
            l, r = round(left), round(right)
            for x in range(l, r+1):
                u = (x-l)/max(1, r-l)
                cap = 1-abs(u-.32)*1.42
                c = bevel if x == l or (x == l+1 and r-l > 8) else coat
                column(x, j*side, z+h*cap, z-1, c, ink)


def vent(x,y,z,r,hue=fire):
    # Hot glass in a stepped iron socket.
    ell(x,y,z,r+1,r+1,r*.5,ink)
    ell(x,y,z+1,r,r,r*.54,hue)
    ell(x-1,y,z+1+r*.4,r*.5,r*.5,r*.38,fire)


def jet(x,y,z,hue):
    length = 8+phase%4
    for i in range(length):
        radius = 1 if length-i>2 else 0
        for j in range(-radius,radius+1):
            voxels[x+i,y+j,z] = hue if j==0 and i<length-1 else red if hue==fire else plum


def lamp(x,y,z,r):
    # Gimbal points the lens towards the pilot, not straight at the sky.
    ell(x,y,z,r+1,r+1,r+1,ink)
    ell(x-1,y+1,z+1,r,r,r,fire)


def scout():
    for s in (-1,1):
        wing(s, [(2,-3,4,0,2),(7,1,7,1,1),(12,7,9,1,1)], red, amber, 2, motion*.18)
    jet(5,0,0,fire)
    ell(0,0,0,7,5,6,red)
    ell(-4,0,1,4,4,4,steel)
    lamp(-6,1,1,2)
    ell(1,0,4,4,3,2,red)
    ell(2,0,6,1,1,1,amber)


def wasp():
    for s in (-1,1):
        wing(s, [(2,-4,2,1,2),(9,0,7,3,2),(15,8,10,4,1)], purple, plum, 2, motion*.35)
        wing(s, [(3,2,6,0,1),(12,8,10,1,1)], plum, purple, 2, -motion*.28)
    jet(6,0,0,ice)
    ell(-1,0,0,9,5,4,plum)
    ell(1,0,2,6,4,3,purple)
    lamp(-6,1,1,2)
    ell(3,0,5,2,1,1,ice)


def beetle():
    jet(11,0,0,fire)
    ell(1,0,0,11,12,8,steel)
    for i in (6,1,-4):
        ell(i,0,0,5,12,9,ink)
        ell(i-1,0,1,4,12,9,amber)
        for s in (-1,1):
            ell(i-1,s*11,3,2,2,3,red)
    ell(-9,0,0,4,8,7,steel)
    lamp(-10,1,1,3)
    ell(4,0,10,1,3,1,fire)


def solar():
    ell(7,0,-3,18,20,9,steel)
    for s in (-1,1):
        jet(21,s*8,1,fire)
        for x in (18,12,6):
            wing(s,[(0,x-8,x+4,1,6),(12,x-7,x+5,0,5),
                    (20,x-12,x-4,-1,2)],amber,steel)
        # Sunbird's paired claws open and close around the flywheel.
        shift=round(4*motion)
        wing(s,[(13,-3,14,1,4),(22,-10,10,3,5),(30,-18+shift,2,4,3),
                (35,-23+shift,-8+shift,2,1)],red,amber,13,motion*.14)
        wing(s,[(16,-29+shift,-28+shift,1,1),(24,-26+shift,-20+shift,4,3),
                (29,-21+shift,-9+shift,4,4),(33,-17+shift,-4+shift,4,2)],amber,red,13,motion*.14)
        ell(4,s*22,6,7,7,5,steel)
        vent(4,s*22,10,3)
    for r,z,c in [(19,0,ink),(18,3,steel),(16,5,ink),(14,6,amber),(13,6,steel),
                  (10,7,ink),(9,8,red),(7,9,amber)]:
        ell(-6,0,z,r,r,3,c)
    for i in range(10):
        a=2*pi*(i+phase/8)/10
        ell(round(-6+13*cos(a)),round(13*sin(a)),9,1.7,1.7,1,fire)
    lamp(-7,1,10,5)


def moth():
    ell(4,0,-1,18,10,6,steel)
    jet(25,0,-1,ice)
    for s in (-1,1):
        wing(s,[(2,-6,11,-3,3),(14,1,15,-2,3),(28,17,23,-5,1)],purple,plum,2,-motion*.20)
        wing(s,[(4,-14,3,1,3),(20,-11,16,4,4),(30,2,17,6,3),(38,19,23,8,1)],
             purple,plum,4,motion*.29)
        wing(s,[(15,-6,-3,7,2),(26,0,11,10,3),(36,16,18,11,1)],plum,purple,4,motion*.29)
        y=26*s
        z=round(10+22*motion*.29)
        ell(4,y,z,5,6,3,ink)
        ell(4,y,z+2,4,5,2,ice)
        ell(4,y,z+4,2,3,1,purple)
        wing(s,[(0,-26,-19,0,1),(14,-25,-23,4,1),(19,-29,-28,5,1)],plum,plum)
        ell(-28,19*s,6,2,2,2,ice)
        for x in (18,11,4):
            wing(s,[(0,x-9,x+7,1,6),(10,x-9,x,1,4),(16,x-6,x-5,0,1)],purple,plum)
    ell(-8,0,1,14,11,8,plum)
    ell(-13,0,3,11,10,8,steel)
    lamp(-17,2,6,5)
    ell(-4,0,7,6,7,6,purple)
    ell(-5,0,13,4,2,1,ice)


def emperor():
    ell(3,0,-2,19,14,8,steel)
    for s in (-1,1):
        jet(23,7*s,3,fire)
        wing(s,[(0,3,20,-4,5),(13,9,23,-2,4),(31,21,27,8,1)],red,amber)
        wing(s,[(4,-15,9,0,4),(19,-8,18,2,5),(35,15,25,4,2),(37,23,25,5,1)],
             red,steel,4,motion*.15)
        wing(s,[(8,-17,-10,6,2),(18,-9,3,9,3),(34,12,20,9,2)],
             amber,red,4,motion*.15)
        wing(s,[(12,-3,6,8,2),(21,6,12,9,3),(30,16,19,10,2)],
             red,amber,4,motion*.15)
        ell(11,13*s,3,12,4,4,steel)
        ell(11,13*s,5,11,3,3,amber)
    for x in (15,8,1):
        ell(x,0,0,9,11,10,ink)
        ell(x-1,0,1,9,11,10,red)
        ell(x-2,0,10,2,5,1,steel)
        ell(x-2,0,11,1,3,1,fire)
    ell(-11,0,1,16,13,10,red)
    ell(-18,0,3,10,11,8,steel)
    ell(-21,0,6,7,9,5,amber)
    ell(-23,0,7,5,8,5,ink)
    ell(-26,2,6,3,9,3,fire)
    for s in (-1,1):
        wing(s,[(0,-16,3,9,5),(9,-20,1,7,4),(15,-15,-8,4,2)],red,amber)
        wing(s,[(3,-19,-12,10,4),(10,-15,-6,13,2),(18,-4,0,16,1)],amber,red)


def smooth(image,x,y,z):
    # Estimate slopes over more than one voxel. Reject other depth layers
    # to retain sharp panel edges at overlaps.
    total,n=z*2,2
    for i,j in ((-1,0),(1,0),(0,1),(0,-1),(-1,-1),(1,-1),(1,1),(-1,1)):
        depth=image.get((x+i,y+j),(z,-1))[0]
        if abs(depth-z)<2.75:
            total+=depth
            n+=1
    return total/n


def project(bank):
    # Camera at 37 degrees above the deck, heading 16 degrees off screen X.
    angle = .30 - bank*.095
    a,b=cos(angle),sin(angle)
    roll=bank*.15
    c,d=cos(roll),sin(roll)
    image={}
    # Exposed faces of the voxel volume cast into a shared depth buffer.
    for (x,y,z),mat in voxels.items():
        if all((x+i,y+j,z+k) in voxels for i,j,k in ((0,0,1),(0,1,0),(-1,0,0))):
            continue
        v=y*c-z*d
        h=y*d+z*c
        u=x*a+v*b
        t=v*a-x*b
        key=round(u),round(.6*t-.8*h)
        depth=.8*t+.6*h
        if key not in image or depth>image[key][0]:
            image[key]=depth,mat
    # Reconstruct normals from the visible relief and quantize the key light.
    depth={k:smooth(image,*k,p[0]) for k,p in image.items()}
    pixels={}
    for (x,y),(_d,mat) in image.items():
        z=depth[x,y]
        adj=[depth.get((x+i,y+j),z-3) for i,j in ((1,0),(-1,0),(0,1),(0,-1))]
        a,b,c,d=(min(2,max(-2,t-z)) for t in adj)
        nx=(a-b)/2
        ny=(c-d)/2
        diffuse=(.44+.49*nx+.75*ny)/sqrt(1+nx*nx+ny*ny)
        light=round(2+4*diffuse)
        if diffuse>.93: light=7
        if max(adj)>z+2.5: light-=2
        if mat>=fire: light=3+max(0,round(4*diffuse))
        pixels[x,y]=mat*8+min(7,max(0,light))
    # Preserve separate material ramps while removing isolated highlights
    # caused by rounding a rotating volume to the integer lattice.
    raw=pixels.copy()
    for (x,y),c in raw.items():
        base=c//8
        if base==ink:
            continue
        lights=[a for a in (raw.get((x+i,y+j),-1) for i,j in
                    ((0,0),(-1,0),(1,0),(0,-1),(0,1))) if a//8==base]
        smooth_c=round((sum(lights)+c)/(1+len(lights)))
        pixels[x,y]=max(c-1,smooth_c)
    # Keep ink at the silhouette, seal pinholes before outlining.
    for x,y in list(pixels):
        for i,j in ((-1,0),(1,0),(0,-1),(0,1)):
            pt=x+i,y+j
            if pt not in image:
                ns=[pixels[k] for k in ((pt[0],pt[1]-1),(pt[0],pt[1]+1),(pt[0]+1,pt[1]),(pt[0]-1,pt[1])) if k in image]
                pixels[pt]=ns[0] if len(ns)>2 else 0
    return pixels


def encode(pixels):
    x0=min(x for x,y in pixels)
    x1=max(x for x,y in pixels)
    y0=min(y for x,y in pixels)
    y1=max(y for x,y in pixels)
    # Row descriptors are read once for each output row. Holes are transparent.
    data=[]
    for y in range(y0,y1+1):
        xx=[x for x in range(x0,x1+1) if (x,y) in pixels]
        l,r=min(xx),max(xx)
        data.extend([l+64,r-l+1])
        data.extend(pixels.get((x,y),255) for x in range(l,r+1))
    return [y0+64,y1-y0+1]+data


def emit(f,name,values,ctype="uint8_t"):
    f.write(f'static const {ctype} {name}[] = {{\n')
    for i in range(0,len(values),24):
        f.write('    '+','.join(map(str,values[i:i+24]))+',\n')
    f.write('};\n')


def packed(r,g,b):
    return hex((r>>3)<<11 | (g>>2)<<5 | b>>3)


if __name__=='__main__':
    atlas=[]
    index=[]
    for model in (scout,wasp,beetle,solar,moth,emperor):
        for phase in range(8):
            motion=sin(phase*pi/4)
            voxels={}
            model()
            for bank in (-1,0,1):
                index.append(len(atlas))
                atlas.extend(encode(project(bank)))
        print(model.__name__,len(atlas))
    with (Path(__file__).resolve().parents[1]/'main/sprites.inc').open('w') as out:
        out.write('// Generated by tools/sprites.py\n')
        emit(out,'paint',[packed(*c) for c in palette],'uint16_t')
        emit(out,'lit',[packed(*[(v+255)//2 for v in c]) if n else packed(*c) for n,c in enumerate(palette)],'uint16_t')
        emit(out,'offsets',index,'uint32_t')
        emit(out,'atlas',atlas)
