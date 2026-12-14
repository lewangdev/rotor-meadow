#include <stdlib.h>
#include "scene.h"

enum { MAP_W=800, MAP_H=432 };
struct Ring { uint8_t slope; int8_t light, rim; };
#include "meadow_map.inc"

#include "brushes.inc"
static inline unsigned hash(unsigned x,unsigned y) {
    unsigned h=0x3779b9u*x+0xdaa66du*y;
    h=(h^(h>>11))*0x9e3779b1u;
    return h^(h>>16);
}
int stream_dist(int x,int y) {
    if ((unsigned)y>=MAP_H) return -MAP_W;
    int a=x-banks[y][0],b=banks[y][1]-x;
    return a<b?a:b;
}
// Advect two broad fronts per loop. Both phases wrap without a discontinuity.
int cloud(int x,int y,int ms) {
    int phi=ms*1024/LOOP_MS;
    int n=wave(x*3+y*5-phi*2)+wave(y*8-x+phi)+wave(x*7+y*9-phi*3)/3;
    return n>1250?2:n>850?1:0;
}
typedef struct {int dx,dy,light,rim,flat,shadow;} Field;

// A pair of counter-rotating sinks sampled on a lattice locked to the
// terrain. Air, pollen, wind and the creek use identical hub coordinates.
typedef struct {
    int breeze,cloud,shadow_x,shadow_y,cosine,sine;
    int hub_dy[2],rotor,shadow,pulse,pulse_x,pulse_yy,age,radius;
} Weather;

