#include "scene.h"
#include "grove_art.inc"

// The tube is built up from overlapping cross sections, from the tip
// back to the hoop. It can hang vertically without opening pixel gaps.
static void windsock(int x, int y, int depth, int bend, int tick, int shade)
{
    static const uint16_t cloth[2][2][5] = {
        {{RGB(74,24,42), RGB(146,30,35), RGB(218,43,29), RGB(255,76,45), RGB(255,154,95)},
         {RGB(40,39,58), RGB(121,107,118), RGB(209,199,191), RGB(255,244,220), RGB(255,255,238)}},
        {{RGB(50,23,49), RGB(107,26,49), RGB(159,30,47), RGB(192,54,62), RGB(236,110,92)},
         {RGB(30,29,56), RGB(85,78,108), RGB(141,144,178), RGB(185,188,208), RGB(225,223,238)}}
    };
    static const uint16_t pole[2][3] = {
        {RGB(202,208,189), RGB(104,119,119), RGB(24,32,44)},
        {RGB(136,147,168), RGB(68,80,99), RGB(20,23,41)}
    };
    const int top = 56;
    for (int h = 0; h <= top; ++h) {
        int z = depth + (3*h >> 2);
        plot(x-1, y-h, z, pole[shade][0]);
        plot(x,   y-h, z, pole[shade][1]);
        plot(x+1, y-h, z, pole[shade][2]);
    }
    int phase = tick * (31*1024) / LOOP_MS;
    int angle = clampi(bend*24, -240, 240);
    int ux = wave(angle), uy = wave(angle + 256);
    int sign = (bend < 0) ? -1 : 1;
    for (int i = 29; i >= 0; --i) {
        int flutter = i * (wave(phase-33*i)*2 + wave(phase*2 - i*44)) / 25000;
        int dx = (ux*(i+2) + 512) >> 10;
        int dy = (uy*(i+2) + 512) >> 10;
        int cx = x + dx + ((uy*flutter) >> 10);
        int cy = y - top + dy - ((sign*ux*flutter) >> 10);
        int z = depth + (3*(top-dy) >> 2) + 4;
        int r = 5 - (i+2)/10;
        const uint16_t *p = cloth[shade][i/6 & 1];
        for (int v = -r; v <= r; ++v) {
            for (int u = -r; u <= r; ++u) {
                int dist = u*u + v*v;
                if (dist > r*r) continue;
                int light = -((u*uy*sign + v*ux*sign) >> 10);
                int tone = (light < -r+1) ? 0 : (light < -1) ? 1 :
                           (light <= 0) ? 2 : (light == 2) ? 4 : 3;
                if (i == 0 && dist > (r-1)*(r-1)) tone = 0;
                plot(cx+u, cy+v, z, p[tone]);
            }
        }
    }
}

void grove(int kind, int x, int y, int depth, int bend, int tick, int shade)
{
    if (x < -42 || x >= W+42 || y < 0 || y >= H+80) return;
    if (kind == 8) {
        windsock(x, y, depth, bend, tick, shade);
        return;
    }
    const uint16_t *palette = colors[shade];
    const uint8_t *s = sprites[kind];
    int height = *s++;
    int drift = 0;
    if (kind < 6 || kind == 9) {
        // Quadratic flex keeps the trunk rooted. Both harmonics repeat
        // over the flight loop, including the small motion in calm air.
        int phase = tick * (13*1024) / LOOP_MS + kind*173;
        int wind = bend*1024 + wave(phase) + wave(phase*2+161)/2;
        drift = wind*32 / (height*height);
    }
    for (int h = 0; h < height; ++h) {
        int left = *s++ - 64;
        int n = *s++;
        if ((unsigned)(y-h) < H) {
            int dx = x + left + ((drift*h*h + 16384) >> 15);
            int z = depth + (3*h >> 2);
            int a=dx<0?-dx:0, b=dx+n>W?W-dx:n;
            // Most canopies never intersect the moving depth tile. Skip
            // per-pixel depth calculations on those pre-sorted spans.
            if ((unsigned)(y-h-zy)>=ZH || dx+n<=zx || dx>=zx+ZW) {
                for (int i=a;i<b;++i)if(s[i])fb[y-h][dx+i]=palette[s[i]];
            } else {
                for (int i=a;i<b;++i)if(s[i])plot(dx+i,y-h,z,palette[s[i]]);
            }
        }
        s += n;
    }
    if (kind == 10 && tick % 1300 < 220) {
        plot(x+10, y-40, depth+30, RGB(255,255,198));
        plot(x+11, y-40, depth+30, RGB(255,158,40));
        plot(x+10, y-39, depth+30, RGB(255,87,24));
    }
}
