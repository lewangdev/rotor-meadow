"""Paint the rescue plane's horizontal pixel-art slices; run from any directory.

No model files, libraries or image inputs are required. Coordinates are in
pixels, nose to the right. All drawing is done here, never at firmware startup.
"""
from pathlib import Path
from tempfile import TemporaryDirectory
import subprocess
import os
from math import sqrt, sin, cos, pi

# Dark blue ink, graphite, moss grey, warm ceramic, vermilion, ice glass.
colors = """
090e1c 11172a 1b2332 293244 394354 515b67 717985 929c9f bed0d2 f5ffff
303638 444b49 5c6259 767969 929078 a7ab8e ccd0ac e2e2c6 fff9de fffff6
621835 9e2a27 d4411d f85c20 ff852c ffb640 ffe882
071328 09213a 0f3658 155379 1a7ea4 32b8dc 65e3ee b4ffff
12dba9 7bffdb fd3041 ffb5ac
""".split()
# Code 0 is opaque ink. Empty cells are absent from the drawings.
hull, motor, blade, boss = {}, {}, {}, {}

def put(book, x, y, z, color):
    book[x, y, z] = color

def interp(x, knots):
    for (a, p), (b, q) in zip(knots, knots[1:]):
        if a <= x <= b: return p + (q-p)*(x-a)/(b-a)
    return knots[-1][-1]

def roller(x, y, center, size, k=1):
    # Distance from a rounded-rectangle edge, positive inside.
    u=abs(x-center[0])-size[0]+k
    v=abs(y-center[1])-size[1]+k
    return k-max(0,u,v) if min(u,v)<=0 else k-sqrt(u*u+v*v)

