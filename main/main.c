// The main task owns the animation, the frame buffer and all LCD submissions.
#include <stdatomic.h>
#include "bsp_battery.h"
#include "bsp_button.h"
#include "bsp_display.h"
#include "bsp_pins.h"
#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_lcd_panel_io.h"
#include "esp_lcd_panel_ops.h"
#include "esp_log.h"
#include "esp_memory_utils.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "key_guard.h"
#include "meadow.h"
#include "scene.h"
#include "panel.h"

static const char *TAG = "meadow";
enum { FPS = 30 };
_Static_assert(PANEL_WIDTH == BSP_LCD_H && PANEL_HEIGHT == BSP_LCD_W, "wrong LCD size");
_Static_assert(PANEL_WIDTH == (int)W && PANEL_HEIGHT == (int)H, "wrong framebuffer size");
_Static_assert(PANEL_STRIP_BYTES % 4 == 0, "DMA strip alignment");
_Static_assert(PANEL_STRIP_BYTES <= BSP_LCD_W * 80 * 2, "strip exceeds BSP bus limit");
_Static_assert(configTICK_RATE_HZ >= FPS, "a frame needs at least one tick");

static StaticSemaphore_t done_storage;
static SemaphoreHandle_t dma_done;

static bool IRAM_ATTR color_done(esp_lcd_panel_io_handle_t io,
                                 esp_lcd_panel_io_event_data_t *event, void *ctx) {
    (void)io;
    (void)event;
    BaseType_t wake = pdFALSE;
    xSemaphoreGiveFromISR((SemaphoreHandle_t)ctx, &wake);
    // The IDF 5.5.3 SPI backend ignores the return value of this callback.
    if (wake) portYIELD_FROM_ISR();
    return wake == pdTRUE;
}

static esp_err_t display_init(void) {
    if (((uintptr_t)fb & 3u) || !esp_ptr_dma_capable(fb) ||
        !esp_ptr_dma_capable(&fb[H - 1][W - 1]))
        return ESP_ERR_INVALID_STATE;
    esp_err_t err = bsp_display_init();
    if (err != ESP_OK) return err;
    // MV + MY maps (x,y) -> (y,319-x), with portrait top pointing right.
    err = esp_lcd_panel_swap_xy(bsp_display_panel(), true);
    if (err == ESP_OK) err = esp_lcd_panel_mirror(bsp_display_panel(), false, true);
    if (err != ESP_OK) return err;
    dma_done = xSemaphoreCreateBinaryStatic(&done_storage);
    if (!dma_done) return ESP_ERR_NO_MEM;
    const esp_lcd_panel_io_callbacks_t cb = {.on_color_trans_done = color_done};
    return esp_lcd_panel_io_register_event_callbacks(bsp_display_io(), &cb, dma_done);
}

typedef struct {
    bsp_btn_t button;
    bsp_btn_ev_t edge;
    int64_t time_us;
} key_event_t;
static QueueHandle_t keys;
static key_guard_t guard;

static void on_key(bsp_btn_t button, bsp_btn_ev_t edge, void *arg) {
    (void)arg;
    if (edge == BSP_BTN_CLICK || edge == BSP_BTN_DOUBLE) return;
    key_event_t event = {button, edge, esp_timer_get_time()};
    (void)xQueueSend(keys, &event, 0);
}

static void start_buttons(void) {
    keys = xQueueCreate(12, sizeof(key_event_t));
    esp_err_t err = keys ? bsp_button_init(on_key, NULL) : ESP_ERR_NO_MEM;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Autoplay only, buttons unavailable (%s)", esp_err_to_name(err));
        return;
    }
    // A key held through startup must be released before it can act.
    guard.wait_release = bsp_button_read_mv() < BSP_BTN_MV_RELEASED_MIN;
    guard.deadline_us = esp_timer_get_time() + 10000000;
}

typedef struct {
    unsigned frames, elapsed_ms, overruns, stack_free, active_us;
} stats_t;
static QueueHandle_t reports;
static atomic_int battery = -1;

static void log_stats(stats_t s) {
    unsigned rate = (s.frames * 10000u + s.elapsed_ms / 2) / s.elapsed_ms;
    ESP_LOGI(TAG, "%u.%u fps, %u late, %u us/active frame, min heap %u B, largest block %u B, min main stack %u B",
             rate / 10, rate % 10, s.overruns, s.frames ? s.active_us / s.frames : 0,
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), s.stack_free);
}

