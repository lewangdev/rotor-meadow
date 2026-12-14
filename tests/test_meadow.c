#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "scene.h"
#include "meadow.h"
#include "panel.h"

static uint16_t previous[H][W];
static panel_scan_t scan;
static int in_flight=-1, completions;

// A delayed read catches both early renderer writes and incorrect DMA ranges.
// Keep previous[] independent of any mutations in panel_mask(fb).
static int start_strip(int first) {
    assert(in_flight<0 && first==scan.released);
    panel_mask(fb,first,30);
    in_flight=first;
    return 0;
}
static int complete_strip(void) {
    assert(in_flight>=0);
    assert(!memcmp(&previous[in_flight],&fb[in_flight],PANEL_STRIP_BYTES));
    in_flight=-1;
    ++completions;
    return 0;
}
static void scan_check(int end) {
    assert(panel_sync(&scan,end,start_strip,complete_strip)==0);
}
static unsigned fingerprint(const uint16_t *p){
    unsigned h=2166136261u;
    for(int n=0;n<W*H;++n)h=(h^p[n])*16777619u;
    return h;
}
static unsigned frame(void){return fingerprint(meadow_render(-1));}
static void timeline(void){
    int crossing=0,opening=0;
    Shot s;
    for(int i=0;i<LOOP_MS;++i){
        scene_at(&s,i);
        assert(s.camx>=0 && s.camx+W<=800 && s.camy>=0 && s.camy+H<=432);
        assert(s.spread>=256 && s.spread<=550 && s.tilt>=0 && s.tilt<=48);
        assert(s.wash>=0 && s.wash<=256 && s.fold>=0 && s.fold<=256);
        assert(s.alt>=0 && s.alt<=42 && abs(s.bank)<=8);
        int a=stream_dist(s.camx+s.hubx[0],s.camy+s.huby[0]);
        int b=stream_dist(s.camx+s.hubx[1],s.camy+s.huby[1]);
        crossing+=a>0 && b>0;
        opening+=s.spread==550;
    }
    assert(crossing>200 && opening>1000);
    scene_at(&s,0);
    assert(!s.alt && !s.wash && s.fold==256 && s.blade==512);
    scene_at(&s,25999);
    assert(!s.alt && !s.wash && s.fold==256 && s.blade==512);
    scene_at(&s,4760);
    assert(s.tilt==48 && s.fold==0 && s.wash==256);
    scene_at(&s,16300);assert(s.spread==550);
    // A fragment behind the canopy must not occlude the glass.
    zx=60;zy=0;
    plot(160,105,62,0xffff);
    plot(160,105,0,0x0000);
    assert(fb[105][160]==0xffff);
    plot(160,105,63,0x1234);
    assert(fb[105][160]==0x1234);
}
static void controls(void){
    meadow_start();
    unsigned start=frame();
    meadow_step(26000);assert(frame()==start);
    meadow_action(1);
    unsigned takeoff=frame();assert(takeoff!=start);
    meadow_action(3);
    unsigned still=frame();
    meadow_step(1000);assert(still==frame());
    meadow_action(2);assert(still!=frame());
    meadow_action(3);unsigned after=frame();
    meadow_action(4);assert(start==frame());
    meadow_step(2233);assert(after==frame());
    meadow_action(4);meadow_action(2);meadow_step(8800);meadow_action(2);
    assert(takeoff==frame());
    meadow_action(4);
    for(int i=0;i<9;++i)meadow_action(1);
    assert(start==frame());
}
int main(void){
    timeline();
    controls();
    meadow_start();
    unsigned first=frame();
    scene_sync=scan_check;
    for(unsigned i=0;i<780;++i){
        memcpy(previous,fb,sizeof fb);
        for(int y=0;y<H;y+=PANEL_ROWS)panel_mask(previous,y,30);
        scan=(panel_scan_t){0};
        scan_check(0);
        meadow_step((i+1)*1000/30-i*1000/30);
        meadow_render(-1);
        assert(scan.released==H && in_flight<0);
    }
    assert(completions==780*(H/PANEL_ROWS));
    scene_sync=NULL;
    assert(fingerprint(&fb[0][0])==first);
    puts("Flight, physical depth, timing, controls, 780-frame scan ownership: PASS");
}