def paint_body():
    # Main swept lifting surface. Cut-outs in the flaps and bright enamel
    # outboard panels define the silhouette even when the aircraft turns.
    for y in range(-46,47):
        a=abs(y)
        rear=round(interp(a,[(0,-27),(12,-25),(29,-14),(45,-8),(46,-7)]))
        front=round(interp(a,[(0,20),(11,19),(22,11),(42,6),(46,6)]))
        for x in range(rear,front+1):
            lip=min(x-rear,front-x)
            roof=18-(a>=24)-(a>=40)-(lip<=2)
            for z in range(12+(a>=23)+(lip==0),roof+1):
                c=[1,2,3,4,5,6,7][z-12]
                if z==roof:
                    c=(13 if x< -4 else 14) if a<23 else 12
                    if a>=18 and x>rear+3 and x<front-2:
                        c=15 if a<=20 else 18 if a<=39 else 14
                        if x<rear+6 or x>=front-4: c=16
                        if x==rear+6 and a%5==0: c=14
                        if x>=front-5 and a>=33: c=13
                    if x==rear+2 or x==front-2: c=11
                    if x==rear+1: c=6
                    if x==front-1: c=15
                    if a in (22,40): c=11
                    if 21<a<=24 and x<-1: c=12
                    if a in (27,28) and -7<=x<=-3: c=14
                    if 26<=a<=29 and x in (-5,-6): c=14
                    if 34<=a<=37 and x<front-2 and x>rear+4: c=22 if a==34 else 24
                    if 16<=a<=19 and -8<=x<=8 and x%4<2: c=11
                    if lip==0: c=3
                put(hull, x,y,z,c)
    # Rear stabilisers cant outward. Sparse steps at the trailing edge are
    # important when the two fins overlap in side profile.
    for side in (-1,1):
        for h in range(22):
            mid=7+h
            aft=-40-(h*17)//21
            fore=-18-(h*30)//21
            for y in range(mid-3,mid+4):
                for x in range(aft,fore+1):
                    d=x-aft
                    c=2 if y<=mid else 3
                    if d<6 or h>=19: c=22 if y<mid else 23
                    if d==5 and 5<h<19: c=21
                    if 3<=h<=5 and d>5: c=15 if y<mid else 18
                    if h==21: c=24 if y<mid else 25
                    if x==fore-1: c=3
                    if d==0 or x==fore: c=1
                    if h<=3: c=4
                    put(hull,x,side*y,13+h,c)
    # Lower landing shoes and two rescue equipment sponsons. A little
    # orange and yellow inset hazard band with graphite retainers.
    for side in (-1,1):
        for x in range(-27,34):
            for y in range(8,25):
                e=roller(x,y,(12,18),(19,5),4)
                if e>=0:
                    for z in range(5+(e<1),14-(e<1)):
                        c=[1,2,2,4,3,2,4,6,6][z-5]
                        if x>14:
                            c=3 if x<=16 else 4
                            if x in (20,21,26,27) and z in (8,9,10,11): c=1
                            if x>=28 or z==13: c=21 if z<9 else 22 if z<12 else 23
                            if z==13 and y in (21,22): c=5
                            if z==13 and 21<=x<=23: c=17 if x>21 else 3
                            if z==13 and (x<=17 or x>=27): c=4
                            if x>=27 and 8<=z<=11: c=2 if y!=21 else 5
                            if x>=29 and y in (16,17,20,21) and z in (9,10): c=25
                        if e<1 and z in (6,12): c=2
                        put(hull,x,side*y,z,c)
                for cx in (-19,22):
                    if (x-cx)**2+(y-11)**2<=10:
                        for z in range(1,10): put(hull,x,side*y,z,5 if y==13 else 2)
                if -24<=x<=28 and abs(y-11)<=2:
                    for z in range(3):
                        dz=max(0,abs(x-1)-22)//2
                        put(hull,x,side*y,z+dz,1 if z<2 else 4)

    # Laminated central shell. Major facet breaks and access covers are
    # drawn in the tiles, including the louvres along the spine.
    for x in range(-44,47):
        width=interp(x,[(-44,4),(-39,7),(-24,11),(-10,15),(8,16),(21,13),(35,11),(43,7),(46,3)])
        top=interp(x,[(-44,15),(-37,18),(-18,21),(1,22),(12,20),(30,17),(41,15),(46,12)])
        low=interp(x,[(-44,10),(-30,6),(12,4),(36,6),(46,8)])
        for y in range(-16,17):
            a=abs(y)
            if a>width: continue
            r=a/width
            roof=round(top-2*r*r-4*r**5)
            base=round(low+3*r**4)
            for z in range(base,roof+1):
                c=1 if z<9 else 2 if z<12 else 4 if z<15 else 11
                if z in (10,11) and x>26: c=7
                if z==roof-1: c=6 if r>.74 else 12
                if z==roof:
                    c=14 if r<.70 else 12 if r<.9 else 5
                    if x<-23: c=18 if a<=3 else 13 if a<=5 else 4
                    if x<-37: c=6 if a<=3 else 3
                    if x in (-36,-35) and a<=4: c=23
                    if -21<=x<=12 and a<10:
                        c=13 if a<=3 else 14
                        if a in (4,10) or x in (-21,10): c=11
                        if a==5 or x==-20: c=15
                        if 6<=a<=9 and -16<=x<=-6:
                            c=[11,5,2][x%3]
                        if -17<=x<=-9 and a<4: c=15 if x%4==0 else 13
                        if -6<=x<=4 and a<=2: c=16
                        if x in (-4,-3) and a<=5: c=16
                    if x>11:
                        c=18 if r<.9 else 15
                        if x<19: c=23 if r<.85 else 22
                    if x>39: c=6
                    if x>42: c=4
                    if (x*1327+y*23)%47==6 and c in (13,14,15): c+=1
                if x<=-42 and 11<=z<=14: c=3 if a in (0,4) or z==14 else 1
                if 13<=x<=18 and z>=12 and r>.88: c=22 if z<16 else 24
                if 20<=x<=34 and 12<=z<=13: c=7
                put(hull,x,y,z,c)

    # Iridescent canopy. Blue glass drops to navy on the sides. A stepped
    # slash of reflected sky and thin gasket survive down to native size.
    for x in range(9,43):
        width=interp(x,[(9,5),(12,9),(24,10),(34,8),(40,6),(42,3)])
        apex=interp(x,[(9,22),(13,25),(18,27),(25,27),(32,24),(38,21),(42,16)])
        for y in range(-10,11):
            a=abs(y)
            if a>width: continue
            r=a/width
            high=round(apex-2*r*r-3*r**4)
            for z in range(15,high+1):
                c=27 if z<=20 else 28
                if z==high and r<.93:
                    c=28 if x>=34 else 29 if r>.60 else 30 if x<29 else 29
                    v=x+round(y*.47)
                    if 13<=v<34 and r<.7 and x<=31: c=40+v-13
                    if r>=.70 and z>=24: c=30
                    if r>.65 and x<16: c=30
                if z==high-1 and r<.83: c=29
                if z<=16: c=2
                if x<=11: c=5 if x==11 else 3
                if x==12 and z==high: c=8
                if x==32 and z==high: c=27
                if x==33 and z==high and a<4: c=30
                put(hull,x,y,z,c)
    # Nose-mounted searchlight and camera in a rounded cradle.
    for x in range(39,56):
        for y in range(-6,7):
            for z in range(4,14):
                d=(x-50)**2+y*y+(z-8)**2
                if d<34 or (x<50 and abs(y)<=3 and 6<=z<=11):
                    c=1 if z<8 else 2 if z<11 else 4
                    if 49<=x<=51 and z>=10: c=6 if abs(y)<3 else 2
                    if z>=13 and 50<=x<=52 and y<=0: c=8
                    if x>=53 and abs(y)<=3 and 6<=z<=10:
                        c=30 if z<8 else 33 if y>1 else 9
                    if x in (45,46) and z>=9: c=35
                    put(hull,x,y,z,c)

