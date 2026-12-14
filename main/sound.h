#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef enum {
    SND_NONE = 0, SND_MOVE, SND_SELECT, SND_START, SND_FIRE, SND_POP,
    SND_HURT, SND_POWER, SND_PULSE, SND_BOSS, SND_CLEAR, SND_LOSS,
    SND_WIN, SND_COUNT
} Sound;
enum { SOUND_RATE = 16000 };

// One producer (the main task). These calls never wait for a PCM buffer.
void sound_start(int volume);
void sound_volume(int volume);
void sound_play(Sound sound);
void sound_quiet(bool quiet);

#ifndef ESP_PLATFORM
// Host preview and tests pull samples from the same mixer as the board.
void sound_render(int16_t *samples, size_t count);
bool sound_active(void);
#endif
