// Reproducible button-only playthrough. Neither state nor score are patched.
// Output is the actual framebuffer and mixer stream, independent of LCD timing.
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "game.h"
#include "paint.h"
#include "panel.h"
#include "scene.h"

static Game g;
static FILE *audio;
static int frames;
static void tap(Action a) {
    game_action(&g,a);
    game_release(&g,a);
}
static void frame(void) {
    game_draw(&g,79);
    for (int i=0;i<H;i+=PANEL_ROWS) panel_mask(fb,i,30);
}
static void record(int ms) {
    for (int i=0;i<ms/20;++i) {
        game_step(&g,20);
        Sound s=game_sound(&g);
        if (!audio) continue;
        sound_play(s);
        int16_t pcm[320];
        sound_render(pcm,320);
        if (fwrite(pcm,sizeof *pcm,320,audio)!=320) exit(2);
        if (frames++%2==0) {
            frame();
            if (fwrite(fb,sizeof fb,1,stdout)!=1) exit(2);
        }
    }
}
static void reset(void) {
    game_init(&g,settings_default());
    tap(KEY_OK); // Skip the intro in gameplay captures.
    assert(g.page==HOME);
    sound_start(86);
}
static int lane_value(const Flight *f,int lane) {
    int y=lane_y(lane);
    int score=lane==f->lane?5:-4*abs(f->lane-lane);
    if (f->beam && abs(f->beam_y-y)<14) score-=210;
    for (int i=0;i<MAX_ORBS;++i) {
        const Bolt *b=f->orbs+i;
        if (!b->dx || b->x/8<PLAYER_X-9) continue;
        int eta=(b->x-PLAYER_X*8)/(-b->dx);
        if (eta<=24 && eta>0 && abs(y-(b->y+eta*b->dy)/8)<11) score-=150;
    }
    for (int i=0;i<MAX_DROP;++i) {
        const Drop *p=f->items+i;
        if (p->type && p->x>=PLAYER_X-8 && p->x<123 && abs(p->y-y)<20)
            score+=p->type==2 && f->hp<f->max_hp?45:9;
    }
    for (int i=1;i<MAX_FOES;++i) {
        const Foe *e=f->foes+i;
        if (!e->hp || e->x<PLAYER_X-10 || abs(e->y-y)>23) continue;
        score+=e->x<101?-65:40-e->x/12;
    }
    const Foe *boss=f->foes;
    if (boss->hp) {
        int pos=boss->y;
        if (boss->age>35 && !f->beam) {
            pos=120+wave((boss->age+28)*(3+f->stage))*69/1024;
        }
        score-=abs(y-pos);
    }
    return score;
}
static void pilot(void) {
    const Flight *f=&g.flight;
    if (f->end || f->ticks<70) return;
    int n=0;
    for (int i=1;i<MAX_FOES;++i) n+=f->foes[i].hp>0 && f->foes[i].x<305;
    if (f->power==MAX_POWER && (n>=3 || (f->foes[0].hp && f->foes[0].x<300))) {
        tap(KEY_OK);
        return;
    }
    int best=f->lane;
    for (int i=0;i<LANES;++i)
        if (lane_value(f,i)>lane_value(f,best)) best=i;
    if (best!=f->lane) tap(best<f->lane?KEY_UP:KEY_DOWN);
}
static void log_page(void) {
    const Flight *f=&g.flight;
    fprintf(stderr,"Page %d, stage %d, %.2f s, HP %d, score %d, kills %d, chain %d\n",
            g.page,1+f->stage,f->ticks*0.02,f->hp,f->score,f->kills,f->max_chain);
}
static void run(bool active) {
    reset();
    record(2200);
    tap(KEY_OK);
    int refits=0;
    for (int n=0;n<1000;++n) {
        if (g.page==REFIT) {
            log_page();
            record(1240);
            if (!refits) tap(KEY_DOWN);
            else if (g.flight.hp<=2) tap(KEY_UP);
            record(1080);
            tap(KEY_OK);
            ++refits;
        }
        if (g.page!=PLAY) break;
        if (active) pilot();
        record(320);
    }
    log_page();
    record(2400);
    if (active) {
        assert(refits==2 && g.page==VICTORY);
        assert(g.flight.score>0 && g.config.best==(unsigned)g.flight.score);
    } else assert(g.page==DEFEAT);
}
static void still(void) {
    frame();
    if (fwrite(fb,sizeof fb,1,stdout)!=1) exit(2);
}
static void intro(bool skip) {
    game_init(&g,settings_default());
    const int finish=skip?3200:LOOP_MS;
    for (int ms=0;ms<finish+1600;ms+=40) {
        if (skip && ms==finish) tap(KEY_OK);
        assert(g.page==(ms<finish?INTRO:HOME));
        still();
        game_step(&g,40);
    }
}
// A deterministic 40 Hz IMU trace sampled by a 25 fps host preview.
static void motion(void) {
    game_init(&g,settings_default());
    tap(KEY_OK);
    MenuMotionFilter filter={0};
    for(int t=0,tick=0;t<6400;t+=40) {
        while(tick<=t) {
            int a=clampi(tick-600,0,5100);
            int n=a*1024/2550;
            int16_t accel[]={-wave(n)*3,wave(n*2)*2,-7560};
            int16_t gyro[]={-wave(n*2+256)*3,-wave(n+256)*3,0};
            if(!a || a==5100) memset(gyro,0,sizeof gyro);
            if(a>=3140 && a<3430) gyro[2]=wave((a-3140)*3)*12;
            g.pose=menu_motion_sample(&filter,tick,accel,gyro);
            tick+=25;
        }
        still();
        game_step(&g,40);
    }
    assert(filter.ready);
}
static void screens(void) {
    reset();
    record(860); still();
    tap(KEY_DOWN); tap(KEY_OK); still();
    tap(KEY_OK); tap(KEY_UP); tap(KEY_OK); still();
    tap(KEY_DOWN); tap(KEY_OK); still();
    tap(KEY_HOLD); tap(KEY_DOWN); tap(KEY_OK);
    record(500); still();
    record(3200); tap(KEY_HOLD); still(); tap(KEY_HOLD);
    for (int j=0;j<3;++j) {
        int fight=0,boss=0,laser=0;
        for (int n=0;n<600 && g.page==PLAY;++n) {
            pilot(); record(320);
            const Flight *f=&g.flight;
            if (g.page!=PLAY) break;
            if ((!fight && f->wave>=4 && f->ticks>420 && ++fight) ||
                (!boss && f->foes[0].hp && f->foes[0].age>=118 && ++boss) ||
                (!laser && f->beam>13 && ++laser)) {
                still();
            }
        }
        log_page();
        still();
        if (g.page!=REFIT) break;
        if (!j) tap(KEY_DOWN);
        tap(KEY_OK);
    }
}
int main(int argc,char **argv) {
    if (argc>1 && !strcmp(argv[1],"motion")) { motion(); return 0; }
    if (argc>1 && !strcmp(argv[1],"intro")) { intro(false); return 0; }
    if (argc>1 && !strcmp(argv[1],"skip")) { intro(true); return 0; }
    if (argc>1 && !strcmp(argv[1],"screens")) { screens(); return 0; }
    if (argc>1) {
        audio=fopen(argv[1],"wb");
        if (!audio) return 1;
    }
    if (!audio) run(false);
    run(true);
    if (audio) fclose(audio);
    return 0;
}