def paint_motors():
    # The motor sprites rotate independently around a pivot through the
    # end of each wing. The boss and rotor plane share that transform.
    for z in range(-14,14):
        rad=interp(z,[(-14,3),(-12,6),(-8,7),(5,7),(9,6),(10,4),(13,3)])
        for x in range(-7,8):
            for y in range(-7,8):
                d=sqrt(x*x+y*y)
                if d>rad: continue
                c=1 if z< -10 else 2 if z<5 else 4
                if x>2 and -9<=z<=7: c=3
                if abs(y)<=2 and x>3 and -7<=z<=1: c=4
                if abs(x)<=2 and -6<=z<=4: c=22 if x<0 else 24
                if z in (-10,3,9): c=1
                if -9<=z<=-8: c=3
                if z==8: c=6
                if 5<=z<=7: c=3 if x<0 else 5
                if z==12: c=7
                if z==13: c=3
                if d>rad-1 and x< -3: c=1
                if abs(x)<=1 and 5<=z<=7: c=39
                put(motor,x,y,z,c)
    for x in range(-5,6):
        for y in range(-5,6):
            d=x*x+y*y
            for z in range(12,19):
                if d<=[12,24,24,19,15,10,5][z-12]:
                    c=1 if z<=14 else 4 if z==15 else 6 if z==16 else 8 if z==17 else 9
                    if d>=15: c=2
                    put(boss,x,y,z,c)
    for x in range(3,29):
        off=1 if x>19 else 0
        for y in range(-2,3):
            if x==28 and abs(y)>1: continue
            c=2 if y==2 else 4 if y==-1 else 3
            if x<7: c=6 if y==-1 else 3
            if x>21: c=1 if x<=23 else 23 if x<27 else 25
            if abs(y)==2: c=1 if x<24 else 21
            put(blade,x,y+off,0,1)
            put(blade,x,y+off,1,c)

