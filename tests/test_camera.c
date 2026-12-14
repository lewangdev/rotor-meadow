// Exercise actual wing projection and the same input paths as the device.
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "camera.h"
#include "paint.h"
#include "meadow.h"

static int released;
static uint16_t previous[H][W];
static void verify_strip(int end) {
    assert(end==released+12 && end<=H);
    assert(!memcmp(previous[released],fb[released],12*sizeof fb[0]));
    released=end;
}
static void check_frame(const Game *g) {
    // Model the display holding one strip up until the completion callback.
    memcpy(previous,fb,sizeof fb);
    released=0;
    scene_sync=verify_strip;
    game_draw(g,79);
    assert(released==H);
    scene_sync=NULL;
    memcpy(previous,fb,sizeof fb);
    memset(fb,0xff,sizeof fb);
    game_draw(g,79);
    assert(!memcmp(previous,fb,sizeof fb));
}

// Compare with the clean cinematic and check the projected aircraft, including
// blades, against the skip button's entire bounding box at the target LCD rate.
static void test_intro(void) {
    enum { left=W-94, top=H-40, width=80, height=28 };
    Game g;
    game_init(&g,settings_default());
    for (int i=0;i<LOOP_MS*30/1000;++i) {
        int t=i*1000/30;
        assert(g.page==INTRO && g.elapsed==(unsigned)t);
        Shot s;
        scene_at(&s,t);
        zx=s.x-ZW/2;
        zy=s.y-133;
        memset(zbuf,0,sizeof zbuf);
        memset(fb,0,sizeof fb);
        airframe(&s);
        for (int y=top;y<top+height;++y)
            for (int x=left;x<left+width;++x) assert(!fb[y][x]);

        game_draw(&g,10);
        memcpy(previous,fb,sizeof fb);
        meadow_render(10);
        int changed=0;
        for (int y=0;y<H;++y) for (int x=0;x<W;++x) {
            if (previous[y][x]==fb[y][x]) continue;
            assert(x>=left && x<left+width && y>=top && y<top+height);
            ++changed;
        }
        assert(changed>width*height/2);
        game_step(&g,(i+1)*1000/30-t);
    }
    assert(g.page==HOME && !g.cursor);
    puts("Intro: 780 frames, skip overlay, aircraft clearance and automatic exit: PASS");
}

// The display retains everything outside the live rectangle. A moving area
// reconstructed on top of the last frame must match a fresh full menu.
static void test_menu(void) {
    Game g;
    game_init(&g,settings_default());
    game_action(&g,KEY_OK);
    assert(g.page==HOME);
    game_draw(&g,76);
    unsigned seed=135;
    for(int i=0;i<760;++i) {
        game_step(&g,33);
        seed=seed*1664525u+1013904223u;
        int roll=(i&1)?22:-22, pitch=(i&2)?13:-13, yaw=(i&4)?16:-16;
        if(i>=480) {
            roll=(int)(seed%45)-22;
            pitch=(int)((seed>>8)%27)-13;
            yaw=(int)((seed>>16)%33)-16;
        }
        g.pose=(MenuPose){roll,pitch,yaw};
        memcpy(previous,fb,sizeof fb);
        memset(zbuf,0xff,sizeof zbuf);
        menu_update(&g);
        for(int y=0;y<H;++y) {
            int n=(y<MENU_Y || y>=MENU_Y+MENU_H)?W:MENU_X;
            assert(!memcmp(fb[y],previous[y],n*sizeof(uint16_t)));
        }
        memcpy(previous,fb,sizeof fb);
        game_draw(&g,76);
        assert(!memcmp(fb,previous,sizeof fb));
    }
    puts("Menu: tilt extremes and partial LCD updates match full frames: PASS");
}

static void test_flight(int stage) {
    Game g;
    game_init(&g,settings_default());
    game_action(&g,KEY_OK); // Skip intro.
    game_action(&g,KEY_OK);
    Flight *f=&g.flight;
    f->stage=stage;
    f->invincible=5000;
    unsigned lanes=0;
    for (int i=0;i<1600;++i) {
        if (i%14==2) {
            Action a=(i/14)%8<4 ? KEY_DOWN:KEY_UP;
            game_action(&g,a);
            game_release(&g,a);
        }
        game_step(&g,TICK_MS);
        assert(g.page==PLAY);
        Camera c=chase_view(f);
        Pursuit jet=pursuit(&c,f);
        assert(jet.plane.yaw>=0 && jet.plane.yaw<1024);
        assert(jet.plane.tilt>=0 && jet.plane.tilt<=48);
        for (int x=PLAYER_X;x<=320;x+=32) {
            Projected a=project_point(&c,x,44), b=project_point(&c,x,196);
            assert(a.y>=24 && b.y<216 && a.scale<b.scale);
            assert(b.y-a.y>75);
        }
        Projected player=project_point(&c,PLAYER_X,f->y);
        if (i>47 && !f->cleared) {
            assert(player.x==jet.view.x && player.y==jet.view.y);
            assert(player.y>=76 && player.y<=154);
        }
        lanes|=1u<<f->lane;
        if (i%51==0) check_frame(&g);
        if (f->cleared) continue;
        memset(fb,0,sizeof fb);
        combat_airframe(&jet.plane,jet.view.scale,jet.pitch,false);
        assert(fb[jet.view.y][jet.view.x]);
        for (int y=0;y<H;++y) if (y<24 || y>=216)
            for (int x=0;x<W;++x) assert(!fb[y][x]);
    }
    assert(lanes==(1u<<LANES)-1);
    f->cleared=true;
    for (int n=64;n>0;--n) {
        f->end=n;
        check_frame(&g);
    }
}
int main(void) {
    test_intro();
    test_menu();
    for (int stage=0;stage<STAGES;++stage) test_flight(stage);
    puts("Camera, chase poses, HUD clearance, DMA ownership and fly-off: PASS");
    return 0;
}
