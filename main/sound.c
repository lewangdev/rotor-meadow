// Rotor Meadow. Four small integer voices share a D major pentatonic motif.
#include "sound.h"

enum { CHIME, REED, AIR, THUMP };
typedef struct {
    uint16_t start, end, ms;
    uint8_t tone, level;  // level out of 128
} Note;
#define B(f,t) {f,f,t,CHIME,100}
#define R(f,t) {f,f,t,REED,112}
#define L(f,t) {f,f,t,REED,72}
#define END {0,0,0,0,0}

static const Note move[] = {{812,925,48,CHIME,68},END};
static const Note select_key[] = {B(880,52),B(1175,105),END};
static const Note takeoff[] = {R(440,65),R(587,95),R(740,65),B(880,222),END};
static const Note takeoff_low[] = {L(220,160),L(294,287),END};
// Alternating, quiet transients leave room for other effects during auto-fire.
static const Note fire[2][2] = {
    {{938,442,48,CHIME,31},END}, {{812,387,39,CHIME,25},END}
};
static const Note pop[] = {{715,328,26,AIR,81},{437,145,84,THUMP,114},END};
static const Note damage[] = {{736,253,95,THUMP,125},{469,165,166,REED,122},END};
static const Note charge[] = {B(740,49),B(988,49),B(1175,49),B(1480,155),END};
static const Note burst[] = {{195,964,109,AIR,105},{1175,587,222,CHIME,117},END};
static const Note alarm[] = {
    {260,218,126,REED,125},{260,218,126,REED,125},{280,146,312,THUMP,125},END
};
static const Note checkpoint[] = {R(587,85),B(740,85),R(880,170),B(1175,285),END};
static const Note checkpoint_low[] = {L(220,170),L(294,170),L(370,285),END};
static const Note retreat[] = {R(587,97),R(554,97),R(440,180),{370,220,395,REED,95},END};
static const Note retreat_low[] = {L(294,194),L(220,180),L(147,395),END};
static const Note home[] = {
    R(440,80),R(587,120),R(740,80),B(880,200),
    B(988,80),R(880,80),R(740,80),B(1175,440),END
};
static const Note home_low[] = {L(220,200),L(294,280),L(370,240),L(294,440),END};

#undef B
#undef R
#undef L
#undef END

enum { SHOT, IMPACT, LEAD, BASS, VOICES, ATTACK = 32 };
typedef struct {
    const Note *note;
    uint32_t phase, step, noise;
    int sweep, left, gain_step, age, last, tail, wind;
} Voice;
_Static_assert(VOICES * 8191 <= INT16_MAX, "reserve PCM headroom");
static Voice voices[VOICES];
static unsigned alternate;

static void begin(Voice *v, const Note *n) {
    // Q32 phase, 2^32 / 16 kHz. All divisions here happen only at note onset.
    const int per_hz = 268435;
    int frames = n->ms * (SOUND_RATE / 1000);
    *v = (Voice){
        .note = n, .step = n->start * per_hz,
        .sweep = (n->end - n->start) * per_hz / frames,
        .left = frames, .gain_step = (1 << 24) / frames,
        .noise = 0x7ac0415fu, .last = v->last, .tail = v->last
    };
}

static void silence(void) {
    for (int i = 0; i < VOICES; ++i) voices[i] = (Voice){0};
    alternate = 0;
}

static void trigger(Sound id) {
    const Note *melody, *bass = NULL;
    switch (id) {
        case SND_FIRE:  begin(&voices[SHOT],fire[alternate++ & 1]); return;
        case SND_POP:   begin(&voices[IMPACT],pop); return;
        case SND_MOVE:  begin(&voices[IMPACT],move); return;
        case SND_SELECT: begin(&voices[IMPACT],select_key); return;
        case SND_HURT:  melody = damage; break;
        case SND_POWER: melody = charge; break;
        case SND_PULSE: melody = burst; break;
        case SND_BOSS:  melody = alarm; break;
        case SND_START: melody = takeoff; bass = takeoff_low; break;
        case SND_CLEAR: melody = checkpoint; bass = checkpoint_low; break;
        case SND_LOSS:  melody = retreat; bass = retreat_low; break;
        case SND_WIN:   melody = home; bass = home_low; break;
        default: return;
    }
    if (bass) {
        begin(&voices[BASS],bass);
        alternate = 0;
    } else if (voices[BASS].note) {
        // Do not steal an ongoing two-part jingle for an incidental pickup.
        if (id == SND_POWER) return;
        voices[BASS] = (Voice){0};
    }
    begin(&voices[LEAD],melody);
}

// Bipolar triangle with continuous phase, range -8191..8191.
static inline int triangle(uint32_t p) {
    int ramp = (int)(p >> 18);
    return ramp < 8192 ? 2 * ramp - 8191 : 24575 - 2 * ramp;
}

