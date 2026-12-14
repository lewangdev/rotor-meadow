#include <stdint.h>
#include "scene.h"
#include "panel.h"

__asm__(".section .text.startup.boot,\"ax\"\n"
        ".globl _start\n"
        "_start: li sp,0x81000000\n"
        "call run\n"
        "1: j 1b\n"
        ".text\n");

static inline uint32_t count(void) {
    uint32_t n;
    __asm__ volatile("csrr %0, 0xc02":"=r"(n)::"memory");
    return n;
}
static void write_str(const char *p) {
    register unsigned a0 asm("a0") = 4;
    register const char *a1 asm("a1") = p;
    asm volatile (".balign 4\n.option push\n.option norvc\n"
                  "slli x0,x0,0x1f\nebreak\nsrai x0,x0,7\n.option pop"
                  : "+r"(a0) : "r"(a1) : "memory");
}
static void number(unsigned n, char delim){
    char s[14], *p=s+sizeof(s);
    *--p='\0'; *--p=delim;
    do { *--p='0'+n%10; n/=10; } while(n);
    write_str(p);
}
static unsigned t_terrain,t_grove,t_plane,calls;
void __real_terrain(const Shot *);
void __real_grove(int,int,int,int,int,int,int);
void __real_airframe(const Shot *);
void __wrap_terrain(const Shot *s){
    uint32_t b=count(); __real_terrain(s); t_terrain+=count()-b;
}
void __wrap_grove(int a,int b,int c,int d,int e,int f,int g){
    uint32_t t=count(); __real_grove(a,b,c,d,e,f,g); t_grove+=count()-t; ++calls;
}
void __wrap_airframe(const Shot *s){
    uint32_t b=count(); __real_airframe(s); t_plane+=count()-b;
}
// Keep the historical panel_pack CSV column. Direct DMA now requires
// only the in-place corner mask, with no per-pixel packing or byte swaps.
__attribute__((noinline)) static void mask(void) {
    for(int y=0;y<PANEL_HEIGHT;y+=PANEL_ROWS) {
        panel_mask(fb,y,30);
        asm volatile(""::"r"(fb[y]):"memory");
    }
}
void run(void) {
    const unsigned times[]={0,2350,4900,11000,16300};
    write_str("ms,scene_draw,terrain,grove,airframe,other,grove_calls,panel_pack\n");
    for(unsigned i=0;i<sizeof(times)/sizeof(*times);++i) {
        Shot s;
        scene_at(&s,times[i]);
        calls=t_terrain=t_grove=t_plane=0;
        uint32_t b=count();
        scene_draw(&s);
        uint32_t draw=count()-b;
        b=count();
        mask();
        uint32_t wire=count()-b;
        number(times[i],','); number(draw,','); number(t_terrain,','); number(t_grove,',');
        number(t_plane,','); number(draw-t_terrain-t_grove-t_plane,','); number(calls,',');
        number(wire,'\n');
    }
    *(volatile uint32_t*)0x100000=0x5555;
}
