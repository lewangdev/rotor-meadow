// One RGB565 target for menus, gameplay and the original cinematic.
#include "paint.h"
#include "meadow.h"
#include "scene.h"
#include "sprites.h"
#include "camera.h"
#include <string.h>
#include "menu.inc"

typedef struct { int w,h; const uint8_t *bits; } Label;
#include "type.inc"

#define INK    RGB(9,19,39)
#define NIGHT  RGB(16,32,52)
#define STEEL  RGB(31,55,75)
#define SOFT   RGB(167,207,211)
#define PAPER  RGB(255,252,232)
#define MINT   RGB(100,251,216)
#define CORAL  RGB(255,92,94)
#define GOLD   RGB(255,208,92)
#define CYAN   RGB(68,208,255)
#define ROSE   RGB(255,153,186)
#define LEAF   RGB(103,244,116)

static void dot(int x,int y,uint16_t col) {
    if ((unsigned)x<W && (unsigned)y<H) fb[y][x]=col;
}
static void rect(int x,int y,int w,int h,uint16_t col) {
    int x1=clampi(x+w,0,W), y1=clampi(y+h,0,H);
    x=clampi(x,0,W);
    for (int j=clampi(y,0,H);j<y1;++j)
        for (int i=x;i<x1;++i) fb[j][i]=col;
}
static void cut(int x,int y,int w,int h,int c,uint16_t col) {
    for (int i=0;i<c;++i) {
        int d=c-i;
        rect(x+d,y+i,w-d*2,1,col);
        rect(x+d,y+h-1-i,w-d*2,1,col);
    }
    rect(x,y+c,w,h-2*c,col);
}
static inline uint16_t blend(uint16_t a,uint16_t b,int t) {
    // Each channel has two free high bits for a 2-bit weighted sum.
    uint32_t x=(a|(uint32_t)a<<16)&0x07e0f81fu;
    uint32_t y=(b|(uint32_t)b<<16)&0x07e0f81fu;
    uint32_t z=((x*(4-t)+y*t)>>2)&0x07e0f81fu;
    return (uint16_t)(z|(z>>16));
}
static void label(const Label *l,int x,int cy,uint16_t color) {
    const uint8_t *data=l->bits;
    int n=0;
    for (int y=0;y<l->h;++y) {
        int row=cy-l->h/2+y;
        int dx=x+(l==&l_logo?(l->h-y)/6:0);
        for (int k=0;k<l->w;++k,++n) {
            int a=(data[n/4]>>((n%4)*2))&3;
            if (!a || (unsigned)row>=H || (unsigned)(dx+k)>=W) continue;
            uint16_t *p=&fb[row][dx+k];
            *p=a==3?color:blend(*p,color,a);
        }
    }
}
static void center(const Label *l,int x,int y,uint16_t c) {
    label(l,x-l->w/2,y,c);
}
static const uint8_t digits[12][7]={
    {14,17,19,21,25,17,14},{4,12,4,4,4,4,14},{14,17,1,6,8,16,31},
    {30,1,1,14,1,1,30},{2,6,10,18,31,2,2},{31,16,30,1,1,17,14},
    {6,8,16,30,17,17,14},{31,1,2,4,8,8,8},{14,17,17,14,17,17,14},
    {14,17,17,15,1,2,12},{0,0,17,10,4,10,17},{25,26,2,4,8,11,19}
};
static void glyph(int x,int y,int n,int scale,uint16_t color) {
    for (int i=0;i<7;++i) for (int j=0;j<5;++j)
        if ((digits[n][i]>>(4-j))&1) rect(x+j*scale,y+i*scale,scale,scale,color);
}
static void number(int right,int cy,int n,int len,int scale,uint16_t color) {
    do {
        right-=6*scale;
        glyph(right,cy-7*scale/2,n%10,scale,color);
        n/=10;
    } while (--len>0 || n);
}
static void battery_icon(int soc) {
    if (soc<0) return;
    cut(266,6,35,14,3,INK);
    rect(272,9,20,8,PAPER);
    rect(292,11,2,4,PAPER);
    rect(273,10,18,6,NIGHT);
    rect(274,11,clampi(soc*16/100,1,16),4,soc<=15?CORAL:MINT);
}
static void arrow(int x,int y,int d,uint16_t c) {
    for (int i=-4;i<=4;++i) rect(x+(4-(i<0?-i:i))*d,y+i,3,1,c);
}
static void star(int x,int y,uint16_t c) {
    rect(x-1,y-4,3,9,c); rect(x-4,y-1,9,3,c);
    rect(x-2,y-2,5,5,c); rect(x-1,y-1,3,3,PAPER);
}
static void button(const Label *l,int x,int cy,int w,bool hot) {
    cut(x,cy-10,w,25,5,INK);
    cut(x,cy-12,w,24,5,hot?GOLD:STEEL);
    if (!hot) cut(x+1,cy-11,w-2,22,4,NIGHT);
    if (hot) {
        arrow(x+9,cy,1,INK);
        arrow(x+w-12,cy,-1,INK);
    }
    center(l,x+w/2,cy,hot?INK:PAPER);
}
// Background, shadow, petals and aircraft are independent layers. Changing
// the grip rotates all three axes of the original model before projection.
static void menu_flight(const Game *g) {
    int t=g->elapsed;
    MenuPose p=g->pose;
    int yaw=-12+p.yaw*1024/360+wave(t/7)/225;
    int x=222+wave(t/6)/248+p.roll/3;
    int y=122+wave(t/4)/216-p.pitch/2;
    Shot jet={.x=x,.y=y,.yaw=yaw&1023,.bank=-p.roll+wave(t/5)/410,
              .time=t%LOOP_MS,.tilt=40+wave(t/4)/175,.blade=(t*2)&1023,.spread=256};
    // Soften the projected wing shadow on the river bank.
    int phase=jet.yaw;
    for(int j=-31;j<=31;++j) {
        int v=2*j;
        for(int i=-46;i<=46;++i) {
            int u=(i*wave(phase+256)+v*wave(phase))>>10;
            int side=(v*wave(phase+256)-i*wave(phase))>>10;
            if(u*u+side*side*10>=1630 && (u*u*18+side*side>=2130)) continue;
            uint16_t *q=&fb[y+43+j][x+11+i];
            *q=blend(*q,INK,2);
        }
    }
    for (int i=0;i<42;++i) {
        int u=MENU_X+3+((i*73+t/25)%(MENU_W-8));
        int v=MENU_Y+2+((i*39+t/16+wave(t/2+i*41)/112+16)%(MENU_H-5));
        uint16_t color=(i&3)==0?PAPER:ROSE;
        dot(u,v,color);
        if (i&1) dot(u+1,v+(i%3)-1,color);
    }
    combat_airframe(&jet,892,p.pitch+wave(t/6)/560,false);
    label(&l_logo,18,43,INK); label(&l_logo,19,41,CORAL); label(&l_logo,17,39,PAPER);
    rect(21,60,14,2,GOLD);
    label(&l_brand,41,61,GOLD);
    star(190,26,ROSE); star(196,37,GOLD);
}

