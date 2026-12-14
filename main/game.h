#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "sound.h"
#include "menu_motion.h"

enum {
    PLAYER_X=48, LANES=5, STAGES=3, MAX_FOES=10, MAX_BOLTS=32,
    MAX_ORBS=36, MAX_FX=18, MAX_DROP=4, TICK_MS=20, MAX_POWER=100,
    MAX_POINTS=999999, BLANK_CHOICES=5
};
typedef enum {
    HOME, GUIDE, SCENIC, OPTIONS, PLAY, PAUSE, REFIT, DEFEAT, VICTORY, INTRO
} Page;
typedef enum { KEY_UP=1, KEY_DOWN, KEY_OK, KEY_HOLD } Action;
typedef struct {
    uint32_t best;
    uint8_t volume, brightness, timeout;
} Settings;

typedef struct {
    int x,y,lane,age,hp,max_hp,kind,flash;
} Foe;
// All coordinates are integer pixels except these projectiles in eighths.
typedef struct { int16_t x,y,dx,dy; } Bolt;
typedef struct { int x,y,ttl,kind; } Spark;
typedef struct { int x,y,type; } Drop;
typedef struct {
    int stage, ticks, lane, y, bank, hp, max_hp, invincible;
    int roll, roll_speed, camera_y; // Q8 degrees and Q8 follow-camera offset
    int power, pulse, pulse_y, dry, reload, burst, wing;
    int score, kills, chain, chain_time, max_chain;
    int wave, next_wave, beam, beam_y, end, hit;
    bool cleared;
    Foe foes[MAX_FOES]; // index 0 reserved for the sentinel
    Bolt bolts[MAX_BOLTS], orbs[MAX_ORBS];
    Spark fx[MAX_FX];
    Drop items[MAX_DROP];
} Flight;
typedef struct {
    Settings config;
    MenuPose pose;
    Flight flight;
    Page page, parent;
    int cursor, hold, repeat;
    bool editing, asleep, record;
    unsigned elapsed, idle, debt;
    Sound cue;
} Game;

extern const unsigned sleep_seconds[BLANK_CHOICES];
static inline int lane_y(int lane) { return 44+38*lane; }
static inline bool is_running(const Game *g) {
    return g->page==INTRO || g->page==PLAY || g->page==SCENIC;
}
Settings settings_default(void);
bool settings_valid(Settings s);
uint32_t settings_pack(Settings s);
Settings settings_unpack(uint32_t packed, uint32_t best);
void game_init(Game *g, Settings s);
void game_action(Game *g, Action action);
void game_release(Game *g, Action action);
void game_step(Game *g, unsigned ms);
bool game_wake(Game *g);
Sound game_sound(Game *g);
int wave_count(int stage);
