// Retired RV32 instructions in actual combat frames. Replay inputs outside
// the timed regions. LCD transfers, audio and the ESP runtime are excluded.
#include "paint.h"
#include "scene.h"
#include "valley.h"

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
static void number(unsigned value, char delim) {
    char text[14], *p=text+sizeof text;
    *--p='\0';
    *--p=delim;
    do { *--p='0'+value%10; value/=10; } while(value);
    write_str(p);
}

static uint32_t background, aircraft;
void __real_valley_flight(int, int, const ValleyView *);
void __wrap_valley_flight(int stage, int ms, const ValleyView *view) {
    uint32_t start=count();
    __real_valley_flight(stage,ms,view);
    background+=count()-start;
}
void __real_combat_airframe(const Shot *, int, int, bool);
void __wrap_combat_airframe(const Shot *s, int scale, int pitch, bool flash) {
    uint32_t start=count();
    __real_combat_airframe(s,scale,pitch,flash);
    aircraft+=count()-start;
}

static Game game;
static void tap(Action key) {
    game_action(&game,key);
    game_release(&game,key);
}
static void step(void) {
    // Keep the flight and gameplay seed identical for comparisons.
    switch (game.flight.ticks) {
        case 410: case 750: tap(KEY_UP); break;
        case 440: case 660: tap(KEY_DOWN); break;
        case 690: tap(KEY_OK); break;
    }
    game_step(&game,TICK_MS);
    (void)game_sound(&game);
}

void run(void) {
    static const struct { int tick; const char *name; } frames[] = {
        {1,"start"}, {26,"lift"}, {62,"cruise"}, {351,"formation"},
        {415,"bank_up"}, {626,"crossfire"}, {665,"bank_down"},
        {701,"pulse"}, {1101,"wave"}, {1351,"boss"}, {1426,"warning"},
        {1460,"beam"}
    };
    game_init(&game,settings_default());
    tap(KEY_OK); // Skip intro.
    tap(KEY_OK);
    write_str("scene,ms,game_draw,background,aircraft,other\n");
    for (unsigned i=0;i<sizeof frames/sizeof *frames;++i) {
        while (game.page==PLAY && game.flight.ticks<frames[i].tick) step();
        if (game.page!=PLAY) {
            write_str("Replay ended before the final sample\n");
            *(volatile uint32_t *)0x100000=0x13333;
            return;
        }
        background=aircraft=0;
        uint32_t start=count();
        game_draw(&game,79);
        uint32_t total=count()-start;
        write_str(frames[i].name);
        write_str(",");
        number(game.flight.ticks*TICK_MS,',');
        number(total,',');
        number(background,',');
        number(aircraft,',');
        number(total-background-aircraft,'\n');
    }
    *(volatile uint32_t *)0x100000=0x5555;
}
