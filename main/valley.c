// The ground is a perspective projection onto a sheared 2D surface. Its
// palette indices also act as material IDs for the grass and water effects.
#include "scene.h"
#include "valley.h"
#include "valley.inc"

#define COUNT(a) ((int)(sizeof(a)/sizeof((a)[0])))
enum { WIDTH=COUNT(field[0]), FORE=COUNT(nearby[0]), TOP=H-COUNT(nearby), COLORS=COUNT(lights[0]) };
_Static_assert(COUNT(field)==256 && WIDTH==2048, "invalid terrain shear");
_Static_assert(!(FORE & (FORE-1)), "foreground must tile");

typedef struct { int v, start, step; } Row;
static inline int pixel(const Row *r, int x) {
    return field[r->v][((r->start+x*r->step)>>10)&2047];
}
static inline uint16_t half(uint16_t c) { return (c>>1)&0x7bef; }

// A single fixed-point division per scan line. The expansion toward the
// viewer is continuous across the world seam. The stored diagonal shear
// supplies the slower vertical component of the aircraft's travel.
static inline Row project(int y,int offset,int track,int slope) {
    int z=y-120-track;
    int step=1048576/(1024+2*z);
    int v=142+((z*step*3)>>12)-(offset>>13);
    int drift=z*(slope+145)/288;
    return (Row){v&255,offset+(160+drift)*1024-160*step,step};
}
static inline void scan(const Row *r,int y,const uint16_t *sun,const uint16_t *shade,
                        const uint16_t *haze,int distance,int t) {
    int u=r->start;
    const uint8_t *src=field[r->v];
    uint16_t *dst=fb[y];
    int puff=wave(y*5+t/9)/6+wave(y*13-t/8)/20;
    int phase=(u>>9)+puff+t/9;
    for (int i=0;i<W;i+=8) {
        const uint16_t *pal=wave(phase)>505?shade:sun;
        if (distance<68 && wave(phase+2*y)+wave(phase*2+300)/2>(distance-44)*64)
            pal=haze;
        phase+=r->step>>6;
        // A linear run in flash, even as the ground recedes.
        for (int k=0;k<8;k+=4) {
            dst[k+0]=pal[src[(u>>10)&2047]]; u+=r->step;
            dst[k+1]=pal[src[(u>>10)&2047]]; u+=r->step;
            dst[k+2]=pal[src[(u>>10)&2047]]; u+=r->step;
            dst[k+3]=pal[src[(u>>10)&2047]]; u+=r->step;
        }
        dst+=8;
    }
}
static inline void breeze(const Row *r,int y,int t,const uint16_t *pal) {
    // Follow the projected terrain grid instead of attaching the glints
    // to the display. Vary the spacing and length with depth.
    if (y<8 || y%3) return;
    int step=clampi(16000/r->step,8,23);
    int start=(-(r->start/r->step))%step;
    for (int j=start+step;j<W-8;j+=step) {
        int u=(r->start+j*r->step)>>10;
        unsigned seed=(unsigned)((u&~15)+r->v*7919)*0x9e3779b1u;
        int x=j+(int)(seed>>30);
        int c=pixel(r,x);
        if (c<32) {
            int wind=wave((u&~15)*6 + y*9 - t/3);
            if (wind<260) continue;
            fb[y][x]=pal[clampi(c+4,0,31)];
            fb[y-1][x+1]=pal[clampi(c+wind/107,0,31)];
        } else if (c<64 && wave((int)(seed>>10)+t*2)>784) {
            fb[y][x]=pal[62];
            if (pixel(r,x+1)/32==1) fb[y][x+1]=pal[57];
        }
    }
}