// Pull row and frame invariants out of the 4x4 lattice. Even when there
// is wind, the two disks only disturb ~1/4 of the meadow.
static inline Field sample(const Shot *s,const Weather *w,int u,int v,int x) {
    int breeze=wave(u*10+v*6-w->breeze);
    int phase=w->cloud;
    int n=wave(u*3+v*5-phase*2)+wave(v*8-u+phase)+wave(u*7+v*9-phase*3)/3;
    int cover=n>1250?2:n>850?1:0;
    Field f={.dx=1+(breeze>>9),.dy=-4,.light=(breeze>>9)-cover*4};
    if (!w->pulse && !w->shadow && !w->rotor) return f;
    int pull=0,push=0;
    // A passing ray releases a gust of petals over the eastern glade.
    // Compress the warm highlights before quantizing to the gold ramp.
    if(w->pulse){
        int age=w->age;
        int dx=u-w->pulse_x,dy=w->pulse_yy;
        int radius=w->radius;
        int err=abs(dx*dx+dy*dy-radius*radius);
        int m=(56*radius+1200-err)*(1750-age)/18000;
        if(m>0){
            static const uint8_t bayer[4][4]={{0,8,2,10},{12,4,14,6},{3,11,1,9},{15,7,13,5}};
            int glow=12*m*16/(128+87*m/128);
            f.light+=(glow+bayer[(v>>2)&3][(u>>2)&3])>>4;
            f.dx+=dx*clampi(m,0,128)/3000;
            f.dy+=dy*clampi(m,0,128)/5000;
        }
    }
    if(w->rotor) for (int i=0;i<2;++i){
        int dx=x-s->hubx[i],dy=w->hub_dy[i];
        int dd=dx*dx+dy*dy;
        if(dd>=8192) continue;
        const struct Ring *r=rings+(dd>>3);
        int a=r->slope*s->wash;
        int twist=i?1:-1;
        // A moving spiral highlight, computed from two projections of
        // the local radius (no atan2). The vortices spin in opposite senses.
        int theta=s->time*twist/2 + (dd>>3);
        int cross=(dx*wave(theta)+dy*wave(theta+256))>>10;
        if(abs(cross)<8) {
            int streak=((8-abs(cross))*s->wash)>>8;
            f.light+=streak;
            f.rim+=streak*192;
        }
        // Radial and tangential motion, projected back to screen space.
        f.dx+=(a*(dx-2*twist*dy))>>16;
        f.dy+=(a*(dy+2*twist*dx)*3)>>19;
        pull+=a;
        int l=r->light*s->wash;
        if(l<0) f.light+=l/256;
        else push+=l;
        f.rim+=r->rim*s->wash;
    }
    f.flat=clampi(pull>>11,0,4);
    f.dy+=f.flat;
    f.dx=clampi(f.dx,-9,8);
    f.dy=clampi(f.dy,-7,6);
    f.light+=push>>8;
    f.rim>>=8;
    // Sun from the upper left. The airframe casts a separate dark, dithered
    // silhouette with a small contact core, not an ellipse stuck on the hull.
    int px=x-w->shadow_x,py=w->shadow_y;
    int ca=w->cosine,sa=w->sine;
    if(w->shadow && abs(px)<75){
        int fx=(px*ca+py*sa)>>10, fy=abs((py*ca-px*sa)>>10);
        int nose=fx+4;
        f.shadow= (nose*nose+fy*fy*10<2170 || (fy<50 && abs(fx+fy/4)<13-fy/6)
                 || (abs(fy-49)<7 && abs(fx)<15) || (abs(fx+41)<5 && fy<22))?1:0;
    }
    return f;
}
// Rasterize just the crests, clipping every point to the same material mask
// as the banks. Moving the work to the circles avoids two radial evaluations
// for every single water pixel even when neither propeller is over the creek.
static void FAST_CODE foam(const Shot *s){
    for(int j=0;j<2;++j){
        if(s->wash<40)break;
        int hx=s->hubx[j],hy=s->huby[j];
        if(stream_dist(hx+s->camx,hy+s->camy)<-108)continue;
        int p=s->time/18+j*11;
        for(int r=p%12;r<75;r+=12){
            int count=4*r+8;
            int step=1048576/count,angle=0;
            for(int i=0;i<count;++i,angle+=step){
                int a=angle>>10;
                int d=r+((wave(6*a+p*18)+wave(9*a-7*p))>>10);
                int x=hx+(wave(a)*d>>10);
                int y=hy+(wave(a+256)*d*3/5>>10);
                if((unsigned)x>=W || (unsigned)y>=H)continue;
                int u=x+s->camx,v=y+s->camy;
                if(pigment[v][u]<96)continue;
                unsigned h=hash(u,v+p/6);
                if((int)(h&127)>(80-r)*s->wash/100)continue;
                fb[y][x]=(h&256)?0xe7ff:0x66bb;
                if((h&0x600)==0 && y+1<H && pigment[v+1][u]>=96)fb[y+1][x]=0x3599;
            }
        }
    }
    int t=s->time*480/LOOP_MS;
    for(int y=0;y<H;++y){
        int v=y+s->camy;
        int l=banks[v][0],r=banks[v][1];
        if(r<=s->camx || l>=s->camx+W)continue;
        unsigned h=hash(v+t/3,v);
        int u=l+2+(int)(h%((unsigned)(r-l)-3));
        int x=u-s->camx;
        if((unsigned)x<W && pigment[v][u]>=96){
            fb[y][x]=(h&63)<4?0xd7ff:0x5536;
            if((h&4) && x+1<W && pigment[v][u+1]>=96)fb[y][x+1]=0x3432;
        }
    }
}

