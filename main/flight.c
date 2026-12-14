#include <string.h>
#include "meadow.h"
#include "scene.h"

FAST_DATA const int16_t sine[1024]={
#include "sine.inc"
};
// Quarter-millisecond ticks preserve the fractional clock at 1/4 speed.
enum { PERIOD=4*LOOP_MS };
static struct { unsigned clock; int paused, quarter; } player;

void meadow_start(void) { memset(&player,0,sizeof(player)); }
int meadow_paused(void) { return player.paused; }
void meadow_step(unsigned dt) {
    if(!player.paused) player.clock=(player.clock+(dt%PERIOD)*(player.quarter?1:4))%PERIOD;
}
void meadow_action(int key) {
    // UP jumps to the next vignette. While paused, DOWN advances one frame.
    static const unsigned moments[]={2200,4760,9410,13900,16500,19900,21200,23700,26000};
    if(key==1){
        unsigned ms=player.clock/4;
        for(unsigned i=0;i<sizeof moments/sizeof moments[0];++i)
            if(ms<moments[i]) { player.clock=moments[i]%LOOP_MS*4;break; }
    } else if(key==2){
        if(player.paused)player.clock=(player.clock+132)%PERIOD;
        else player.quarter=!player.quarter;
    } else if(key==3) player.paused=!player.paused;
    else if(key==4) meadow_start();
}

static int ease(int t,int a,int b){
    if(t<=a)return 0;
    if(t>=b)return 256;
    int n=(t-a)*256/(b-a);
    return (n*n*(768-2*n)+32768)>>16;
}

// A closed chain of camera keys. Tangents have the units of world pixels/s
// or turns/1024 per second. The yaw is unwrapped for the orbital pass.
typedef struct { int t,x,y,yaw,vx,vy,omega,bank; } Key;
static const Key path[]={
    {0,168,170,143,0,0,0,0},
    {2250,168,170,143,0,0,0,0},
    {3300,189,168,21,64,-7,-65,-6},
    {4760,332,160,-3,87,7,10,1},
    {6450,485,197,72,77,27,60,6},
    {7950,575,238,158,14,15,100,7},
    {9850,530,223,408,-36,-19,80,2},
    {11400,463,184,630,-20,1,160,-2},
    {13200,516,212,953,67,19,140,7},
    {14900,586,235,1140,0,0,88,2},
    {16000,575,239,1250,-4,1,65,0},
    {18100,568,242,1431,-12,0,120,0},
    {19500,499,225,1575,-82,-27,42,-7},
    {21150,354,178,1560,-93,-21,-22,-3},
    {22650,211,167,1460,-68,0,-151,6},
    {24000,168,170,1167,0,0,0,0},
    {26000,168,170,1167,0,0,0,0}
};
static int spline(int a,int b,int va,int vb,int dt,int u){
    int v=1024-u, mix=(u*u/1024)*(1024+2*v)/1024;
    int tangent=((va*v-vb*u)*dt/1000)/1024;
    return a+((mix*(b-a)+(u*v/1024)*tangent+512)>>10);
}
void scene_at(Shot *s,int ms) {
    int t=ms%LOOP_MS;
    const Key *a=path;
    while(t>=a[1].t)++a;
    const Key *b=a+1;
    int dt=b->t-a->t, u=(t-a->t)*1024/dt;
    int x=spline(a->x,b->x,a->vx,b->vx,dt,u);
    int y=spline(a->y,b->y,a->vy,b->vy,dt,u);
    int lift=ease(t,1720,3470)-ease(t,23500,25150);
    int unfold=ease(t,140,930)-ease(t,25200,25970);
    int rotor=ease(t,860,2130)-ease(t,24000,25300);
    int split=ease(t,15000,16200)-ease(t,17400,18400);
    int fast=ease(t,3000,4230)-ease(t,6250,8080)+ease(t,18300,19400)-ease(t,21500,23600);
    *s=(Shot){
        .yaw=spline(a->yaw,b->yaw,a->omega,b->omega,dt,u)&1023,
        .bank=spline(a->bank,b->bank,0,0,dt,u),
        .alt=(lift*(38+wave(t/2)/360)+128)>>8,
        .wash=rotor, .fold=256-unfold, .tilt=(fast*48)>>8,
        .spread=256+((split*294)>>8), .time=t,
    };
    // Continuous angular velocity, accelerating and braking at the same
    // rate. Choose an integer turn count, so all six blades park aft.
    int elapsed=clampi(t-930,0,24270), rem=24270-elapsed;
    int integral=elapsed<1200?elapsed*elapsed/2400:
                 rem<1200?23070-rem*rem/2400:elapsed-600;
    s->blade=(512+integral*53248/23070)&1023;
    s->x=160+((lift*wave(t/2+89))>>14);
    s->y=137+lift*17/256+split*14/256;
    s->camx=x-s->x; s->camy=y-s->y;
    int co=wave(s->yaw+256),si=wave(s->yaw);
    int lead=13*wave(s->tilt*1024/360)/1024;
    for(int i=0;i<2;++i) {
        int side=i?49:-49;
        s->hubx[i]=s->x+((co*lead-si*side+512)>>10);
        s->huby[i]=s->y+(((si*lead+co*side)*3/5+512)>>10);
    }
}

static void badge(int x,int y,int w,int h,uint16_t c) {
    for(int j=y;j<y+h;++j) for(int i=x;i<x+w;++i)fb[j][i]=c;
}
const uint16_t *meadow_render(int battery) {
    Shot shot;
    scene_at(&shot,(int)(player.clock/4));
    scene_draw(&shot);
    // Leave the frame clean during normal playback. The battery meter is
    // only shown with playback controls or when charge is running low.
    if(player.paused||player.quarter) {
        badge(21,12,22,16,0x0926);
        if(player.paused) {
            badge(27,15,3,10,0xffd9);badge(33,15,3,10,0xffd9);
        } else {
            for(int i=0;i<6;++i) {
                badge(25+i,17-i/2,1,5+i,0xff76);
                badge(32+i,17-i/2,1,5+i,0xff76);
            }
        }
        badge(29,220,262,4,0x0926);
        badge(30,221,shot.time*260/LOOP_MS,2,0xff77);
    }
    if(battery>=0 && (player.paused||player.quarter||battery<12)){
        badge(271,14,23,11,0x0926);badge(294,17,2,5,0x0926);
        badge(273,16,clampi(battery*19/100,1,19),7,battery<12?0xf989:0xdff9);
    }
    return &fb[0][0];
}