def skin(tiles, low=-2):
    # Keep a two-pixel rim. The chase camera sees the upper and starboard
    # faces of the hull. The tilting pods need a rim on every face. Close-ups
    # and cinematic poses use separate tables.
    neighbors = [(u,v,w) for u in range(-2,3) for v in range(low,3) for w in range(low,3)]
    return {(x,y,z):ink for (x,y,z),ink in tiles.items()
            if not all((x+u,y+v,z+w) in tiles for u,v,w in neighbors)}

def pack(name, tiles, heading=None, spread=False):
    # A buried pixel which remains covered for any heading is never needed.
    # Keep a rim beneath each slice, enough for roll and foreshortening.
    rows={}
    for (x,y,z),c in sorted(tiles.items(),key=lambda p:p[0][::-1]):
        if heading is not None:
            # Viewers in this octant see just the near rim and top of each
            # layer. Keep a one-pixel guard band for roll and subpixel motion.
            ix,iy=heading
            if all((x+ix+dx,y+iy+dy,z+1) in tiles for dx in (-1,0,1) for dy in (-1,0,1)): continue
        elif spread:
            margin=8 if z%5==4 else 2
            if all((x+dx,y+dy,z+1) in tiles for dx in (-margin,0,margin) for dy in (-margin,0,margin)): continue
        if spread and z%5==4 and (x,y,z+1) in tiles:
            # Graphite ribs are normally hidden underneath the next deck.
            c=5 if (x+y)%11==0 else 2
            if (x+2*y)%23==0: c=30
        rows.setdefault((z,y),[]).append((x,c))
    lines=[]
    count=0
    for (z,y),row in rows.items():
        while row:
            first=row[0][0]
            n=1
            while n<len(row) and row[n][0]==first+n: n+=1
            run=[first,y,z,n]+[c for _,c in row[:n]]
            lines.append('    '+','.join(map(str,run))+',\n')
            count+=n
            row=row[n:]
    print(name,len(tiles),'->',count,'pixels,',len(lines),'runs')
    return 'static const int8_t '+name+'[] = {\n'+''.join(lines)+'};\n'

if __name__=='__main__':
    paint_body()
    paint_motors()
    out='// Generated by tools/airframe.py. Packed horizontal runs (x, y, z, length, indices...).\n'
    out+='static const uint16_t paint[] = {\n'
    for c in colors: out+='    RGB('+','.join(str(v) for v in bytes.fromhex(c))+'),\n'
    out+='};\n'
    out+=pack('shell_open', hull, spread=True)
    out+=pack('pod', motor)
    out+=pack('pod_open', motor, spread=True)
    out+=pack('rotor', blade)
    out+=pack('spinner', boss)
    common=out
    for i in range(8):
        heading=round(sin(i*pi/4)),round(cos(i*pi/4))
        out+=pack('shell'+str(i), hull, heading)
        out+=pack('flat'+str(i), motor, heading)
    out+='static const View views[] = {\n'
    for i in range(8):
        out+='    {shell%d,sizeof(shell%d),flat%d,sizeof(flat%d)},\n'%(i,i,i,i)
    out+='};\n'
    # Remove only pixels guaranteed to be hidden in a given range of views.
    # Use the host compiler so that projection and rounding agree exactly.
    tools=Path(__file__).resolve().parent
    main=tools.parent/'main'
    with TemporaryDirectory() as temp:
        work=Path(temp)
        (work/'airframe.inc').write_text(out)
        (work/'airframe.c').write_text((main/'airframe.c').read_text())
        host=work/'visibility'
        subprocess.run([os.environ.get('HOST_CC','cc'), '-O3','-std=c11','-I',work,'-I',main,
                        tools/'airframe_visibility.c', main/'flight.c','-o',host],check=True)
        # Keep one complete, unpruned hull for any poses added later.
        # Only the host helper needs the eight conservative starting masks.
        out=common+pack('shell',hull)+subprocess.check_output([host], text=True)
    out+=pack('skin_body',skin(hull,0))+pack('skin_motor',skin(motor))
    (main/'airframe.inc').write_text(out)
