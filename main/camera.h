#pragma once
#include "game.h"
#include "scene.h"
#include "valley.h"

// Only rendering uses this transform. The input, physics and five collision
// lanes remain in their original coordinates. Near lanes spread apart and
// the course recedes to the upper right. One yaw unit = 1/1024 turn.
typedef struct {
    int slope, track, center;
} Camera;
typedef struct { int x,y,scale; } Projected;

static inline Camera chase_view(const Flight *f) {
    int clock=f->ticks%50000;
    // Keep both rotor disks clear of the status strips. The target lane
    // contributes immediately, the camera spring eases out the last few px.
    int center=121+wave(clock*3)/445;
    int track=(120-f->y)/6+f->camera_y/768-5;
    int base=center+(((f->y-120)*752+512)>>10);
    return (Camera){
        .slope=-114+wave(clock*2+f->stage*219)/63,
        .track=clampi(track,76-base,154-base),
        .center=center,
    };
}

static inline Projected project_point(const Camera *c,int x,int y) {
    int ahead=x-PLAYER_X, side=y-120;
    int zoom=752-ahead*2/3;
    int track=c->track*clampi(262-ahead,0,262)/262;
    return (Projected){
        .x=67+((ahead*964+side*135+512)>>10),
        .y=c->center+track+((side*zoom+ahead*c->slope+512)>>10),
        .scale=clampi(1192-ahead+side,850,1350)
    };
}

static inline int smooth(int v,int from,int to) {
    int a=clampi(v-from,0,to-from)*256/(to-from);
    return (a*a*(768-2*a)+32768)>>16;
}

typedef struct {
    ValleyView view;
    Shot plane;
    int pitch;
} Pursuit;
static inline Pursuit pursuit(const Camera *c,const Flight *f) {
    int ticks=f->ticks, t=(ticks%50000)*TICK_MS;
    int roll=f->roll/256;
    int enter=256-smooth(ticks,4,47);
    int exit=f->cleared?smooth(64-f->end,0,64):0;
    int altitude=256-smooth(ticks,0,35);
    Projected p=project_point(c,PLAYER_X,f->y);
    int lift=25-(altitude*21>>8)+wave(t/3)/440+(exit*13>>8);
    // During takeoff the camera pulls back and the nacelles tip forward.
    // At the exit the craft climbs, rolls away and disappears up-course.
    int x=p.x+((139-p.x)*enter>>8)+(exit*340>>8);
    int y=p.y+((141-p.y)*enter>>8)-(exit*84>>8);
    int zoom=clampi(790+f->y-120+((260*enter-240*exit)>>8),500,1040);
    int yaw=(1024+c->slope/4+(120-f->y)/4+roll*2+wave(t/5)/153+
             ((enter*155-exit*96)>>8))&1023;
    int bank=clampi(-roll+wave(t/4)/360-((exit*20)>>8),-27,27);
    int tilt=clampi(40+(wave(t/3)/215)-(enter*38>>8),0,48);
    ValleyView v={f->hp?x:-200,y,zoom,yaw,lift,c->track,c->slope,
                  256-(altitude*110>>8)};
    Shot s={.x=x,.y=y+(12*zoom>>10),.yaw=yaw,.bank=bank,.blade=(t*2+t/7)&1023,
            .tilt=tilt,.time=t%LOOP_MS,.spread=256};
    return (Pursuit){v,s,-roll/4+wave(t/3+250)/470+(exit*9>>8)};
}