// Keep the gauge's initial calibration, I2C retries and serial output off the
// render path. The ten-second frame reports double as battery polling timers.
static void monitor(void *arg) {
    (void)arg;
    esp_err_t err = bsp_battery_init();
    bool gauge = err == ESP_OK || err == ESP_ERR_TIMEOUT;
    if (!gauge) ESP_LOGW(TAG, "Battery unavailable (%s)", esp_err_to_name(err));
    for (;;) {
        if (gauge) battery = bsp_battery_soc();
        stats_t s;
        if (xQueueReceive(reports, &s, portMAX_DELAY) == pdTRUE) {
            if (!s.elapsed_ms) break;
            log_stats(s);
        }
    }
    vTaskDelete(NULL);
}

static uint32_t millis(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}

static panel_scan_t scan;

static int submit_strip(int y) {
    panel_mask(fb, y, BSP_LVGL_SCREEN_RADIUS);
    return esp_lcd_panel_draw_bitmap(bsp_display_panel(), 0, y, PANEL_WIDTH,
                                      y + PANEL_ROWS, fb[y]);
}

static int wait_strip(void) {
    return xSemaphoreTake(dma_done, pdMS_TO_TICKS(100)) ? ESP_OK : ESP_ERR_TIMEOUT;
}

static void protect_rows(int end) {
    esp_err_t err = panel_sync(&scan, end, submit_strip, wait_strip);
    if (err == ESP_OK) return;
    // This hook cannot return an error to terrain(). Stop the current task
    // before it can write through a late DMA read. All ISR data stays live.
    const stats_t stop = {0};
    if (reports) (void)xQueueOverwrite(reports, &stop);
    ESP_LOGE(TAG, "LCD stopped (%s)", esp_err_to_name(err));
    vTaskDelete(NULL);
}

static void present(int soc, bool pipeline) {
    scan = (panel_scan_t){0};
    scene_sync = pipeline ? protect_rows : NULL;
    // In motion, stream the previous image while terrain replaces only
    // released rows. On startup and pause, render first and send that still.
    if (pipeline) protect_rows(0);
    (void)meadow_render(soc);
    protect_rows(PANEL_HEIGHT);
}

static void animate(void) {
    meadow_start();
    present(-1, false);
    bsp_display_backlight(80);
    start_buttons();
    reports = xQueueCreate(1, sizeof(stats_t));
    if (reports && xTaskCreate(monitor, "monitor", 4096, NULL, tskIDLE_PRIORITY + 1,
                               NULL) != pdPASS) {
        vQueueDelete(reports);
        reports = NULL;
    }
    if (!reports) ESP_LOGW(TAG, "No memory for battery monitor");

    TickType_t tick = xTaskGetTickCount();
    uint32_t last = millis(), window = last;
    unsigned frames = 0, late = 0, remainder = 0, active_us = 0;
    int last_battery = -1;
    for (;;) {
        // Alternate 33/33/34 ticks at 1 kHz. Advance the simulation by the
        // actual elapsed time even if a frame exceeded its budget.
        remainder += configTICK_RATE_HZ;
        if (!xTaskDelayUntil(&tick, remainder / FPS)) {
            ++late;
            vTaskDelay(1);
            tick = xTaskGetTickCount();
        }
        remainder %= FPS;
        uint32_t now = millis();
        meadow_step(now - last);
        last = now;
        bool redraw = !meadow_paused();
        key_event_t event;
        while (keys && xQueueReceive(keys, &event, 0) == pdTRUE) {
            int action = key_action(&guard, event.button, event.edge, event.time_us);
            if (action) {
                meadow_action(action);
                redraw = true;
            }
        }
        int soc = battery;
        if (redraw || soc != last_battery) {
            const int64_t started = esp_timer_get_time();
            present(soc, !meadow_paused());
            active_us += (unsigned)(esp_timer_get_time() - started);
            ++frames;
            last_battery = soc;
        }
        if (now - window >= 10000) {
            stats_t s = {frames, now - window, late, uxTaskGetStackHighWaterMark(NULL), active_us};
            if (reports) (void)xQueueOverwrite(reports, &s);
            else log_stats(s);
            window = now;
            frames = late = active_us = 0;
        }
    }
}

void app_main(void) {
    vTaskPrioritySet(NULL, tskIDLE_PRIORITY + 2);
    esp_err_t err = display_init();
    if (err == ESP_OK) animate();
    else ESP_LOGE(TAG, "LCD startup failed (%s)", esp_err_to_name(err));
}
