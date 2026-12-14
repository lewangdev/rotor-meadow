#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "meadow.h"
#include "scene.h"

const unsigned sleep_seconds[BLANK_CHOICES]={30,60,120,300,0};

Settings settings_default(void) {
    return (Settings){.volume=50,.brightness=80,.timeout=1};
}
bool settings_valid(Settings s) {
    return s.volume<=100 && s.volume%10==0 && s.brightness>=10 && s.brightness<=100 &&
           s.brightness%10==0 && s.timeout<BLANK_CHOICES && s.best<=MAX_POINTS;
}
uint32_t settings_pack(Settings s) {
    return 0x01000000u | (s.timeout<<16) | (s.brightness<<8) | s.volume;
}
Settings settings_unpack(uint32_t packed,uint32_t best) {
    Settings s={.volume=(uint8_t)packed,.brightness=(uint8_t)(packed>>8),
                .timeout=(uint8_t)(packed>>16)};
    if ((packed>>24)!=1 || !settings_valid(s)) s=settings_default();
    if (best<=MAX_POINTS) s.best=best;
    return s;
}

void game_init(Game *g,Settings s) {
    *g=(Game){.page=INTRO,.config=settings_valid(s)?s:settings_default()};
    meadow_start();
}

// A busy frame still plays the most important event. Never queue missed shots.
static void cue(Game *g, Sound snd) {
    if (snd==SND_FIRE && g->cue!=SND_NONE) return;
    if (snd==SND_POP && g->cue>=SND_HURT) return;
    g->cue=snd;
}
Sound game_sound(Game *g) {
    Sound s=g->cue;
    g->cue=SND_NONE;
    return s;
}
static void page(Game *g,Page dest,int cursor) {
    g->page=dest;
    g->cursor=cursor;
    g->editing=false;
    g->idle=g->elapsed=g->debt=0;
    g->hold=g->repeat=0;
}
bool game_wake(Game *g) {
    g->idle=0;
    if (!g->asleep) return false;
    g->asleep=false;
    return true;
}
static void launch(Game *g,int stage) {
    Flight prev={0};
    const Flight *f=&g->flight;
    if (!stage) {
        g->record=false;
        prev.hp=prev.max_hp=5;
    } else {
        prev.max_hp=f->max_hp;
        prev.hp=clampi(f->hp+1,1,f->max_hp);
        prev.score=f->score;
        prev.kills=f->kills;
        prev.max_chain=f->max_chain;
        prev.burst=f->burst;
        prev.wing=f->wing;
    }
    prev.stage=stage;
    prev.lane=2;
    prev.y=lane_y(2);
    prev.power=MAX_POWER;
    prev.next_wave=75;
    g->flight=prev;
    page(g,PLAY,0);
    cue(g,SND_START);
}

static void effect(Flight *f,int x,int y,int kind) {
    Spark *p=f->fx;
    for (int i=1;i<MAX_FX;++i) if (f->fx[i].ttl<p->ttl) p=&f->fx[i];
    *p=(Spark){x,y,kind==0?7:19,kind};
}
static void save_score(Game *g) {
    if ((unsigned)g->flight.score>g->config.best) {
        g->config.best=g->flight.score;
        g->record=true;
    }
}
static void finish(Game *g,bool cleared) {
    Flight *f=&g->flight;
    f->cleared=cleared;
    f->end=cleared?64:45;
    f->beam=0;
    memset(f->orbs,0,sizeof f->orbs);
    memset(f->bolts,0,sizeof f->bolts);
    if (cleared) {
        f->score+=500*(f->stage+1)+100*f->hp;
        cue(g,f->stage==STAGES-1?SND_WIN:SND_CLEAR);
    } else {
        effect(f,PLAYER_X,f->y,1);
        cue(g,SND_LOSS);
    }
    save_score(g);
}
static void hurt(Game *g) {
    Flight *f=&g->flight;
    if (f->invincible || f->end) return;
    f->invincible=85;
    f->hit=12;
    f->chain_time=f->chain=0;
    effect(f,PLAYER_X,f->y,1);
    cue(g,SND_HURT);
    if (--f->hp==0) finish(g,false);
}
static void add_power(Flight *f,int n) { f->power=clampi(f->power+n,0,MAX_POWER); }
static void strike(Game *g,Foe *e,int damage) {
    Flight *f=&g->flight;
    if (!e->hp || f->end) return;
    e->flash=4;
    if ((e->hp-=damage)>0) {
        effect(f,e->x-(e->kind>=3?21:8),e->y,0);
        return;
    }
    e->hp=0;
    effect(f,e->x,e->y,1);
    ++f->kills;
    f->chain=clampi(f->chain+1,1,9);
    f->chain_time=145;
    if (f->chain>f->max_chain) f->max_chain=f->chain;
    f->score+=(e->kind>=3?1000:100+e->kind*50)*f->chain;
    add_power(f,6);
    if (e->kind>=3) {
        finish(g,true);
        return;
    }
    if (f->kills%4==0) {
        for (int i=0;i<MAX_DROP;++i) if (!f->items[i].type) {
            f->items[i]=(Drop){e->x,e->y,f->kills%8==0?2:1};
            break;
        }
    }
    cue(g,SND_POP);
}
static void pulse(Game *g) {
    Flight *f=&g->flight;
    if (f->power<MAX_POWER) { f->dry=22; return; }
    f->power=0;
    f->pulse=26;
    f->pulse_y=f->y;
    if (f->invincible<70) f->invincible=70;
    f->beam=0;
    memset(f->orbs,0,sizeof f->orbs);
    cue(g,SND_PULSE);
    for (int i=MAX_FOES-1;i>=0;--i) {
        Foe *e=&f->foes[i];
        if (e->x<=320) strike(g,e,i?4:6);
    }
}

