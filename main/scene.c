#include <string.h>
#include "scene.h"

_Alignas(4) uint16_t fb[H][W];
_Alignas(4) uint8_t zbuf[ZH][ZW];
int zx,zy;
static const struct Plant {int16_t x,y,kind;} plants[]={
#include "plants.inc"
};
static int wind(const Shot *s,int x,int y,int wx,int wy,int sock) {
    int phi=s->time*1024/LOOP_MS;
    int breeze=wave(wx*3+wy+phi*4)+wave(wx-wy*5-phi*10)/3;
    int force=sock?6+breeze/360:breeze/720;
    int w=0;
    for(int i=0;i<2;++i) {
        int dx=x-s->hubx[i],dy=(y-s->huby[i])*5/3;
        int d=dx*dx+dy*dy;
        if(d<19600){
            w+=(dx+(i?dy:-dy))*(19600-d)/14000;
        }
    }
    if(sock)force+=w*s->wash/1240;
    else force+=w*s->wash/3900;
    return clampi(force,-10,10);
}
static void forest(const Shot *s) {
    // Sample the forcing at past instants. A short damped impulse response
    // gives a repeatable overshoot even when seeking or single stepping.
    Shot a,b;
    scene_at(&a,(s->time+LOOP_MS-110)%LOOP_MS);
    scene_at(&b,(s->time+LOOP_MS-310)%LOOP_MS);
    for(unsigned i=0;i<sizeof plants/sizeof plants[0];++i){
        int u=plants[i].x,v=plants[i].y,k=plants[i].kind;
        int x=u-s->camx,y=v-s->camy;
        if(x< -45 || x>W+45 || y<0 || y>H+80)continue;
        int bend=wind(s,x,y,u,v,k==8)*2+wind(&a,u-a.camx,v-a.camy,u,v,k==8)*4
                -wind(&b,u-b.camx,v-b.camy,u,v,k==8);
        grove(k,x,y,(y-s->y)*4/3,clampi(bend/5,-10,10),s->time,cloud(u,v,s->time)==2);
    }
}
static inline void fleck(const Shot *s,int x,int dy,int z,uint16_t c,int tilt){
    // Keep the particle's physical depth. Never pull particles through glass.
    int v=s->y+(3*dy-4*z)/5;
    int d=(4*dy+3*z)/5;
    plot(x,v,d,c);
    if(tilt)plot(x+1,v+tilt,d,c);
}
static void debris(const Shot *s){
    if(s->wash<32)return;
    for(int i=0;i<56;++i){
        int hub=i&1;
        int age=(s->time*(hub?41:39)/25+173*i)&1023;
        if(age>s->wash*4)continue;
        int angle=i*113+(hub?age:-age)/4;
        int r=9+age*(46+(i%29))/1024;
        int x=s->hubx[hub]+(wave(angle)*r>>10);
        int dy=(s->huby[hub]-s->y)*5/3+(wave(angle+256)*r>>10);
        int wx=x+s->camx,wy=s->camy+s->y+dy*3/5;
        int water=stream_dist(wx,wy)>=0;
        int h=(wave(age/2)*(water?10:16+i%13))>>10;
        uint16_t c=water?0xbfff:(i%5==1?0xff1a:age<640?0xef4d:0xad29);
        fleck(s,x,dy,h,c,i%3==0?1:0);
    }
}
static void petals(const Shot *s) {
    // Petals drifting through patches of sunlight, repeated over the same
    // world period as the camera. Additional petals rise in the second glade.
    int t=s->time;
    for(int i=0;i<310;++i){
        int phi=1024*t/LOOP_MS;
        int age=(phi*3+i*107)&1023;
        int x=(i*331+t*800/LOOP_MS)%800;
        int y=(i*137+(age*73>>10))%432;
        int z=(1024-age)*86/1024;
        if(i>=88){
            int second=i>=200;
            int a=t-(second?10330:8580)-(i*71%400);
            if(a<0 || a>=2050)continue;
            int angle=(i*391+a/9);
            int r=a*(122+i%50)/2050;
            x=(second?471:553)+(wave(angle)*r>>10);
            y=(second?213:189)+(wave(angle+256)*r*3/5>>10);
            z=wave(a*512/2050)*(22+i%58)>>10;
        }
        int px=x-s->camx+wave(i*183+phi*9)/105;
        int dy=(y-s->camy-s->y)*5/3;
        int curl=wave(i*89+phi*30);
        uint16_t color=cloud(x,y,t)?0xc4fd:curl>0?0xffbc:0xfe19;
        int tilt=curl>400?1:curl<-400?-1:0;
        if(i>=88 && i%4==0)color=0xff2b;
        fleck(s,px,dy,z,color,tilt);
        if(i>=88 && (i%3)==0){
            fleck(s,px+1,dy,z+1,0xff9b,tilt);
            if(i%2==0) {
                fleck(s,px-1,dy,z-1,0xf474,-tilt);
                fleck(s,px,dy,z-1,0xff1d,tilt);
            }
        }
    }
}
void FAST_CODE scene_draw(const Shot *s){
    zx=s->x-ZW/2;
    zy=s->y-133;
    memset(zbuf,0,sizeof zbuf);
    terrain(s);
    forest(s);
    airframe(s);
    debris(s);
    petals(s);
}
