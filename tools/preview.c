// Standard output is a raw, host-endian RGB565 stream. No desktop art path.
#include <stdio.h>
#include <stdlib.h>
#include "meadow.h"
#include "scene.h"
int main(int argc,char **argv){
    meadow_start();
    unsigned start=argc>1?(unsigned)atoi(argv[1]):0;
    unsigned frames=argc>2?(unsigned)atoi(argv[2]):780;
    unsigned hz=argc>3?(unsigned)atoi(argv[3]):30;
    if(!hz||hz>1000||frames>100000)return 2;
    meadow_step(start);
    for(unsigned i=0;i<frames;++i){
        if(fwrite(meadow_render(-1),sizeof(uint16_t),W*H,stdout)!=W*H)return 1;
        meadow_step((i+1)*1000/hz-i*1000/hz);
    }
    return 0;
}
