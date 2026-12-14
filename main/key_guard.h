#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "bsp_button.h"

typedef struct {
    bool wait_release;
    bool ok_pressed;
    int64_t deadline_us;
} key_guard_t;

// Feed the ordered BSP events on the main task. Never accept an OK release
// without a matching press, including the release after a long action.
static inline int key_action(key_guard_t *state, bsp_btn_t button, bsp_btn_ev_t event,
                             int64_t time_us) {
    if (state->wait_release) {
        if (event == BSP_BTN_RELEASE || time_us >= state->deadline_us)
            state->wait_release = false;
        if (state->wait_release || event != BSP_BTN_PRESS) return 0;
    }
    if (event == BSP_BTN_PRESS) {
        if (button == BSP_BTN_UP) return 1;
        if (button == BSP_BTN_DOWN) return 2;
        if (button == BSP_BTN_OK) state->ok_pressed = true;
    }
    if (button == BSP_BTN_OK && state->ok_pressed &&
        (event == BSP_BTN_LONG || event == BSP_BTN_RELEASE)) {
        state->ok_pressed = false;
        return event == BSP_BTN_LONG ? 4 : 3;
    }
    return 0;
}

// An accepted OK press skips immediately. Consume it here so its long and
// release events cannot select the first item after the menu appears.
static inline bool intro_skip(key_guard_t *state, bsp_btn_t button, bsp_btn_ev_t event,
                              int64_t time_us) {
    (void)key_action(state,button,event,time_us);
    if (button!=BSP_BTN_OK || event!=BSP_BTN_PRESS || !state->ok_pressed) return false;
    state->ok_pressed=false;
    return true;
}