// Restore the logo before applying its antialiased edges again. Only the
// right-hand window needs transmission while the selection is unchanged.
void menu_update(const Game *g) {
    for(int y=14;y<78;++y)
        memcpy(fb[y],meadow_plate[y],(y<MENU_Y?210:W)*sizeof(uint16_t));
    for(int y=78;y<MENU_Y+MENU_H;++y)
        memcpy(&fb[y][MENU_X],&meadow_plate[y][MENU_X],MENU_W*sizeof(uint16_t));
    menu_flight(g);
}
static void title(const Game *g) {
    memcpy(fb,meadow_plate,sizeof fb);
    menu_flight(g);
    static const Label *const menu[]={&l_start,&l_guide,&l_scenic,&l_options};
    for (int i=0;i<4;++i) button(menu[i],19,100+28*i,109,g->cursor==i);
    cut(15,206,290,24,6,INK);
    label(&l_controls,26,218,SOFT);
    label(&l_best,177,218,GOLD);
    number(288,218,g->config.best,6,2,PAPER);
}
static void window(const Label *head,int wide,int cy,int h) {
    int x=160-wide/2,y=cy-h/2;
    cut(x,y+4,wide,h,11,INK);
    cut(x,y,wide,h,11,SOFT);
    cut(x+1,y+1,wide-2,h-2,10,NIGHT);
    rect(x+13,y+39,wide-26,1,STEEL);
    star(x+20,y+21,MINT);
    star(320-x-20,y+21,MINT);
    center(head,160,y+21,PAPER);
}
static void settings(const Game *g) {
    static const Label *const names[]={&l_volume,&l_brightness,&l_time,&l_back};
    static const Label *const times[]={&l_sec30,&l_sec60,&l_sec120,&l_sec300,&l_never};
    window(&l_settings,264,120,208);
    for (int i=0;i<4;++i) {
        int y=74+i*30;
        bool selected=i==g->cursor;
        uint16_t ink=selected?INK:PAPER;
        uint16_t base=selected?(g->editing?MINT:GOLD):STEEL;
        cut(42,y-12,236,25,4,base);
        if (selected) arrow(48,y,1,ink);
        label(names[i],62,y,ink);
        if (i<2) {
            int value=i?g->config.brightness:g->config.volume;
            for (int j=0;j<10;++j) {
                rect(144+j*6,y-5,4,11,j*10<value?(selected?NIGHT:MINT):blend(base,NIGHT,selected?1:3));
            }
            number(245,y,value,1,2,ink);
            glyph(249,y-3,11,1,ink);
        } else if (i==2) {
            center(times[g->config.timeout],220,y,ink);
        }
        if (selected && g->editing) arrow(269,y,-1,ink);
    }
    center(&l_note,160,190,SOFT);
    center(g->editing?&l_adjust:g->cursor==3?&l_return:&l_confirm,160,209,MINT);
}
static void guide(void) {
    static const Label *const lines[]={&l_up,&l_ok,&l_dodge,&l_power,&l_rest};
    window(&l_manual,286,120,210);
    for (int i=0;i<5;++i) {
        int y=72+27*i;
        number(49,y,i+1,2,1,MINT);
        label(lines[i],57,y,PAPER);
    }
    center(&l_return,160,207,GOLD);
}
static void pause_menu(const Game *g) {
    static const Label *const list[]={&l_resume,&l_options,&l_home};
    window(&l_pause,180,120,155);
    for (int i=0;i<3;++i) button(list[i],94,105+i*33,132,g->cursor==i);
}
static void refit(const Game *g) {
    static const Label *const list[]={&l_burst,&l_wing,&l_armor};
    static const Label *const info[]={&l_fast,&l_assist,&l_repair};
    window(&l_refit,264,120,192);
    for (int i=0;i<3;++i) {
        int y=88+39*i;
        bool on=i==g->cursor;
        cut(42,y-16,236,33,5,on?GOLD:STEEL);
        if (on) arrow(50,y,1,INK);
        label(list[i],62,y,on?INK:MINT);
        rect(122,y-7,1,15,on?INK:SOFT);
        label(info[i],133,y,on?INK:PAPER);
    }
    center(&l_next,160,199,MINT);
}
static void results(const Game *g) {
    const Flight *f=&g->flight;
    window(g->page==VICTORY?&l_victory:&l_loss,240,120,200);
    label(&l_points,62,83,SOFT);
    number(253,84,f->score,6,3,GOLD);
    label(g->record?&l_new:&l_best,62,110,g->record?ROSE:SOFT);
    number(253,110,g->config.best,6,2,PAPER);
    label(&l_kills,56,135,SOFT);
    number(133,135,f->kills,2,2,PAPER);
    label(&l_chain,164,135,SOFT);
    number(253,135,f->max_chain,1,2,PAPER);
    button(&l_retry,90,164,140,!g->cursor);
    button(&l_home,90,194,140,g->cursor==1);
}

