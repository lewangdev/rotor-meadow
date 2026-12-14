// Deterministic rules tests. Use normal input for page transitions, and inject
// contacts at the edge of one simulation step to isolate individual outcomes.
#include <assert.h>
#include <stdio.h>
#include "game.h"
#include "meadow.h"
#include "scene.h"

static void tap(Game *g, Action key) {
    game_action(g,key);
    game_release(g,key);
}

static void advance(Game *g,int ticks) {
    for (int i=0;i<ticks;++i) game_step(g,TICK_MS);
}

static void intro(void) {
    Game g;
    Settings s={.volume=0,.brightness=30,.timeout=0,.best=4321};
    game_init(&g,s);
    assert(g.page==INTRO && is_running(&g) && !g.elapsed && !meadow_paused());
    tap(&g,KEY_UP);
    tap(&g,KEY_DOWN);
    game_step(&g,LOOP_MS-1);
    assert(g.page==INTRO && !g.asleep && !g.idle && !g.hold && g.elapsed==LOOP_MS-1);
    game_step(&g,1);
    assert(g.page==HOME && !g.cursor && !g.elapsed && !g.idle && !g.asleep);
    assert(settings_pack(g.config)==settings_pack(s) && g.config.best==s.best);
    game_step(&g,30000);
    assert(g.asleep && g.page==HOME);
    tap(&g,KEY_OK);
    assert(g.page==HOME && !g.asleep);
    for (int i=0;i<2;++i) {
        game_init(&g,s);
        game_step(&g,i?LOOP_MS-1:0);
        tap(&g,i?KEY_HOLD:KEY_OK);
        assert(g.page==HOME && !g.cursor && !g.elapsed && !g.hold && !g.flight.ticks);
        game_step(&g,LOOP_MS);
        assert(g.page==HOME && !g.asleep);
        tap(&g,KEY_OK);
        assert(g.page==PLAY);
    }
    game_init(&g,s);
    game_step(&g,100);
    game_step(&g,UINT32_MAX);
    assert(g.page==HOME && !g.elapsed && !g.asleep);
}

static void home(Game *g) {
    game_init(g,settings_default());
    tap(g,KEY_OK);
    assert(g->page==HOME && !g->cursor);
}
static void start(Game *g) {
    home(g);
    tap(g,KEY_OK);
    assert(g->page==PLAY && !g->asleep && is_running(g));
    assert(game_sound(g)==SND_START && game_sound(g)==SND_NONE);
    assert(g->flight.stage==0 && g->flight.hp==g->flight.max_hp);
}

static void settings(void) {
    for (int v=0;v<=100;v+=10)
        for (int b=10;b<=100;b+=10)
            for (int t=0;t<BLANK_CHOICES;++t) {
                Settings s={.volume=v,.brightness=b,.timeout=t,.best=MAX_POINTS};
                assert(settings_valid(s));
                Settings r=settings_unpack(settings_pack(s),s.best);
                assert(r.volume==v && r.brightness==b && r.timeout==t && r.best==s.best);
            }
    Settings s=settings_default();
    const uint32_t invalid[]={0,UINT32_MAX,0x01000000,0x01005005,0x01ff500a};
    for (unsigned i=0;i<sizeof invalid/sizeof *invalid;++i) {
        Settings r=settings_unpack(invalid[i],300);
        assert(settings_pack(r)==settings_pack(s) && r.best==300);
    }
    assert(settings_unpack(settings_pack(s),MAX_POINTS+1).best==0);
    Game g;
    home(&g);
    tap(&g,KEY_UP);
    tap(&g,KEY_OK);
    assert(g.page==OPTIONS && !g.editing);
    tap(&g,KEY_OK);
    for (int i=0;i<12;++i) tap(&g,KEY_DOWN);
    assert(g.editing && !g.config.volume);
    for (int i=0;i<12;++i) tap(&g,KEY_UP);
    assert(g.config.volume==100);
    tap(&g,KEY_OK);
    tap(&g,KEY_DOWN);
    tap(&g,KEY_OK);
    for (int i=0;i<11;++i) tap(&g,KEY_DOWN);
    assert(g.config.brightness==10);
    tap(&g,KEY_OK);
    tap(&g,KEY_DOWN);
    tap(&g,KEY_OK);
    for (int i=0;i<BLANK_CHOICES;++i) {
        if (!sleep_seconds[g.config.timeout]) break;
        tap(&g,KEY_UP);
    }
    assert(!sleep_seconds[g.config.timeout]);
    tap(&g,KEY_OK);
    tap(&g,KEY_DOWN);
    tap(&g,KEY_OK);
    assert(g.page==HOME && g.cursor==3 && settings_valid(g.config));
    game_step(&g,600000);
    assert(!g.asleep);
}

