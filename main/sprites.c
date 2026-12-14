// Hidden surfaces and lighting are resolved once in tools/sprites.py. The
// device selects the articulation phase, then scales the visible relief
// around the same screen-space anchor that the camera uses for collisions.
#include "sprites.h"
#include "scene.h"
#include "sprites.inc"

void sprite_foe(int kind,int x,int y,int ms,bool flash,int scale,int bank) {
    if ((unsigned)kind>=6 || x < -90 || x >= W+90 || y < -90 || y >= H+90) return;
    scale=clampi(scale,256,2048);
    int phase=(ms/(kind==1 ? 65:100))&7;
    int pose=(kind*8+phase)*3+1+clampi(bank,-1,1);
    const uint8_t *p=atlas+offsets[pose];
    const uint16_t *palette=flash?lit:paint;
    int v=(p[0]-64)*scale+512;
    int rows=p[1];
    p+=2;
    for (int row=0;row<rows;++row,v+=scale) {
        int left=(p[0]-64)*scale+512;
        int width=p[1];
        const uint8_t *src=p+2;
        p=src+width;
        int first=y+(v>>10), last=y+((v+scale)>>10);
        int x0=x+(left>>10), x1=x+((left+scale*width)>>10);
        if (last<=0 || first>=H || first==last || x1<=0 || x0>=W) continue;
        for (int j=first;j<last;++j) {
            if ((unsigned)j>=H) continue;
            int start=x0;
            for (int i=0,u=left;i<width;++i) {
                u+=scale;
                int end=x+(u>>10);
                uint8_t c=src[i];
                if (c!=255) for (int k=start;k<end;++k)
                    if ((unsigned)k<W) fb[j][k]=palette[c];
                start=end;
            }
        }
    }
}