typedef struct { int x,y,ix,iy; } Wash;
static void swirl(const Row *row,int y,const Wash *w,int t,int twist,int wind,const uint16_t *pal) {
    int dy=((y-w->y)*w->iy)>>10;
    if (dy < -58 || dy>58) return;
    int edge=(58*1024)/w->ix;
    int start=clampi(w->x-edge,0,W);
    int end=clampi(w->x+edge+1,0,W);
    int phase=t*twist;
    for (int x=start+((y^start)&1);x<end;x+=2) {
        int dx=((x-w->x)*w->ix)>>10;
        int d=dx*dx+dy*dy;
        if (d>=58*58) continue;
        int c=pixel(row,x);
        if (c>=64) continue;
        if (c>=32) {
            // Advect the crests, injecting small wavelets at the perimeter.
            int ripple=(d+wave(y*27+t/2)/16-t*2)&511;
            if (ripple<(wind>>2)) {
                fb[y][x]=pal[63];
                if (x+1<W && pixel(row,x+1)/32==1) fb[y][x+1]=pal[59];
            } else if (ripple<wind/2) fb[y][x]=pal[52];
        } else {
            int a=(phase>>1)+(d>>2);
            int cross=(dx*wave(a)+dy*wave(a+256))>>10;
            int light=clampi(13-(cross<0?-cross:cross),0,13);
            int base=d<440?-7:d<2048?3:0;
            int value=clampi(c+((base+light)*wind>>8),0,31);
            fb[y][x]=pal[value];
            int lean=(dx-2*twist*dy)>>6;
            int x1=x+lean;
            if (y>=1 && (unsigned)x1<W && pixel(row,x1)<32)
                fb[y-1][x1]=pal[clampi(value+3,0,31)];
        }
    }
}
// Cast the wing, tail, pods and fuselage onto the grass from the same
// rotating basis as the aircraft. The shadow moves away as lift increases.
static void shade_plane(const ValleyView *v,int cs,int sn) {
    int cx=v->x+v->lift/3,cy=v->y+v->lift+3;
    // Screen-space row bounds let us darken each pixel once, even at
    // grazing angles when half a dozen wing samples hit a single pixel.
    // The three silhouettes are separate to keep the gap under the tail.
    for (int part=0;part<3;++part) {
        int reach=part==0?55:part==1?12:21;
        int8_t lo[151],hi[151];
        for(int i=0;i<151;++i) { lo[i]=99; hi[i]=-99; }
        for (int side=-reach;side<=reach;++side) {
            int k=side<0?-side:side;
            int r=part==0?(k>42?11:9-k/8):part==1?40-k*k/5:4;
            int mid=part==0?(k>42?0:-k/6):part==1?5:-41;
            int x0=mid*cs-side*sn, y0=mid*sn+side*cs;
            for (int i=-r;i<=r;++i) {
                int u=(x0+i*cs)>>10;
                int w=75+(((y0+i*sn)*3/5)>>10);
                if (lo[w]>u) lo[w]=u;
                if (hi[w]<u) hi[w]=u;
            }
        }
        for (int w=0;w<151;++w) {
            int y=cy+w-75;
            if ((unsigned)y>=H) continue;
            for (int x=cx+lo[w];x<=cx+hi[w];++x) {
                if ((unsigned)x>=W) continue;
                fb[y][x]=half(fb[y][x])+RGB(0,4,8);
            }
        }
    }
}
static void foliage(int stage,int ms,int track,const uint16_t *pal) {
    int front=(ms*(135+stage*9)/1000+stage*347)&(FORE-1);
    int top=TOP+track/2;
    for (int y=top;y<H && y<top+COUNT(nearby);++y) {
        for (int x=0;x<W;++x) {
            int index=nearby[y-top][(x+front)&(FORE-1)];
            if (index) fb[y][x]=pal[index];
        }
    }
    for (int i=0;i<56;++i) {
        int t=ms*(2+i%4)/3+i*91;
        int x=((i*101-t/7+wave(t+i*37)/190)&511);
        int y=((i*59+t/31+wave(t/2)/67+track)&255);
        if (x<W-3 && y<H-2) {
            fb[y][x]=pal[114];
            fb[y][x+1]=pal[116];
            if (wave(t*2)>0) fb[y+1][x+1]=pal[118];
            if (!(i%5)) fb[y+1][x+2]=pal[115];
        }
    }
}

static void FAST_CODE render(int stage,int ms,const ValleyView *view,int border) {
    stage=clampi(stage,0,2);
    const uint16_t *pal=lights[stage];
    const int scale=clampi(view->scale,512,1152);
    const int track=clampi(view->track,-24,24);
    const int cs=(wave(view->yaw+256)*scale)>>10, sn=(wave(view->yaw)*scale)>>10;
    Wash pair[2];
    for (int i=0;i<2;++i) {
        int side=i?49:-49;
        pair[i]=(Wash){view->x+((cs*5-sn*side)>>10),
                       view->y+view->lift+((sn*5+cs*side)*3/5>>10),
                       1048576/scale,1747626/scale};
    }
    // Two 336-byte tables on the stack, one each for cloud shade and distant haze.
    uint16_t shade[COLORS],haze[COLORS];
    const uint16_t fog=stage==0?RGB(16,36,44):stage==1?RGB(12,16,36):RGB(40,16,27);
    for (int i=0;i<COLORS;++i) {
        uint16_t muted=half(pal[i])+half(half(pal[i]));
        shade[i]=muted+RGB(0,4,12);
        haze[i]=muted+fog;
    }
    int offset=(ms*(87+stage*9)+stage*453*1024)&((WIDTH<<10)-1);
    for (int y=0;y<H;++y) {
        if (scene_sync && y%12==0) scene_sync(y+12);
        // During combat, two opaque HUD strips replace these rows after
        // effects are drawn. Keep the ownership checks at each half-strip.
        if (y<border || y>=H-border) continue;
        Row row=project(y,offset,track,view->slope);
        scan(&row,y,pal,shade,haze,y-track,ms);
        breeze(&row,y,ms,pal);
        if (view->wind) {
            swirl(&row,y,pair,ms,-1,view->wind,pal);
            swirl(&row,y,pair+1,ms,1,view->wind,pal);
        }
    }
    if (view->x>=-100 && view->x<W+100) shade_plane(view,cs,sn);
    foliage(stage,ms,track,pal);
}

void valley_flight(int stage,int ms,const ValleyView *view) {
    render(stage,ms,view,24);
}

void valley_draw(int stage,int ms,int px,int py) {
    (void)px; (void)py;
    const ValleyView view={.x=-200,.scale=800,.slope=-145};
    render(stage,ms,&view,0);
}
