#pragma once

#include <stdint.h>
#include <string.h>
#include "bsp_display_rounding.h"

enum {
    PANEL_WIDTH=320, PANEL_HEIGHT=240, PANEL_ROWS=8,
    PANEL_STRIP_BYTES=PANEL_WIDTH*PANEL_ROWS*2,
};
_Static_assert(PANEL_HEIGHT%PANEL_ROWS==0, "physical transfer must end at last row");

// MADCTL handles the quarter-turn. Pack two RGB565 pixels per word, high
// bytes first on the wire. memcpy keeps these loads alias- and alignment-safe.
static inline void panel_pack(uint8_t *restrict dst,const uint16_t *restrict frame,
                              int first_row,int radius) {
    dst=__builtin_assume_aligned(dst,4);
    frame=__builtin_assume_aligned(frame,4);
    for(int y=first_row;y<first_row+PANEL_ROWS;++y){
        const uint16_t *line=frame+PANEL_WIDTH*y;
        for(int x=0;x<PANEL_WIDTH;x+=2) {
            uint32_t v;
            memcpy(&v,line+x,sizeof v);
            v=((v&0x00ff00ffu)<<8) | ((v>>8)&0x00ff00ffu);
            memcpy(dst+2*x,&v,sizeof v);
        }
        if(y<radius||y>=PANEL_HEIGHT-radius){
            int32_t left=0,right=PANEL_WIDTH-1;
            bsp_display_rounded_row_span(y,PANEL_WIDTH,PANEL_HEIGHT,radius,&left,&right);
            memset(dst,0,2*left);
            memset(dst+2*(right+1),0,2*(PANEL_WIDTH-1-right));
        }
        dst+=PANEL_WIDTH*2;
    }
}