static void move(Flight *f,int direction) {
    f->lane=clampi(f->lane+direction,0,LANES-1);
}
void game_release(Game *g,Action a) {
    if ((a==KEY_UP && g->hold==-1) || (a==KEY_DOWN && g->hold==1))
        g->hold=g->repeat=0;
}
static void options(Game *g,Action a,int d) {
    Settings *s=&g->config;
    if (a==KEY_HOLD || (a==KEY_OK && g->cursor==3)) {
        page(g,g->parent,g->parent==HOME?3:1);
    } else if (a==KEY_OK) {
        g->editing=!g->editing;
    } else if (!g->editing) {
        g->cursor=(g->cursor+d+4)%4;
    } else if (!g->cursor) {
        s->volume=clampi(s->volume-d*10,0,100);
    } else if (g->cursor==1) {
        s->brightness=clampi(s->brightness-d*10,10,100);
    } else {
        s->timeout=(s->timeout-d+BLANK_CHOICES)%BLANK_CHOICES;
    }
}
void game_action(Game *g,Action a) {
    if (game_wake(g)) return;
    int d=a==KEY_UP?-1:a==KEY_DOWN?1:0;
    Flight *f=&g->flight;
    if (g->page==INTRO) {
        if (a==KEY_OK || a==KEY_HOLD) page(g,HOME,0);
        return;
    }
    if (g->page==SCENIC) {
        if (a==KEY_HOLD) page(g,HOME,2);
        else meadow_action(a);
        return;
    }
    if (g->page==PLAY) {
        if (f->end) return;
        if (d) {
            move(f,d);
            g->hold=d;
            g->repeat=17;
        } else if (a==KEY_OK) pulse(g);
        else { page(g,PAUSE,0); cue(g,SND_SELECT); }
        return;
    }
    cue(g,d?SND_MOVE:SND_SELECT);
    if (g->page==OPTIONS) { options(g,a,d); return; }
    if (g->page==GUIDE) { page(g,HOME,a==KEY_OK?0:1); return; }
    if (d) {
        int count=g->page==HOME?4:g->page==PAUSE||g->page==REFIT?3:2;
        g->cursor=(g->cursor+d+count)%count;
        return;
    }
    if (a==KEY_HOLD) {
        if (g->page==PAUSE) page(g,PLAY,0);
        else if (g->page==VICTORY || g->page==DEFEAT) page(g,HOME,0);
        return;
    }
    switch(g->page) {
    case HOME:
        if (!g->cursor) launch(g,0);
        else if (g->cursor==1) page(g,GUIDE,0);
        else if (g->cursor==2) { meadow_start(); page(g,SCENIC,0); }
        else { g->parent=HOME; page(g,OPTIONS,0); }
        break;
    case PAUSE:
        if (!g->cursor) page(g,PLAY,0);
        else if (g->cursor==1) { g->parent=PAUSE; page(g,OPTIONS,0); }
        else page(g,HOME,0);
        break;
    case REFIT:
        if (!g->cursor) ++f->burst;
        else if (g->cursor==1) ++f->wing;
        else { f->max_hp+=2; f->hp=f->max_hp; }
        launch(g,f->stage+1);
        break;
    case DEFEAT: case VICTORY:
        if (!g->cursor) launch(g,0);
        else page(g,HOME,0);
        break;
    default: break;
    }
}

