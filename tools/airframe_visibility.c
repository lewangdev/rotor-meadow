// Offline helper for airframe.py. Run the actual projection and depth test
// without the spinning parts. Record the union of visible *source* pixels
// within each orientation sector. Nothing here is linked into the firmware.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <assert.h>
#include "scene.h"

int zx,zy;
uint16_t fb[H][W];
uint8_t zbuf[ZH][ZW];
void scene_draw(const Shot *s) { (void)s; }

static int source[ZH][ZW];
static const int8_t *shell;
static void capture(int x, int y, const int8_t *sprite, int i) {
    source[y][x] = i + (sprite==shell ? 0 : 32768);
}

#define AIRFRAME_CAPTURE
#include "airframe.c"

enum { GROUPS=48 };
static uint8_t seen[GROUPS][65536];
static View sets[GROUPS];
static unsigned keys[LOOP_MS];

static int order(const void *a, const void *b) {
    return (int)*(const unsigned *)a - (int)*(const unsigned *)b;
}

static void print_rows(const char *which, int group, const int8_t *p, int size, const uint8_t *visible) {
    printf("static const int8_t %s%d[]={\n",which,group);
    int i=0;
    while(i<size){
        int x=p[i],y=p[i+1],z=p[i+2],n=p[i+3];
        i+=4;
        for (int j=0;j<n;){
            if (!visible[i+j]) {++j; continue;}
            int begin=j;
            while (j<n && (visible[i+j] || (j+1<n && visible[i+j+1]))) ++j;
            printf("    %d,%d,%d,%d,",x+begin,y,z,j-begin);
            for(int u=begin;u<j;u++) printf("%d,",p[i+u]);
            puts("");
        }
        i+=n;
    }
    puts("};");
}

int main(void) {
    int n=0;
    for(int t=0;t<LOOP_MS;++t) {
        Shot s;
        scene_at(&s,t);
        unsigned key=pose_key(&s);
        if(n && key==keys[n-1]) continue;
        keys[n++]=key;
        int g=sector(&s);
        View set=views[(g>>1)&7];
        if(s.spread>256) set=(View){shell_open,sizeof(shell_open),pod_open,sizeof(pod_open)};
        else if(s.tilt) {set.motor=pod; set.motor_size=sizeof(pod);}
        assert(set.size<32768 && set.motor_size<32768);
        assert(!sets[g].p || (sets[g].p==set.p && sets[g].motor==set.motor));
        sets[g]=set;
        shell=set.p;
        zx=s.x-ZW/2; zy=s.y-133;
        memset(zbuf,0,sizeof zbuf);
        airframe(&s);
        for(int y=0;y<ZH;y++) for(int x=0;x<ZW;x++)
            if(zbuf[y][x]) seen[g][source[y][x]]=1;
    }
    for (int g=0;g<GROUPS;g++) if(sets[g].p) {
        print_rows("hull",g,sets[g].p,sets[g].size,seen[g]);
        print_rows("engine",g,sets[g].motor,sets[g].motor_size,seen[g]+32768);
    }
    puts("static const View trimmed[48]={");
    for(int g=0;g<GROUPS;g++) if(sets[g].p)
        printf("    [%d]={hull%d,sizeof(hull%d),engine%d,sizeof(engine%d)},\n",g,g,g,g,g);
    puts("};");
    qsort(keys,n,sizeof(*keys),order);
    puts("static const unsigned poses[]={");
    for(int i=0;i<n;i++) if(!i||keys[i]!=keys[i-1]) printf("%u,\n",keys[i]);
    puts("};");
}