static void ring(int x,int y,int radius,int gap,uint16_t c) {
    int step=clampi(158/radius,1,24);
    for (int a=0;a<1024;a+=step) {
        if (gap && ((a/gap)&1)) continue;
        dot(x+((wave(a)*radius)>>10),y+((wave(a+256)*radius)>>10),c);
    }
}
static void pickup(int x,int y,int kind) {
    uint16_t c=kind==2?LEAF:CYAN;
    cut(x-8,y-8,17,17,5,INK);
    cut(x-7,y-7,15,15,4,c);
    if (kind==2) {
        rect(x-1,y-5,3,11,INK); rect(x-5,y-1,11,3,INK);
    } else {
        for (int k=0;k<6;++k) {
            rect(x+1-k/2,y-5+k,3,1,INK);
            rect(x-1-k/2,y+k,3,1,INK);
        }
        rect(x-2,y,5,1,INK);
    }
}
static void sparks(const Spark *s) {
    int t=(s->kind?19:7)-s->ttl;
    if (!s->kind) {
        rect(s->x-t-2,s->y,5+2*t,1,PAPER);
        rect(s->x,s->y-t-1,1,3+2*t,GOLD);
        return;
    }
    uint16_t c=s->kind==1?CORAL:MINT;
    if (t<7) {
        int r=8-t;
        cut(s->x-r,s->y-r,2*r+1,2*r+1,r/2,PAPER);
    }
    ring(s->x,s->y,4+t,32,c);
    for (int i=0;i<11;++i) {
        int a=i*93+s->y,r=(t*(7+i%4)+16)/6;
        int x=s->x+wave(a)*r/1024,y=s->y+wave(a+256)*r/1024;
        rect(x,y,1+s->ttl/7,1+s->ttl/7,i%2?c:GOLD);
    }
}
static void warning(const Camera *c,const Flight *f) {
    if (!f->beam) return;
    // Both edges of the warning are projected from the actual collision band.
    Projected a=project_point(c,-50,f->beam_y), b=project_point(c,350,f->beam_y);
    int dy=(b.y-a.y)*1024/(b.x-a.x);
    for (int x=0;x<W;++x) {
        int y=a.y+(((x-a.x)*dy+512)>>10);
        int h=11-x/100;
        if (f->beam>13) {
            for (int j=y-h;j<=y+h;++j) {
                if ((unsigned)j<H) fb[j][x]=blend(fb[j][x],0xe805,1);
            }
            if (((unsigned)(x+f->ticks)&7u)<5) {
                dot(x,y-h,CORAL); dot(x,y+h,CORAL);
            }
            if (x>100 && x%48==0 && ((f->beam/4)&1)) {
                cut(x-5,y-7,11,15,3,INK);
                rect(x-1,y-5,3,7,GOLD); rect(x-1,y+4,3,2,GOLD);
            }
        } else {
            rect(x,y-h,1,2*h+1,0xc8ab);
            rect(x,y-h+3,1,2*h-5,CORAL);
            rect(x,y-3,1,7,PAPER);
        }
    }
}

