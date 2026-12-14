#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sound.h"

enum { BLOCK = 80, LIMIT = SOUND_RATE * 2 };
static int16_t pcm[LIMIT], split[LIMIT];

static void expect_silence(void) {
    assert(!sound_active());
    memset(pcm,0xff,sizeof pcm);
    sound_render(pcm,BLOCK);
    for (int i = 0; i < BLOCK; ++i) assert(!pcm[i]);
}

static void test_cues(void) {
    for (int i = SND_NONE + 1; i < SND_COUNT; ++i) {
        sound_start(100);
        sound_play((Sound)i);
        assert(sound_active());
        sound_render(pcm,LIMIT);
        assert(!sound_active() && pcm[0] == 0 && pcm[LIMIT-1] == 0);
        int peak = 0;
        for (int j = 0; j < LIMIT; ++j)
            if (abs(pcm[j]) > peak) peak = abs(pcm[j]);
        assert(peak > 500 && peak <= 16382);

        // Samples, envelopes and phase must not depend on the DMA block size.
        sound_start(100);
        sound_play((Sound)i);
        for (int j = 0; j < LIMIT; j += BLOCK)
            sound_render(split+j,BLOCK);
        assert(!memcmp(pcm,split,sizeof pcm));
        expect_silence();
    }
}

static void test_volume(void) {
    sound_start(-10);
    sound_play(SND_START);
    expect_silence();
    sound_volume(120);
    sound_play(SND_WIN);
    sound_render(split,BLOCK);
    assert(sound_active());
    sound_volume(0);
    expect_silence();
    sound_volume(100);
    sound_play(SND_WIN);
    sound_render(pcm,BLOCK);
    assert(!memcmp(pcm,split,BLOCK*sizeof *pcm));
    sound_quiet(true);
    sound_volume(50);
    sound_play(SND_POP);
    expect_silence();
    sound_quiet(false);
    expect_silence();
    sound_play(SND_WIN);
    sound_render(pcm,BLOCK);
    for (int j = 0; j < BLOCK; ++j) assert(pcm[j] == split[j]/2);
    sound_quiet(true);
    sound_volume(0);
    sound_quiet(false);
    sound_play(SND_PULSE);
    expect_silence();
}

static void test_overlap(void) {
    sound_start(100);
    sound_play(SND_NONE);
    sound_play(SND_COUNT);
    sound_play((Sound)-1);
    expect_silence();
    sound_play(SND_START);
    for (int i = 0; i < 400; ++i) {
        sound_play(SND_FIRE);
        if (i % 3 == 0) sound_play(SND_POP);
        if (i % 11 == 0) sound_play(SND_POWER);
        if (i % 71 == 0) sound_play(SND_CLEAR);
        sound_render(pcm,BLOCK);
        for (int j = 0; j < BLOCK; ++j) assert(abs(pcm[j]) <= 4*8191);
    }
    assert(sound_active());
    sound_render(pcm,LIMIT);
    expect_silence();
}

int main(void) {
    test_cues();
    test_volume();
    test_overlap();
    puts("Arcade sound tests passed");
    return 0;
}