static void navigation(void) {
    Game g;
    home(&g);
    tap(&g,KEY_DOWN);
    tap(&g,KEY_OK);
    assert(g.page==GUIDE);
    tap(&g,KEY_HOLD);
    assert(g.page==HOME && g.cursor==1);
    tap(&g,KEY_DOWN);
    tap(&g,KEY_OK);
    assert(g.page==SCENIC && is_running(&g) && !meadow_paused());
    game_step(&g,3*LOOP_MS+1);
    assert(g.page==SCENIC && !g.asleep && !meadow_paused());
    tap(&g,KEY_OK);
    assert(meadow_paused());
    tap(&g,KEY_HOLD);
    assert(g.page==HOME && g.cursor==2);
    start(&g);
    game_step(&g,TICK_MS-1);
    assert(!g.flight.ticks);
    game_step(&g,1);
    assert(g.flight.ticks==1);
    unsigned delay=1000*sleep_seconds[g.config.timeout];
    assert(delay>0);
    game_step(&g,delay);
    assert(!g.asleep && g.flight.ticks<=1+200/TICK_MS);
    int frozen=g.flight.ticks;
    tap(&g,KEY_HOLD);
    assert(g.page==PAUSE && !is_running(&g));
    tap(&g,KEY_DOWN);
    tap(&g,KEY_OK);
    assert(g.page==OPTIONS);
    game_step(&g,delay-1);
    assert(!g.asleep);
    game_step(&g,1);
    assert(g.asleep && game_sound(&g)==SND_NONE);
    tap(&g,KEY_OK); // Wake only, do not edit the selected setting.
    assert(!g.asleep && !g.editing && g.page==OPTIONS);
    tap(&g,KEY_HOLD);
    assert(g.page==PAUSE && g.cursor==1 && g.flight.ticks==frozen);
    tap(&g,KEY_HOLD);
    assert(g.page==PLAY);
    advance(&g,1);
    assert(g.flight.ticks==frozen+1);
    tap(&g,KEY_HOLD);
    tap(&g,KEY_UP);
    tap(&g,KEY_OK);
    assert(g.page==HOME);
}

static void lanes(void) {
    Game g;
    start(&g);
    Flight *f=&g.flight;
    assert(f->lane==2 && f->y==lane_y(2));
    game_action(&g,KEY_UP);
    advance(&g,32);
    game_release(&g,KEY_UP);
    assert(!g.hold && !g.repeat && f->lane==0 && f->y==lane_y(0));
    tap(&g,KEY_UP);
    assert(!f->lane);
    for (int i=1;i<LANES;++i) {
        tap(&g,KEY_DOWN);
        advance(&g,9);
        assert(f->lane==i && f->y==lane_y(i));
    }
    tap(&g,KEY_DOWN);
    assert(f->lane==LANES-1);
    assert(f->reload>0 && game_sound(&g)==SND_FIRE);
}

static void contact(Game *g) {
    Flight *f=&g->flight;
    f->orbs[0]=(Bolt){(PLAYER_X+1)*8,f->y*8,-8,0};
    advance(g,1);
}