static int sample(Voice *v) {
    uint32_t p = v->phase;
    v->phase += v->step;
    v->step += (uint32_t)v->sweep;
    int tone = triangle(p);
    int env = (v->left * v->gain_step) >> 10;
    switch (v->note->tone) {
        case CHIME:
            tone = (3 * tone + triangle(2u * p)) / 4;
            env = (env * env) >> 14;
            break;
        case REED:
            tone = (3 * tone - triangle(3u * p)) / 4;
            break;
        default: {
            uint32_t x = v->noise;
            x ^= x << 13; x ^= x >> 17; x ^= x << 5;
            v->noise = x;
            v->wind += ((int)(x >> 18) - 8192 - v->wind) / 2;
            tone = v->note->tone == AIR ? (tone + 3 * v->wind) / 4
                                         : (3 * tone + v->wind) / 4;
            break;
        }
    }
    int value = ((tone * env) / 16384) * v->note->level / 128;
    // A short crossfade suppresses clicks when retriggering an active voice.
    if (v->age < ATTACK)
        value = (value * v->age + v->tail * (ATTACK - v->age)) / ATTACK;
    ++v->age;
    v->last = value;
    if (--v->left == 0) {
        const Note *next = v->note + 1;
        if (next->ms) begin(v,next);
        else *v = (Voice){0};
    }
    return value;
}

static bool active(void) {
    for (int i = 0; i < VOICES; ++i)
        if (voices[i].note) return true;
    return false;
}

static void mix(int16_t *dst, size_t count) {
    for (size_t n = 0; n < count; ++n) dst[n] = 0;
    for (int i = 0; i < VOICES; ++i) {
        Voice *v = &voices[i];
        for (size_t n = 0; n < count && v->note; ++n)
            dst[n] = (int16_t)(dst[n] + sample(v));
    }
}

static int volume;
static bool quiet;
static int clamp_volume(int n) { return n < 0 ? 0 : n > 100 ? 100 : n; }
enum { SET_VOLUME = 128 };
_Static_assert((int)SND_COUNT < (int)SET_VOLUME, "sound command range");

#ifdef ESP_PLATFORM
#include "bsp_audio.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "meadow-audio";
static QueueHandle_t pending;
static void post(uint8_t cmd) {
    if (!pending) return;
    // A mute cancels older events. Level changes supersede an event backlog.
    if (cmd == SET_VOLUME) xQueueReset(pending);
    if (xQueueSend(pending,&cmd,0) != pdTRUE && cmd >= SET_VOLUME) {
        xQueueReset(pending);
        (void)xQueueSend(pending,&cmd,0);
    }
}

static void speaker_task(void *arg) {
    int16_t pcm[BSP_AUDIO_FRAMES];
    int level = (int)(intptr_t)arg;
    esp_err_t err = bsp_audio_init();
    if (err == ESP_OK) {
        bsp_audio_set_volume(level);
        err = bsp_audio_set_format(SOUND_RATE,16,1);
    }
    if (err == ESP_OK) ESP_LOGI(TAG,"Ready at %d Hz",SOUND_RATE);
    while (err == ESP_OK) {
        uint8_t cmd;
        // DMA auto-clears sent buffers. Sleep between effects without polling.
        if (xQueueReceive(pending,&cmd,active() ? 0 : portMAX_DELAY) == pdTRUE) {
            if (cmd >= SET_VOLUME) {
                level = cmd - SET_VOLUME;
                bsp_audio_set_volume(level);
                if (!level) silence();
            } else if (level) trigger((Sound)cmd);
        }
        if (!active()) continue;
        mix(pcm,BSP_AUDIO_FRAMES);
        err = bsp_audio_write(pcm,sizeof pcm);
    }
    ESP_LOGW(TAG,"Speaker disabled (%s)",esp_err_to_name(err));
    (void)bsp_audio_sleep();
    // Keep the small queue valid for the producer, even after a device error.
    vTaskDelete(NULL);
}

void sound_start(int initial) {
    if (pending) return;
    volume = clamp_volume(initial);
    pending = xQueueCreate(8,sizeof(uint8_t));
    if (pending && xTaskCreate(speaker_task,"speaker",4608,(void *)(intptr_t)volume,
                               tskIDLE_PRIORITY + 3,NULL) == pdPASS) return;
    if (pending) vQueueDelete(pending);
    pending = NULL;
    ESP_LOGW(TAG,"No memory for speaker");
}
#else
void sound_start(int initial) {
    silence();
    quiet = false;
    volume = clamp_volume(initial);
}
static void post(uint8_t cmd) {
    if (cmd == SET_VOLUME) silence();
    if (cmd < SET_VOLUME) trigger((Sound)cmd);
}
bool sound_active(void) { return active(); }
void sound_render(int16_t *samples, size_t count) {
    mix(samples,count);
    // Host previews use linear gain. The physical codec applies its own curve.
    if (volume != 100)
        for (size_t i = 0; i < count; ++i) samples[i] = samples[i] * volume / 100;
}
#endif

void sound_volume(int percent) {
    int level = clamp_volume(percent);
    if (level == volume) return;
    volume = level;
    if (!quiet) post(SET_VOLUME + level);
}

void sound_quiet(bool value) {
    if (quiet == value) return;
    quiet = value;
    post(SET_VOLUME + (quiet ? 0 : volume));
}

void sound_play(Sound id) {
    if (!quiet && volume && id > SND_NONE && id < SND_COUNT) post((uint8_t)id);
}
