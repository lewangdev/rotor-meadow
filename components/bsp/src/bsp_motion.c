// Motion board: QMI8658A register settings match the FoloToy factory firmware.
#include "bsp_motion.h"
#include "bsp_i2c.h"
#include "bsp_pins.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <stdbool.h>
#include <string.h>

enum {
    WHO_AM_I = 0x00, CHIP_ID = 0x05, CTRL1 = 0x02, CTRL2 = 0x03,
    CTRL3 = 0x04, CTRL7 = 0x08, TIMESTAMP_L = 0x30, ACCEL_X_L = 0x35,
    RESET_RESULT = 0x4d, RESET_REG = 0x60, IO_MS = 5
};

static i2c_master_dev_handle_t device;
static bool ready;
static uint32_t last_stamp;

static esp_err_t read_reg(uint8_t reg, uint8_t *out, size_t len) {
    return i2c_master_transmit_receive(device, &reg, 1, out, len, IO_MS);
}

static esp_err_t write_reg(uint8_t reg, uint8_t value) {
    const uint8_t bytes[] = {reg, value};
    return i2c_master_transmit(device, bytes, sizeof(bytes), IO_MS);
}

static esp_err_t detach(void) {
    ready = false;
    if (!device) return ESP_OK;
    esp_err_t err = i2c_master_bus_rm_device(device);
    if (err == ESP_OK) device = NULL;
    return err;
}

static esp_err_t identify(void) {
    uint8_t id;
    esp_err_t err = read_reg(WHO_AM_I, &id, 1);
    if (err != ESP_OK) return err;
    return id == CHIP_ID ? ESP_OK : ESP_ERR_NOT_FOUND;
}

static esp_err_t configure(void) {
    esp_err_t err = write_reg(RESET_REG, 0xb0);
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(20));
    uint8_t status = 0;
    for (int attempt = 0; attempt < 50; ++attempt) {
        err = read_reg(RESET_RESULT, &status, 1);
        if (err == ESP_OK && status == 0x80) break;
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (err != ESP_OK) return err;
    if (status != 0x80) return ESP_ERR_TIMEOUT;
    err = identify();
    if (err != ESP_OK) return err;

    static const uint8_t setup[][2] = {
        {CTRL7, 0x00}, // Disable both sensors before configuring them.
        {CTRL1, 0x40}, // Auto-increment, little endian.
        {CTRL2, 0x15}, // ±4 g, 224.2 Hz.
        {CTRL3, 0x55}, // ±512 dps, 224.2 Hz.
        {CTRL7, 0x03}, // Enable both sensors.
    };
    for (size_t i = 0; i < sizeof(setup) / sizeof(setup[0]); ++i) {
        err = write_reg(setup[i][0], setup[i][1]);
        if (err != ESP_OK) return err;
    }
    vTaskDelay(pdMS_TO_TICKS(250)); // Gyro startup.
    last_stamp = UINT32_MAX;        // Outside the 24-bit counter range.
    ready = true;
    return ESP_OK;
}

esp_err_t bsp_motion_init(void) {
    esp_err_t err = detach();
    if (err != ESP_OK) return err;
    err = bsp_i2c_init();
    if (err != ESP_OK) return err;
    vTaskDelay(pdMS_TO_TICKS(20)); // Power-on to first access.
    i2c_master_bus_handle_t bus = bsp_i2c_bus();
    const uint8_t addresses[] = {BSP_I2C_QMI8658A_ADDR_HIGH, BSP_I2C_QMI8658A_ADDR_LOW};
    for (size_t i = 0; i < sizeof(addresses); ++i) {
        err = i2c_master_probe(bus, addresses[i], IO_MS);
        if (err == ESP_ERR_NOT_FOUND) continue;
        if (err != ESP_OK) return err;
        const i2c_device_config_t cfg = {
            .dev_addr_length = I2C_ADDR_BIT_LEN_7,
            .device_address = addresses[i],
            .scl_speed_hz = 100000,
        };
        err = i2c_master_bus_add_device(bus, &cfg, &device);
        if (err != ESP_OK) return err;
        err = identify(); // Never write to an unidentified device.
        if (err == ESP_OK) {
            err = configure();
            if (err == ESP_OK) return ESP_OK;
        }
        esp_err_t cleanup = detach();
        if (cleanup != ESP_OK) return cleanup;
        if (err != ESP_ERR_NOT_FOUND) return err;
    }
    return ESP_ERR_NOT_FOUND;
}

static int16_t signed_le(const uint8_t *p) {
    return (int16_t)(p[0] | ((uint16_t)p[1] << 8));
}

esp_err_t bsp_motion_read(int16_t accel[3], int16_t gyro[3]) {
    if (!accel || !gyro) return ESP_ERR_INVALID_ARG;
    if (!ready) return ESP_ERR_INVALID_STATE;
    // Check for a conversion during the burst. One retry bounds bus use
    // and avoids waiting for the next sample on the render path.
    for (int attempt = 0; attempt < 2; ++attempt) {
        uint8_t before[3], after[3], data[12];
        esp_err_t err = read_reg(TIMESTAMP_L, before, sizeof(before));
        if (err != ESP_OK) return err;
        uint32_t stamp = before[0] | (before[1] << 8) | (before[2] << 16);
        if (stamp == last_stamp) return ESP_ERR_NOT_FINISHED;
        err = read_reg(ACCEL_X_L, data, sizeof(data));
        if (err != ESP_OK) return err;
        err = read_reg(TIMESTAMP_L, after, sizeof(after));
        if (err != ESP_OK) return err;
        if (memcmp(before, after, sizeof(before)) != 0) continue;
        last_stamp = stamp;
        // The Motion board can report all gyro axes at minimum during startup.
        if (signed_le(data + 6) == INT16_MIN && signed_le(data + 8) == INT16_MIN &&
            signed_le(data + 10) == INT16_MIN) return ESP_ERR_NOT_FINISHED;
        for (int axis = 0; axis < 3; ++axis) {
            accel[axis] = signed_le(data + 2 * axis);
            gyro[axis] = signed_le(data + 6 + 2 * axis);
        }
        return ESP_OK;
    }
    return ESP_ERR_NOT_FINISHED;
}