static void combat(void) {
    Game g;
    start(&g);
    Flight *f=&g.flight;
    int hull=f->hp;
    f->chain=3;
    f->chain_time=20;
    contact(&g);
    assert(f->hp==hull-1 && !f->chain && f->invincible && game_sound(&g)==SND_HURT);
    contact(&g);
    assert(f->hp==hull-1);
    f->items[0]=(Drop){PLAYER_X,f->y,2};
    advance(&g,1);
    assert(f->hp==hull && !f->items[0].type && game_sound(&g)==SND_POWER);

    f->orbs[2]=(Bolt){180*8,80*8,-8,0};
    f->beam=40;
    f->foes[1]=(Foe){.hp=1,.x=220,.y=80};
    f->foes[2]=(Foe){.hp=1,.x=228,.y=120};
    f->foes[3]=(Foe){.hp=1,.x=360,.y=160};
    tap(&g,KEY_OK);
    assert(f->pulse && f->invincible && f->power<MAX_POWER && !f->beam);
    assert(!f->orbs[2].dx && f->foes[3].hp==1);
    assert(f->kills==2 && f->chain==2 && f->max_chain==2 && game_sound(&g)==SND_PULSE);
    int power=f->power;
    tap(&g,KEY_OK);
    assert(f->dry && f->power==power && game_sound(&g)==SND_NONE);
    f->items[0]=(Drop){PLAYER_X,f->y,1};
    advance(&g,1);
    assert(f->power>power && f->power<=MAX_POWER);
    f->hp=1;
    f->invincible=0;
    contact(&g);
    assert(f->end && !f->hp && game_sound(&g)==SND_LOSS && g.record);
    uint32_t best=(uint32_t)f->score;
    assert(best>0 && g.config.best==best);
    tap(&g,KEY_HOLD);
    assert(g.page==PLAY);
    advance(&g,f->end);
    assert(g.page==DEFEAT);
    tap(&g,KEY_OK);
    assert(g.page==PLAY && f->hp==hull && !f->score && !g.record && g.config.best==best);
}

static void campaign(void) {
    for (int choice=0;choice<3;++choice) {
        Game g;
        start(&g);
        Flight *f=&g.flight;
        int hull=f->max_hp;
        for (int i=0;i<STAGES;++i) {
            assert(g.page==PLAY && f->stage==i && f->power==MAX_POWER);
            f->wave=wave_count(i);
            f->next_wave=1;
            advance(&g,1);
            Foe *boss=&f->foes[0];
            assert(boss->hp>0 && game_sound(&g)==SND_BOSS);
            boss->hp=1;
            boss->x=250;
            tap(&g,KEY_OK);
            bool final=i==STAGES-1;
            assert(f->end && f->cleared && !boss->hp && f->kills==i+1);
            assert(game_sound(&g)==(final ? SND_WIN : SND_CLEAR));
            advance(&g,f->end);
            assert(g.config.best==(uint32_t)f->score && g.record);
            if (final) break;
            assert(g.page==REFIT);
            int score=f->score;
            for (int j=0;j<choice;++j) tap(&g,KEY_DOWN);
            tap(&g,KEY_OK);
            assert(f->score==score && f->hp==f->max_hp);
            assert(f->burst==(choice==0 ? i+1 : 0));
            assert(f->wing==(choice==1 ? i+1 : 0));
            assert(f->max_hp==hull+(choice==2 ? (i+1)*2 : 0));
        }
        assert(g.page==VICTORY);
        tap(&g,KEY_OK);
        assert(g.page==PLAY && !f->burst && !f->wing && f->hp==hull && !f->score);
    }
}

// Vary frame timing, held directions and menu events with a repeatable seed.
static void mixed_input(void) {
    Game g;
    start(&g);
    uint32_t seed=0xdefacedu;
    for (int i=0;i<30000;++i) {
        seed=1664525u*seed+1013904223u;
        Action a=(Action)(KEY_UP+(seed>>30));
        if ((seed&31)<(g.page==PLAY ? 1 : 12)) game_action(&g,a);
        if (seed&64) game_release(&g,a);
        game_step(&g,(seed>>16)%85);
        assert(settings_valid(g.config) && g.debt<TICK_MS);
        assert(g.page>=HOME && g.page<=VICTORY && g.cursor>=0 && g.cursor<4);
        assert(g.cue>=SND_NONE && g.cue<SND_COUNT);
        (void)game_sound(&g);
        const Flight *f=&g.flight;
        assert(f->stage>=0 && f->stage<STAGES && f->lane>=0 && f->lane<LANES);
        assert(f->y>=lane_y(0) && f->y<=lane_y(LANES-1));
        assert(f->hp>=0 && f->hp<=f->max_hp && f->power>=0 && f->power<=MAX_POWER);
        assert(f->score>=0 && f->score<=MAX_POINTS);
    }
}

int main(void) {
    intro();
    settings();
    navigation();
    lanes();
    combat();
    campaign();
    mixed_input();
    puts("Arcade game tests passed");
    return 0;
}