// Formation lanes are authored, not rolled at spawn time. The first pass
// teaches aiming, the second weaves between lanes, the third adds crossfire.
int wave_count(int stage) { return 11+stage*3; }
static void spawn(Flight *f,int kind,int lane,int gap) {
    static const int hull[]={1,2,4,32,43,56};
    for (int i=kind>=3?0:1;i<MAX_FOES;++i) {
        Foe *e=&f->foes[i];
        if (e->hp) continue;
        *e=(Foe){.kind=kind,.lane=lane,.x=334+gap,.y=lane_y(lane),
                 .hp=hull[kind],.max_hp=hull[kind]};
        return;
    }
}
static void formation(Game *g) {
    Flight *f=&g->flight;
    if (f->ticks<f->next_wave || f->wave>wave_count(f->stage)) return;
    int n=f->wave++;
    if (n==wave_count(f->stage)) {
        spawn(f,3+f->stage,2,0);
        cue(g,SND_BOSS);
        return;
    }
    static const uint8_t lanes[]={2,1,3,2,0,4,1,3,2,0,3,1,4,0,2,3,1};
    int lane=(lanes[n]+2*f->stage)%LANES;
    int kind=(n<3 && !f->stage)?0:(n+f->stage)%3;
    spawn(f,kind,lane,0);
    if (n>=2 && (n%2==0 || f->stage>0))
        spawn(f,(f->stage==2 && n%2)?1:0,(lane+2)%LANES,26);
    if (n%4==3) spawn(f,0,(lane+4)%LANES,54);
    f->next_wave+=(92-10*f->stage)+(n%4==3?25:0);
    if (f->wave==wave_count(f->stage)) f->next_wave+=125;
}

static void shoot(Bolt *pool,int count,int x,int y,int dx,int dy) {
    for (int i=0;i<count;++i) if (!pool[i].dx) {
        pool[i]=(Bolt){x*8,y*8,dx,dy};
        return;
    }
}
static void blast(Flight *f,const Foe *e,int n,int aim) {
    int vel=17+f->stage*3;
    int slope=aim?clampi((f->y-e->y)*vel/(e->x-PLAYER_X),-12,12):0;
    for (int k=-n;k<=n;++k)
        shoot(f->orbs,MAX_ORBS,e->x-(e->kind>=3?25:10),e->y,-vel,slope+5*k);
}
static void enemies(Game *g) {
    Flight *f=&g->flight;
    for (int i=0;i<MAX_FOES;++i) {
        Foe *e=&f->foes[i];
        if (!e->hp) continue;
        int age=++e->age;
        if (e->flash) --e->flash;
        if (i==0) {
            if (e->x>265) { e->x-=2; continue; }
            // Lock the marked stripe for over a second before it fires.
            // A pulse can cancel the stripe throughout its warning window.
            const int period=224-22*f->stage;
            int phase=(age-35)%period;
            bool enraged=2*e->hp<=e->max_hp;
            if (!f->beam) {
                e->y=120+((wave(age*(3+f->stage))*69)>>10);
                e->x=254+((wave(age*5+200)*10)>>10);
            }
            if (phase==30 || phase==83) {
                int fan=f->stage+(enraged?1:0);
                blast(f,e,fan,(phase==30 || f->stage==2));
            }
            if (phase==111) {
                f->beam_y=f->y;
                f->beam=66;
            }
            if (f->beam>0 && --f->beam>0 && f->beam<=13 &&
                abs(f->y-f->beam_y)<13) hurt(g);
            if (f->end) return;
            continue;
        }
        if (e->kind==0) {
            e->x-=2+(f->stage==2 || age%2==0);
        } else if (e->kind==1) {
            e->x-=2;
            e->y=clampi(lane_y(e->lane)+((wave(age*9)*23)>>10),40,200);
            if (age==50) blast(f,e,0,1);
        } else {
            e->x-=1+(age%3==0);
            if (age==65 || (age==110 && f->stage>0)) blast(f,e,1,0);
        }
        if (e->x < -20) e->hp=0;
        if (abs(e->x-PLAYER_X)<19 && abs(e->y-f->y)<14) {
            e->hp=0;
            hurt(g);
            if (f->end) return;
        }
    }
}
static bool advance(Bolt *b) {
    if (!b->dx) return false;
    b->x+=b->dx; b->y+=b->dy;
    if (b->x<0 || b->x>=320*8 || b->y<24*8 || b->y>214*8) b->dx=0;
    return b->dx!=0;
}
static void projectiles(Game *g) {
    Flight *f=&g->flight;
    if (f->reload>0) --f->reload;
    if (!f->reload && f->ticks>=48) {
        f->reload=9-2*f->burst;
        shoot(f->bolts,MAX_BOLTS,PLAYER_X+16,f->y,55,0);
        for (int i=0;i<f->wing;++i) {
            int sign=(f->wing==2?i:f->y>120)?-1:1;
            shoot(f->bolts,MAX_BOLTS,PLAYER_X-2,f->y+sign*10,55,0);
        }
        cue(g,SND_FIRE);
    }
    for (int i=0;i<MAX_BOLTS;++i) {
        Bolt *b=&f->bolts[i];
        if (!advance(b)) continue;
        for (int j=0;j<MAX_FOES;++j) {
            Foe *e=&f->foes[j];
            if (!e->hp || abs(e->x-b->x/8)>(j?14:28) ||
                abs(e->y-b->y/8)>(j?11:25)) continue;
            b->dx=0;
            strike(g,e,1);
            if (f->end) return;
            break;
        }
    }
    for (int i=0;i<MAX_ORBS;++i) {
        Bolt *b=&f->orbs[i];
        if (!advance(b)) continue;
        if (abs(b->x/8-PLAYER_X)<9 && abs(b->y/8-f->y)<8) {
            b->dx=0;
            hurt(g);
            if (f->end) return;
        }
    }
}
static void pickups(Game *g) {
    Flight *f=&g->flight;
    for (int i=0;i<MAX_DROP;++i) {
        Drop *p=&f->items[i];
        if (!p->type) continue;
        p->x-=2;
        if (p->x<-8) p->type=0;
        if (abs(p->x-PLAYER_X)<20 && abs(p->y-f->y)<22) {
            if (p->type==2 && f->hp<f->max_hp) ++f->hp;
            else add_power(f,35);
            effect(f,p->x,p->y,2);
            p->type=0;
            f->score+=100;
            cue(g,SND_POWER);
        }
    }
}

