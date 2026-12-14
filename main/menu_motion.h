#pragma once

#include <stdbool.h>
#include <stdint.h>

// Degrees relative to the grip on menu entry. Positive = right bank,
// nose up and clockwise turn. These are visual offsets only.
typedef struct { int roll, pitch, yaw; } MenuPose;
typedef struct { int angle, speed, display; } MenuSpring;
typedef struct {
    int neutral[3], bias[3];
    uint32_t last_ms;
    int settling;
    bool ready;
    MenuSpring bank, nose, turn;
} MenuMotionFilter;

// Zero initialize at menu entry. Native QMI8658A samples, milliseconds.
MenuPose menu_motion_sample(MenuMotionFilter *f, uint32_t now_ms,
                            const int16_t accel[3], const int16_t gyro[3]);

// Start once after I2C. Enable only on the visible home page. The renderer
// never waits for I2C and receives a neutral pose when samples go stale.
void menu_motion_start(void);
void menu_motion_enable(bool enabled);
MenuPose menu_motion_read(void);
