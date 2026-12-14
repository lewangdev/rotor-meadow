#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include "menu_motion.h"

static const int16_t flat[3]={0,0,-8192}, quiet[3]={0,0,0};
static bool neutral(MenuPose p) {
    return !p.roll && !p.pitch && !p.yaw;
}

static MenuPose sample(MenuMotionFilter *f, const int16_t a[3], const int16_t w[3], int count) {
    MenuPose p={0};
    while (count--) {
        p=menu_motion_sample(f,f->last_ms+25,a,w);
        assert(abs(p.roll)<=22 && abs(p.pitch)<=13 && abs(p.yaw)<=16);
    }
    return p;
}
static void calibration(void) {
    MenuMotionFilter f={.last_ms=UINT32_MAX-120};
    const int16_t tilted[]={1000,-4000,-7070}, bias[]={350,-150,600};
    const int16_t wobble[]={0,6400,0};
    assert(neutral(sample(&f,tilted,wobble,20)) && !f.ready);
    assert(neutral(sample(&f,tilted,bias,10)) && f.ready);
    assert(neutral(sample(&f,tilted,bias,600)));
    for (int i=0;i<100;++i) {
        int jitter=i%2?75:-75;
        int16_t a[]={1000+jitter,-4000-jitter,-7070};
        int16_t w[]={350-jitter,-150,600+jitter};
        assert(neutral(sample(&f,a,w,1)));
    }
    // Reacquire after a bus outage without applying yesterday's pose.
    assert(neutral(menu_motion_sample(&f,f.last_ms+500,flat,quiet)) && !f.ready);
    assert(neutral(sample(&f,flat,quiet,10)) && f.ready);
}
static void tilt_and_rebound(void) {
    MenuMotionFilter f={0};
    const int16_t right[]={-2700,0,-7735},left[]={2700,0,-7735};
    const int16_t up[]={0,1700,-8014},down[]={0,-1700,-8014};
    assert(neutral(sample(&f,flat,quiet,10)));
    MenuPose p=sample(&f,right,quiet,1);
    assert(p.roll>0 && p.roll<10);
    p=sample(&f,right,quiet,200);
    assert(p.roll>=18 && p.yaw>0 && !p.pitch);
    p=sample(&f,left,quiet,20);
    assert(p.roll<=-18 && p.yaw<0 && !p.pitch);
    assert(sample(&f,up,quiet,20).pitch>=10);
    assert(sample(&f,down,quiet,20).pitch<=-10);
    assert(neutral(sample(&f,flat,quiet,25)));
    // Near vertical the outward axis carries most of the pitch response.
    f=(MenuMotionFilter){0};
    const int16_t upright[]={0,-8192,0},lean[]={0,-8014,-1700};
    assert(neutral(sample(&f,upright,quiet,10)));
    assert(sample(&f,lean,quiet,20).pitch>=10);
}
static void gyro_kick(void) {
    MenuMotionFilter f={0};
    const int16_t twist[]={-12800,-23040,16000};
    const int16_t impact[]={INT16_MAX,INT16_MIN,INT16_MIN};
    assert(neutral(sample(&f,flat,quiet,10)));
    assert(neutral(sample(&f,impact,quiet,4)));
    MenuPose p=sample(&f,flat,twist,4);
    assert(p.roll>10 && p.pitch>6 && p.yaw>8);
    assert(neutral(sample(&f,flat,quiet,24)));
    // Exercise extreme native readings, clipped impulses and irregular timing.
    for (int i=0;i<2000;++i) {
        int16_t w[]={i%2?INT16_MIN:INT16_MAX,INT16_MIN,INT16_MAX};
        p=menu_motion_sample(&f,f.last_ms+i%105,i%3 ? flat:impact,w);
        assert(abs(p.roll)<=22 && abs(p.pitch)<=13 && abs(p.yaw)<=16);
    }
    assert(neutral(sample(&f,flat,quiet,24)));
}
int main(void) {
    calibration();
    tilt_and_rebound();
    gyro_kick();
    puts("Menu motion: grip, orientation, held tilt, gyro response, rebound and bounds: PASS");
    return 0;
}