static void tick(Game *g) {
    Flight *f=&g->flight;
    ++f->ticks;
    for (int i=0;i<MAX_FX;++i) if (f->fx[i].ttl) --f->fx[i].ttl;
    if (f->hit) --f->hit;
    if (f->pulse) --f->pulse;
    if (f->end) {
        if (f->cleared && f->end>30 && f->end%5==0)
            effect(f,240+f->end%7*6,f->foes[0].y+(f->end%9-4)*5,1);
        if (!--f->end) page(g,!f->cleared?DEFEAT:f->stage==STAGES-1?VICTORY:REFIT,0);
        return;
    }
    if (g->repeat && !--g->repeat) {
        move(f,g->hold);
        g->repeat=9;
    }
    int dy=lane_y(f->lane)-f->y;
    f->bank=(dy>0)-(dy<0);
    f->y+=clampi(dy,-6,6);
    // 50 Hz damped follow with a little wing rebound on level-off.
    // The visuals never feed back into aim, collision timing or lane travel.
    int turn=f->bank*24*256;
    f->roll_speed+=(turn-f->roll)/7-f->roll_speed/2;
    f->roll=clampi(f->roll+f->roll_speed,-26*256,26*256);
    f->camera_y+=((120-f->y)*58-f->camera_y)/6;
    if (f->invincible) --f->invincible;
    if (f->dry) --f->dry;
    if (f->chain_time && !--f->chain_time) f->chain=0;
    if (f->ticks%7==0) add_power(f,1);
    formation(g);
    enemies(g);
    if (f->end) return;
    pickups(g);
    projectiles(g);
}
void game_step(Game *g,unsigned ms) {
    if (g->asleep) return;
    unsigned limit=sleep_seconds[g->config.timeout]*1000;
    if (limit && !is_running(g)) {
        if (ms>=limit-g->idle) {
            g->asleep=true;
            g->cue=SND_NONE;
            return;
        }
        g->idle+=ms;
    }
    // Stop before the cinematic's looping clock wraps to the first shot.
    if (g->page==INTRO && ms>=LOOP_MS-g->elapsed) {
        page(g,HOME,0);
        return;
    }
    g->elapsed=(g->elapsed+ms%600000)%600000;
    if (g->page==INTRO || g->page==SCENIC) meadow_step(ms);
    if (g->page!=PLAY) return;
    // Bound catch-up after a debugger stop or a very long I/O stall.
    g->debt+=ms>200?200:ms;
    while (g->debt>=TICK_MS && g->page==PLAY) {
        g->debt-=TICK_MS;
        tick(g);
    }
}
