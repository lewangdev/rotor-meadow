#pragma once

#include <stdint.h>
#include "esp_err.h"

// Call both functions from one worker task after shared I2C startup.
// Init probes the optional QMI8658A, resets it and waits for stabilization.
// Call again to recover after sustained errors. No IMU: ESP_ERR_NOT_FOUND.
esp_err_t bsp_motion_init(void);

// Synchronous, bounded I2C reads. Both native XYZ arrays change only on success.
// Motion board axes (screen right, top, outward) = (sensor Y, X, -Z).
// Signed raw units: 8192 counts/g (±4 g), 64 counts/(°/s) (±512 °/s).
// ESP_ERR_NOT_FINISHED means skip this sample and poll again next tick.
esp_err_t bsp_motion_read(int16_t accel[3], int16_t gyro[3]);
