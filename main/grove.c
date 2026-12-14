#include <string.h>
#include "scene.h"
#include "grove_art.inc"

// The tube is built up from overlapping cross sections, from the tip
// back to the hoop. It can hang vertically without opening pixel gaps.
static __attribute__((noinline)) void FAST_CODE windsock(int x, int y, int depth, int bend, int tick, int shade)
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
    // Cache the next hoop's position. Its depth is never smaller, so
    // pixels it covers are guaranteed to be overwritten or already hidden.
    int cx[30], cy[30];
    for (int i = 29; i >= 0; --i) {
        int flutter = i * (wave(phase-33*i)*2 + wave(phase*2 - i*44)) / 25000;
        int dx = (ux*(i+2) + 512) >> 10;
        int dy = (uy*(i+2) + 512) >> 10;
        cx[i] = x + dx + ((uy*flutter) >> 10);
        cy[i] = y - top + dy - ((sign*ux*flutter) >> 10);
    }
    // Widths of a rasterized circle at |v| pixels from its centre.
    static const uint8_t extent[4][6] = {
        {2,1,0}, {3,2,2,0}, {4,3,3,2,0}, {5,4,4,4,3,0}
    };
    for (int i = 29; i >= 0; --i) {
        int dy = (uy*(i+2) + 512) >> 10;
        int z = depth + (3*(top-dy) >> 2) + 4;
        int r = 5 - (i+2)/10;
        const uint16_t *p = cloth[shade][i/6 & 1];
        for (int v = -r; v <= r; ++v) {
            int w = extent[r-2][v<0 ? -v : v];
            int from = w+1, to = w;
            if (i > 0) {
                int nr = 5 - (i+1)/10;
                int nv = cy[i]+v-cy[i-1];
                if (nv<0) nv = -nv;
                if (nv<=nr) {
                    int next = extent[nr-2][nv];
                    int offset = cx[i-1]-cx[i];
                    from = offset-next;
                    to = offset+next;
                }
            }
            for (int u = -w; u <= w; ++u) {
                if (u >= from && u <= to) {
                    u = to;
                    continue;
                }
                int dist = u*u + v*v;
                int light = -((u*uy*sign + v*ux*sign) >> 10);
                int tone = (light < -r+1) ? 0 : (light < -1) ? 1 :
                           (light <= 0) ? 2 : (light == 2) ? 4 : 3;
                if (i == 0 && dist > (r-1)*(r-1)) tone = 0;
                plot(cx[i]+u, cy[i]+v, z, p[tone]);
            }
        }
    }
}

#if defined(__GNUC__) && !defined(__clang__) && defined(__riscv)
// The RV32IMC has no vector unit. Keep these short spans inline without
// GCC adding alignment / alias probes or converting the depth loop to memset.
__attribute__((optimize("no-tree-vectorize","no-tree-loop-distribute-patterns")))
#endif
void FAST_CODE grove(int kind, int x, int y, int depth, int bend, int tick, int shade)
{
    if (x < -42 || x >= W+42 || y < 0 || y >= H+80) return;
    // forest() draws increasing root y. At any given scanline both
    // root depth and height grow monotonically, so the next opaque run
    // wins the entire span. The windsock and beacon can protrude by up
    // to 4 + ceil((5+3)*3/4) depth units, so retain the comparison for
    // nearby roots following one of these. Stale bounds only add work.
    static int special_root = -1000, special_x;
    if (kind == 8) {
        special_root = depth;
        special_x = x;
        windsock(x, y, depth, bend, tick, shade);
        return;
    }
    const uint16_t *s = sprites[kind][shade];
    int height = *s++;
    int spans = *s++;
    if (y >= H+height-1) return;
    int compare = (unsigned)(depth - special_root) < 10;
    int drift = 0;
    if (kind < 6 || kind == 9) {
        // Quadratic flex keeps the trunk rooted. Both harmonics repeat
        // over the flight loop, including the small motion in calm air.
        int phase = tick * (13*1024) / LOOP_MS + kind*173;
        int wind = bend*1024 + wave(phase) + wave(phase*2+161)/2;
        drift = wind*32 / (height*height);
    }
    for (int span = 0; span < spans; ++span) {
        int h = s[0] >> 8;
        int left = (s[0] & 255) - 64;
        int n = s[1];
        const uint16_t *src = s + 2;
        s = src + n;
        int row = y-h;
        if (row < 0) break;
        if (row >= H) continue;
        int dx = x + left + ((drift*h*h + 16384) >> 15);
        if (dx < 0) {
            if (dx+n <= 0) continue;
            n += dx;
            src -= dx;
            dx = 0;
        }
        if (dx >= W) continue;
        if (dx + n > W) n = W-dx;
        int v = row - zy, u = dx - zx;
        if ((unsigned)v < ZH && u+n > 0 && u < ZW) {
            int z = depth + (3*h >> 2);
            // The sleeve extends at most 31 + 3 (flutter) + 5 (cloth)
            // pixels sideways. Both special objects fit this interval.
            if (compare && dx < special_x+42 && dx+n > special_x-42) {
                for (int i=0; i<n; ++i) plot(dx+i, row, z, src[i]);
                continue;
            }
            int a = u < 0 ? 0 : u;
            int b = u+n > ZW ? ZW : u+n;
            uint8_t *p = zbuf[v]+a;
            uint8_t val = clampi(z+106,1,255);
            int count = b-a;
            // Fill the two edges first. Their overlap with aligned words
            // is harmless, and no store crosses a clipped span boundary.
            if (count >= 8) {
                uint32_t fill = val*0x01010101u;
                p[0]=p[1]=p[2]=val;
                p[count-1]=p[count-2]=p[count-3]=val;
                int skip = (-(uintptr_t)p)&3;
                uint8_t *word = __builtin_assume_aligned(p+skip,4);
                uint8_t *last = p+count-4;
                do {
                    __builtin_memcpy(word,&fill,4);
                    word+=4;
                } while (word<=last);
            } else {
                do { *p++=val; } while (--count);
            }
        }
        // These short, halfword-aligned runs are faster to copy on RV32
        // without the call and alignment checks of a general memcpy.
        // Group loads so a store need not wait for the preceding load.
        uint16_t *dst = fb[row]+dx;
        while (n >= 8) {
            uint16_t a=src[0], b=src[1], c=src[2], d=src[3];
            dst[0]=a; dst[1]=b; dst[2]=c; dst[3]=d;
            a=src[4]; b=src[5]; c=src[6]; d=src[7];
            dst[4]=a; dst[5]=b; dst[6]=c; dst[7]=d;
            dst+=8;
            src+=8;
            n-=8;
        }
        while (n--) *dst++ = *src++;
    }
    if (kind == 10 && tick % 1300 < 220) {
        special_root = depth;
        special_x = x;
        plot(x+10, y-40, depth+30, RGB(255,255,198));
        plot(x+11, y-40, depth+30, RGB(255,158,40));
        plot(x+10, y-39, depth+30, RGB(255,87,24));
    }
}
