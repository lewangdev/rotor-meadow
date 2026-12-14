#pragma once
#include <stdint.h>
#include <stdbool.h>
#ifdef ESP_PLATFORM
#include "esp_attr.h"
// Keep the hot loops and their small, randomly accessed tables out of the
// C3's shared flash cache. The map and sprite rows still stream from flash.
#define FAST_CODE IRAM_ATTR
#define FAST_DATA DRAM_ATTR
#else
#define FAST_CODE
#define FAST_DATA
#endif

// World units are pixels before foreshortening. X to the right, Y toward
// the viewer, Z up. The orthographic camera has cos(e)=4/5, sin(e)=3/5.
// (u,v)=(X, (3Y-4Z)/5), depth=(4Y+3Z)/5. The origin follows the craft.
enum { W=320, H=240, ZW=200, ZH=192, LOOP_MS=26000 };
#define RGB(r,g,b) ((uint16_t)((((r)&248u)<<8)|(((g)&252u)<<3)|(((b)&248u)>>3)))
typedef struct {
    int x, y, alt, yaw, blade, fold, tilt, spread, bank, time;
    int camx, camy, wash, hubx[2], huby[2];
} Shot;
extern uint16_t fb[H][W];
extern uint8_t zbuf[ZH][ZW];
extern int zx, zy;
extern const int16_t sine[1024];
static inline int wave(int angle) { return sine[angle & 1023]; }
static inline int clampi(int i, int lo, int hi) { return i<lo?lo:i>hi?hi:i; }
static inline void plot(int x,int y,int depth,uint16_t color) {
    if ((unsigned)x >= W || (unsigned)y >= H) return;
    unsigned u = (unsigned)(x-zx), v = (unsigned)(y-zy);
    if (u<ZW && v<ZH) {
        unsigned d = (unsigned)clampi(depth+106,1,255);
        if (zbuf[v][u]>d) return;
        zbuf[v][u]=(uint8_t)d;
    }
    fb[y][x]=color;
}
void airframe(const Shot *s);
// Combat uses a dynamic local depth window and a Q10 projection scale.
void combat_airframe(const Shot *s,int scale,int pitch,bool flash);
void grove(int kind,int x,int y,int depth,int bend,int tick,int shade);
// Optional board hook. Wait for DMA to release all rows below the exclusive limit.
extern void (*scene_sync)(int exclusive_end);
void terrain(const Shot *s);
void scene_at(Shot *s,int ms);
void scene_draw(const Shot *s);
int stream_dist(int x, int y);
int cloud(int x, int y, int ms);