// A few longer seed heads follow each spiral. Anchor the roots to the map,
// not the camera. Re-evaluate the bent tips as the disk moves past them.
static void FAST_CODE seed_heads(const Shot *s) {
    if(s->wash<32)return;
    for(int j=0;j<2;++j) {
        int cx=s->hubx[j]+s->camx,cy=s->huby[j]+s->camy;
        int twist=j?1:-1;
        for(int v=(cy-40)&~3;v<=cy+40;v+=4){
            for(int u=(cx-64)&~3;u<=cx+64;u+=8) {
                unsigned h=hash(u,v);
                int wx=u+(h&7),wy=v+((h>>4)&3);
                int x=wx-s->camx,y=wy-s->camy;
                int dx=wx-cx,dy=(wy-cy)*5/3;
                int dd=dx*dx+dy*dy;
                if(dd>4250 || dd<100 || x<13 || x>=W-13 || y<9 || y>=H-9)continue;
                if(stream_dist(wx,wy)>-21 || pigment[wy][wx]>63)continue;
                int theta=twist*s->time/2+(dd>>3);
                int cross=abs((dx*wave(theta)+dy*wave(theta+256))>>10);
                int glint=clampi(10-cross/2,0,10);
                int gain=rings[dd>>3].slope*s->wash;
                int vx=(gain*(dx+twist*dy*2))>>8,vy=(gain*(dy-twist*dx*2))>>9;
                int n=3+((h>>6)&3);
                int base=40+pigment[wy][wx]+rings[dd>>3].light-7+glint;
                for(int q=1;q<=n;++q){
                    int a=x+((vx*q+1024)>>11),b=y+((vy*q+1024)>>11);
                    if(pigment[b+s->camy][a+s->camx]>=64)break;
                    fb[b][a]=blade_ink[base+q*2];
                }
            }
        }
    }
}

static inline void flower(int x,int y,unsigned seed,int shade) {
    static const uint16_t blooms[]={0xffb8,0xfcc5,0xe47b,0xff1b,0xfffa,0xadbF,0xff2b,0xffdb};
    uint16_t c=blooms[(seed>>23)&7];
    if (shade) c=(c>>1 & 0x7bef)+0x2147;
    fb[y][x]=c;
    fb[y-1][x+1]=c;
    fb[y][x+2]=c;
    fb[y][x+1]=0xffac;
    fb[y+1][x+1]=0x5447;
}

// Each 4x4 patch shares one local velocity. Tufts vary length and direction
// inside it. A circular line store keeps only three rows of velocities.
typedef struct {const int16_t (*brush)[3]; uint8_t color, sun; int8_t dx,dy; unsigned flower;} Cell;
static Cell rows[3][W/4+2];
static inline void lay(const uint8_t *src,uint16_t *dst,const uint16_t *ink){
    dst[0]=ink[src[0]];dst[1]=ink[src[1]];dst[2]=ink[src[2]];dst[3]=ink[src[3]];
}

static inline void strokes(uint16_t *dst,const int16_t brush[4][3],int base,int light) {
    // Three samples along a blade. Darken the root, keep the sun on the tip.
    for (int k=0;k<4;++k) {
        int b=base+((k*5)&7)-3;
        dst[brush[k][0]]=blade_ink[b];
        dst[brush[k][1]]=blade_ink[b+4];
        dst[brush[k][2]]=blade_ink[b+light];
    }
}

static __attribute__((noinline)) void FAST_CODE clipped(const int16_t b[4][3],int x,int y,
        int u,int v,int color,int sun){
    for(int k=0;k<4;++k)for(int l=0;l<3;++l){
        int dy=(b[k][l]+W*16+W/2)/W-16,dx=b[k][l]-dy*W;
        if((unsigned)(x+dx)<W && (unsigned)(y+dy)<H && pigment[v+dy][u+dx]<64)
            fb[y+dy][x+dx]=blade_ink[color+(l==2?sun:l*4)];
    }
}

static __attribute__((noinline)) void FAST_CODE tuft_row(const Cell *row,int nx,int y,int v,int start,int left) {
    int xmin=banks[v][0]-28, xmax=banks[v][1]+28;
    int interior=(unsigned)(y-10)<H-23;
    for(int i=0;i<nx;++i){
        const Cell *f=&row[i];
        const int16_t (*b)[3]=f->brush;
        if(!b)continue;
        int x=start+4*i,u=left+4*i;
        int color=f->color, sun=f->sun;
        if(interior && (unsigned)(x-12)<W-27 && (u<xmin || u>xmax)){
            strokes(&fb[0][0]+y*W+x,b,color,sun);
        } else if((unsigned)(x-4)<W-12 && (unsigned)(y-6)<H-10 &&
                  f->dy==-4 && f->dx>=-1 && f->dx<=3 &&
                  (u<xmin || u>xmax)){
            uint16_t *dest=&fb[0][0]+y*W+x;
            uint16_t root=blade_ink[color], mid=blade_ink[color+4], tip=blade_ink[color+sun];
            for(int k=0;k<4;k++){
                dest[b[k][0]]=root;
                dest[b[k][1]]=mid;
                dest[b[k][2]]=tip;
            }
        } else {
            clipped(b,x,y,u,v,color,sun);
        }
        unsigned h=f->flower;
        if(h && x>=12 && x<W-16 && y>=11 && y<H-13 &&
           stream_dist(u,v)<-21){
            flower(x+f->dx+1,y+f->dy,h,h&1);
            if(h&256)flower(x+f->dx+5,y+f->dy-2,h,h&1);
        }
    }
}