// A ground-plane shadow follows a moving flyer, leaving the texture intact.
static void shadow(int x,int y,int w,int h) {
    for (int j=-h;j<=h;++j) {
        if ((unsigned)(y+j)>=H) continue;
        int r=w-(w*j*j/(h*h+1));
        for (int k=-r;k<=r;++k) {
            int u=x+k-j/2;
            if ((unsigned)u<W) {
                int shade=(k*k*2>r*r || j*j*2>h*h)?1:2;
                fb[y+j][u]=blend(fb[y+j][u],INK,shade);
            }
        }
    }
}
static void enemies_and_shadows(const Camera *c,const Flight *f,int t) {
    int order[MAX_FOES], count=0;
    Projected pos[MAX_FOES];
    for (int i=0;i<MAX_FOES;++i) {
        const Foe *e=&f->foes[i];
        if (!e->hp) continue;
        Projected p=project_point(c,e->x,e->y);
        if (p.x>W+45 || p.x< -45) continue;
        pos[i]=p;
        int n=count++;
        while (n && pos[order[n-1]].y>p.y) {
            order[n]=order[n-1];
            --n;
        }
        order[n]=i;
        int h=e->kind>=3?34:20;
        shadow(p.x+h/4,p.y+h,(e->kind>=3?29:11)*p.scale/1024,e->kind>=3?11:4);
    }
    for (int n=0;n<count;++n) {
        int i=order[n];
        Projected p=pos[i];
        const Foe *e=&f->foes[i];
        int tilt=e->kind==1?wave(e->age*9+256):i==0?wave(e->age*(3+f->stage)+256):wave(t/2+i*191);
        if (!i && f->beam) tilt=0;
        int bank=(tilt>500)-(tilt< -500);
        sprite_foe(e->kind,p.x,p.y,t,e->flash>=3,p.scale,bank);
        if (i && e->hp<e->max_hp) {
            int y=p.y-(16*p.scale>>10);
            rect(p.x-9,y,18,3,INK);
            rect(p.x-8,y+1,16*e->hp/e->max_hp,1,GOLD);
        }
    }
}
static void trail(const Camera *c,const Bolt *b) {
    int x=b->x/8,y=b->y/8;
    Projected a=project_point(c,x-14,y), end=project_point(c,x,y);
    int len=end.x-a.x;
    for (int i=0;i<=len;++i) {
        int u=i+a.x,v=a.y+((end.y-a.y)*i)/len;
        rect(u,v-2,1,5,INK);
        rect(u,v-1,1,3,i>2?CYAN:0x3496);
        if (i>len/3) dot(u,v,PAPER);
    }
}
// An expanding wave follows the terrain plane, with two evolving rims.
static void shockwave(const Camera *c,const Flight *f) {
    if (!f->pulse) return;
    Projected p=project_point(c,PLAYER_X,f->pulse_y);
    int r=9+(26-f->pulse)*13;
    for (int a=0;a<1024;++a) {
        int x=(r*wave(a+256))>>10;
        int y=(r*wave(a)*3/5)>>10;
        int u=p.x+x,v=p.y+y+((x*c->slope)>>10);
        rect(u,v,2,2,MINT);
        dot(u,v-1,PAPER);
        if (a%54<25) dot(u-x/9,v-y/9,CYAN);
    }
}
static void wingman(int x,int y,int t) {
    int flicker=wave(t*3)/460;
    rect(x-13+flicker,y+2,10-flicker,2,CYAN);
    rect(x-8,y+2,6,1,PAPER);
    cut(x-5,y-4,8,10,2,INK);
    rect(x-4,y-3,5,8,STEEL);
    rect(x-3,y-4,4,2,MINT);
    rect(x-1,y+3,4,2,MINT);
    cut(x-6,y-3,16,7,3,INK);
    rect(x-4,y-2,10,4,SOFT);
    rect(x-2,y-2,6,1,PAPER);
    rect(x+4,y-1,4,2,CYAN);
}
static void aircraft(const Flight *f,const Pursuit *jet,int t) {
    const ValleyView *view=&jet->view;
    int x=view->x,y=view->y;
    if (!f->hp || x>=W+90) return;
    combat_airframe(&jet->plane,view->scale,jet->pitch,f->hit>8);
    if (f->invincible && !f->cleared) {
        // A translucent shield rim around both rotor disks, drawn in two arcs.
        int radius=(view->scale*66)>>10;
        for (int i=0;i<1024;i+=3) {
            int dx=(wave(i+256)*radius)>>10;
            int dy=(wave(i)*radius*4/5)>>10;
            int v=y+dy-dx/7;
            dot(x+dx,v,f->invincible<20?SOFT:MINT);
            if (((i+t/2)&127)<46) dot(x+dx,v+(dy>=0?1:-1),PAPER);
        }
    }
    for (int i=0;i<f->wing;++i) {
        int side=(f->wing==2?i:y>120)?-1:1;
        wingman(x-43+side*4,y+side*20+wave(t+i*512)/400,t);
    }
}
static void incoming(const Camera *c,const Flight *f) {
    // Hostile lights always stay legible, even across the near rotor.
    bool close=false;
    for (int i=0;i<MAX_ORBS;++i) {
        const Bolt *b=&f->orbs[i];
        if (!b->dx) continue;
        Projected p=project_point(c,b->x/8,b->y/8);
        int x=p.x,y=p.y,r=p.scale>=1140?6:5;
        if (b->x/8<PLAYER_X+68 && b->y/8>f->y-53 && b->y/8<f->y+53) close=true;
        cut(x-r,y-r,2*r+1,2*r+1,3,INK);
        cut(x-r+1,y-r+1,2*r-1,2*r-1,3,0xf866);
        cut(x-2,y-2,5,5,1,GOLD);
        rect(x-1,y-1,3,3,PAPER);
    }
    if (close && f->hp && !f->cleared) {
        Projected p=project_point(c,PLAYER_X,f->y);
        cut(p.x-4,p.y-4,9,9,3,INK);
        cut(p.x-3,p.y-3,7,7,2,MINT);
        rect(p.x-1,p.y-1,3,3,PAPER);
    }
}
static void hud(const Flight *f) {
    rect(0,0,W,24,INK);
    rect(0,23,W,1,STEEL);
    for (int i=0;i<f->max_hp;++i) {
        int x=22+i*8;
        rect(x,9,6,8,i<f->hp?(f->hp<2?CORAL:MINT):STEEL);
        if (i<f->hp) rect(x,9,6,2,PAPER);
    }
    label(&l_score,98,13,SOFT); number(211,13,f->score,6,2,PAPER);
    if (f->chain>1) {
        glyph(221,6,10,2,GOLD);
        number(248,13,f->chain,1,2,GOLD);
        rect(221,20,f->chain_time*26/145,2,ROSE);
    }
    rect(0,216,W,24,INK);
    rect(0,216,W,1,STEEL);
    bool ready=f->power==MAX_POWER;
    label(ready?&l_full:&l_charge,20,227,ready?GOLD:f->dry?CORAL:SOFT);
    rect(83,223,56,8,STEEL);
    rect(83,223,56*f->power/MAX_POWER,8,ready?GOLD:CYAN);
    for (int i=1;i<8;++i) rect(82+i*7,223,1,8,INK);
    const Foe *boss=f->foes;
    if (boss->max_hp) {
        static const Label *const names[]={&l_enemy1,&l_enemy2,&l_enemy3};
        label(names[f->stage],150,227,ROSE);
        rect(205,223,92,8,STEEL);
        rect(205,223,92*boss->hp/boss->max_hp,8,CORAL);
    } else {
        label(&l_ready,150,227,SOFT);
        number(212,227,f->stage+1,2,2,PAPER);
        int total=wave_count(f->stage);
        rect(219,224,77,6,STEEL);
        rect(219,224,77*f->wave/total,6,MINT);
    }
}
static void battle(const Flight *f,bool show_hud) {
    int t=(f->ticks%50000)*TICK_MS;
    Camera c=chase_view(f);
    Pursuit jet=pursuit(&c,f);
    valley_flight(f->stage,t,&jet.view);
    if (f->hit) {
        rect(0,24,W,3,CORAL); rect(0,213,W,3,CORAL);
        rect(0,24,3,192,CORAL); rect(317,24,3,192,CORAL);
    }
    for (int i=0;i<LANES;++i) {
        int y=project_point(&c,PLAYER_X,lane_y(i)).y;
        rect(0,y-2,9,5,INK);
        rect(0,y-1,i==f->lane?11:5,3,i==f->lane?GOLD:SOFT);
    }
    warning(&c,f);
    enemies_and_shadows(&c,f,t);
    for (int i=0;i<MAX_DROP;++i) {
        const Drop *item=&f->items[i];
        if (!item->type) continue;
        Projected p=project_point(&c,item->x,item->y);
        shadow(p.x+4,p.y+16,6,2);
        pickup(p.x,p.y+wave(t)/540,item->type);
    }
    for (int i=0;i<MAX_BOLTS;++i)
        if (f->bolts[i].dx) trail(&c,&f->bolts[i]);
    for (int i=0;i<MAX_FX;++i) if (f->fx[i].ttl) {
        Spark s=f->fx[i];
        Projected p=project_point(&c,s.x,s.y);
        s.x=p.x; s.y=p.y;
        sparks(&s);
    }
    shockwave(&c,f);
    aircraft(f,&jet,t);
    incoming(&c,f);
    // Keep the HUD and transient captions clear of modal overlays.
    if (!show_hud) { rect(0,0,W,24,INK); rect(0,H-24,W,24,INK); return; }
    hud(f);
    if (f->ticks<73) {
        static const Label *const names[]={&l_phase1,&l_phase2,&l_phase3};
        cut(158,35,146,34,7,INK);
        number(196,52,f->stage+1,2,2,MINT);
        label(names[f->stage],205,52,PAPER);
        const Label *hint=!f->stage?&l_opening:&l_hold;
        cut(296-hint->w,185,hint->w+16,24,4,NIGHT);
        label(hint,304-hint->w,197,GOLD);
    } else if (f->wave==wave_count(f->stage) && f->next_wave-f->ticks<64) {
        cut(158,50,96,28,6,INK);
        center(&l_warning,206,64,(t/180)%2?GOLD:CORAL);
    }
}
static void skip_button(unsigned elapsed) {
    // Keep the keycap and its progress strip inside the rounded LCD edge.
    const int x=W-94, y=H-40;
    cut(x,y,80,28,5,INK);
    cut(x+4,y+3,34,18,3,GOLD);
    center(&l_ok_key,x+21,y+12,INK);
    center(&l_skip,x+58,y+12,PAPER);
    rect(x+6,y+23,68,2,STEEL);
    rect(x+6,y+23,68*elapsed/LOOP_MS,2,MINT);
}
void game_draw(const Game *g,int battery) {
    if (g->page==INTRO || g->page==SCENIC) {
        meadow_render(battery);
        if (g->page==INTRO) skip_button(g->elapsed);
        return;
    }
    if (g->page==HOME) title(g);
    else if (g->page==PLAY) battle(&g->flight,true);
    else {
        bool over_flight=g->page==PAUSE || (g->page==OPTIONS && g->parent==PAUSE);
        if (over_flight) battle(&g->flight,false);
        else valley_draw(g->flight.stage,(g->flight.ticks%50000)*TICK_MS,48,120);
        for (int y=0;y<H;++y) for (int x=0;x<W;++x)
            fb[y][x]=blend(fb[y][x],INK,2);
        switch (g->page) {
        case OPTIONS: settings(g); break;
        case GUIDE: guide(); break;
        case PAUSE: pause_menu(g); break;
        case REFIT: refit(g); break;
        case VICTORY: case DEFEAT: results(g); break;
        default: break;
        }
    }
    battery_icon(battery);
}
