#pragma once
#include <stdint.h>
void meadow_start(void);
void meadow_action(int key);
void meadow_step(unsigned elapsed_ms);
const uint16_t *meadow_render(int battery_percent);
int meadow_paused(void);