void (*scene_sync)(int exclusive_end);
void FAST_CODE terrain(const Shot *s) {
    Weather w={
        .breeze=s->time*9*1024/LOOP_MS, .cloud=s->time*1024/LOOP_MS,
        .shadow_x=s->x+(s->alt+12)/3,.cosine=wave(s->yaw+256),.sine=wave(s->yaw),
        .pulse=s->time>8580 && s->time<12080,.pulse_x=s->time<10330?553:471,
        .age=(s->time-8580)%1750
    };
    w.radius=w.age*105/1000;
    int left=s->camx&~3,top=s->camy&~3;
    int nx=(s->camx+W-left+3)/4,ny=(s->camy+H-top+3)/4;
    for(int j=0;j<ny+2;++j){
        int v=top+j*4,y=v-s->camy;
        // Blade samples are at most 10 rows below v-8. Nothing writes
        // beyond y+3 until the next swath. The final row frees the full LCD.
        if(scene_sync && j<ny)scene_sync(y+4<H?y+4:H);
        w.shadow_y=(y+2-s->y)*5/3-(s->alt+12)/2;
        w.shadow=abs(w.shadow_y)<75;
        w.hub_dy[0]=(y+2-s->huby[0])*5/3;
        w.hub_dy[1]=(y+2-s->huby[1])*5/3;
        w.rotor=s->wash && (abs(w.hub_dy[0])<=90 || abs(w.hub_dy[1])<=90);
        w.pulse_yy=(v+2-(s->time<10330?189:213))*5/3;
        if(j<ny) for(int i=0;i<nx;++i){
            int u=left+i*4,x=u-s->camx;
            Field f=sample(s,&w,u+2,v+2,x+2);
            Cell *cell=&rows[j%3][i];
            int base=pigment[v+2][u+2];
            cell->brush=NULL;
            if (base<64) {
                unsigned h=hash(u,v);
                int bias=f.light-f.shadow*((h&64)?14:9);
                cell->color=clampi(40+base+bias,4,98);
                cell->sun=clampi(9+f.rim+((int)(h>>29)-4),4,25);
                cell->brush=brushes[7+f.dy][9+f.dx][h&7];
                cell->dx=f.dx;
                cell->dy=f.dy;
                cell->flower=((h&63)<2 && f.flat<3)?((h&~1u)|(unsigned)(bias<-6)):0;
            }
            int d=f.light-f.shadow*8;
            const uint16_t *ink=ramp[clampi(34+d,0,71)];
            if((unsigned)x<=W-4 && (unsigned)y<=H-4){
                lay(pigment[v]+u,fb[y]+x,ink);
                lay(pigment[v+1]+u,fb[y+1]+x,ink);
                lay(pigment[v+2]+u,fb[y+2]+x,ink);
                lay(pigment[v+3]+u,fb[y+3]+x,ink);
            } else {
                for(int b=0;b<4;++b)if((unsigned)(y+b)<H)
                    for(int a=0;a<4;++a)if((unsigned)(x+a)<W)
                        fb[y+b][x+a]=ink[pigment[v+b][u+a]];
            }
        }
        if(j<2)continue;
        tuft_row(rows[(j-2)%3],nx,y-8,v-8,left-s->camx,left);
    }
    seed_heads(s);
    foam(s);
}
