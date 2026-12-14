// The main task owns game state, the frame buffer and all LCD submissions.
#include <stdatomic.h>
#include <string.h>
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
#include "bsp_i2c.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "paint.h"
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
        ((uintptr_t)zbuf & 3u) || !esp_ptr_dma_capable(zbuf) ||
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

static bool start_buttons(void) {
    keys = xQueueCreate(12, sizeof(key_event_t));
    esp_err_t err = keys ? bsp_button_init(on_key, NULL) : ESP_ERR_NO_MEM;
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Autoplay only, buttons unavailable (%s)", esp_err_to_name(err));
        return false;
    }
    // A key held through startup must be released before it can act.
    guard.wait_release = bsp_button_read_mv() < BSP_BTN_MV_RELEASED_MIN;
    guard.deadline_us = esp_timer_get_time() + 10000000;
    return true;
}

static Game game;
static nvs_handle_t storage;

static Settings load_settings(void) {
    uint32_t value=0, best=0;
    // Never erase another application's data to recover a missing setting.
    if (nvs_flash_init()!=ESP_OK || nvs_open("rotor_meadow",NVS_READWRITE,&storage)!=ESP_OK) {
        ESP_LOGW(TAG, "NVS unavailable, session only");
        return settings_default();
    }
    (void)nvs_get_u32(storage,"prefs",&value);
    (void)nvs_get_u32(storage,"best",&best);
    return settings_unpack(value,best);
}

static void save(Settings s) {
    if (!storage) return;
    if (nvs_set_u32(storage,"prefs",settings_pack(s))!=ESP_OK ||
        nvs_set_u32(storage,"best",s.best)!=ESP_OK || nvs_commit(storage)!=ESP_OK)
        ESP_LOGW(TAG, "Could not save preferences");
}

typedef struct {
    Settings config;
    unsigned frames, elapsed_ms, overruns, stack_free, active_us, peak_us, slow;
    Page page;
} stats_t;
static QueueHandle_t reports;
static atomic_int battery = -1;

static void log_stats(stats_t s) {
    unsigned rate = (s.frames * 10000u + s.elapsed_ms / 2) / s.elapsed_ms;
    ESP_LOGI(TAG, "%s %u.%u fps, %u late, %u us/active frame, peak %u us, %u/%u over budget, min heap %u B, largest block %u B, min main stack %u B",
             s.page==INTRO?"intro":s.page==HOME?"menu":s.page==PLAY?"battle":s.page==SCENIC?"scenic":"other",
             rate / 10, rate % 10, s.overruns, s.frames ? s.active_us / s.frames : 0,
             s.peak_us,s.slow,s.frames,
             (unsigned)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL),
             (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL), s.stack_free);
}

// Keep the gauge's initial calibration, I2C retries and serial output off the
// render path. The ten-second frame reports double as battery polling timers.
static void monitor(void *arg) {
    esp_err_t err = bsp_battery_init();
    bool gauge = err == ESP_OK || err == ESP_ERR_TIMEOUT;
    if (!gauge) ESP_LOGW(TAG, "Battery unavailable (%s)", esp_err_to_name(err));
    if (gauge) battery=bsp_battery_soc();
    Settings saved=*(Settings *)arg;
    for (;;) {
        stats_t s;
        if (xQueueReceive(reports, &s, portMAX_DELAY) == pdTRUE) {
            if (!s.config.brightness) break;
            if (settings_pack(saved)!=settings_pack(s.config) || saved.best!=s.config.best) {
                save(s.config);
                saved=s.config;
            }
            if (s.elapsed_ms) {
                log_stats(s);
                if (gauge) battery=bsp_battery_soc();
            }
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

static void check_lcd(esp_err_t err) {
    if (err == ESP_OK) return;
    // This hook cannot return an error to terrain(). Stop the current task
    // before it can write through a late DMA read. All ISR data stays live.
    const stats_t stop = {0};
    if (reports) (void)xQueueOverwrite(reports, &stop);
    ESP_LOGE(TAG, "LCD stopped (%s)", esp_err_to_name(err));
    vTaskDelete(NULL);
}

// The SPI worker starts the next transfer as soon as the previous one
// completes, even while the renderer is still working on an expensive row.
// One result per strip makes ownership explicit: no row can be overwritten
// until its completion has reached the renderer. There is only one frame
// in flight. The menu and still images use the LCD only after this drains.
static TaskHandle_t writer;
static QueueHandle_t released;
static void stream_frame(void *arg) {
    (void)arg;
    for (;;) {
        ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
        for (int y=0;y<PANEL_HEIGHT;y+=PANEL_ROWS) {
            int result=submit_strip(y);
            if (result==ESP_OK) result=wait_strip();
            xQueueSend(released,&result,portMAX_DELAY);
            if (result!=ESP_OK) break;
        }
    }
}

static void start_writer(void) {
    released=xQueueCreate(PANEL_HEIGHT/PANEL_ROWS,sizeof(int));
    if (released && xTaskCreate(stream_frame,"lcd-stream",3072,NULL,
                                tskIDLE_PRIORITY+3,&writer)==pdPASS) return;
    if (released) vQueueDelete(released);
    released=NULL;
    writer=NULL;
    ESP_LOGW(TAG,"Using synchronous LCD transfer");
}

static void protect_rows(int end) {
    check_lcd(panel_sync(&scan, end, submit_strip, wait_strip));
}

static void take_rows(int end) {
    while (scan.released<end) {
        int result=ESP_ERR_TIMEOUT;
        if (xQueueReceive(released,&result,pdMS_TO_TICKS(150))!=pdTRUE)
            check_lcd(ESP_ERR_TIMEOUT);
        check_lcd(result);
        scan.released+=PANEL_ROWS;
    }
}

// The Z buffer is dead once the plane has been composed. Reuse it for two
// successive tightly packed DMA transactions without allocating another frame.
static void present_menu(void) {
    enum { ROWS=MENU_H/2, BYTES=MENU_W*sizeof(uint16_t) };
    _Static_assert(MENU_H%2==0 && ROWS*BYTES<=sizeof zbuf, "menu transfer scratch");
    _Static_assert(ROWS*BYTES<=BSP_LCD_W*80*2, "menu transfer limit");
    scene_sync=NULL;
    menu_update(&game);
    for(int y=MENU_Y;y<MENU_Y+MENU_H;y+=ROWS) {
        for(int j=0;j<ROWS;++j)
            memcpy((uint8_t *)zbuf+j*BYTES,&fb[y+j][MENU_X],BYTES);
        check_lcd(esp_lcd_panel_draw_bitmap(bsp_display_panel(),MENU_X,y,
                                            MENU_X+MENU_W,y+ROWS,zbuf));
        check_lcd(wait_strip());
    }
}

static void present(int soc, bool pipeline) {
    scan = (panel_scan_t){0};
    if (pipeline && writer) {
        scene_sync=take_rows;
        xTaskNotifyGive(writer);
        game_draw(&game,soc);
        take_rows(PANEL_HEIGHT);
    } else {
        scene_sync=pipeline?protect_rows:NULL;
        if (pipeline) protect_rows(0);
        game_draw(&game,soc);
        protect_rows(PANEL_HEIGHT);
    }
    scene_sync=NULL;
}

// Wake on the press and discard its matching long / release events. The
// three ADC keys report only one direction at a time, including during holds.
static bool input(int64_t intro_end_us) {
    bool changed=false;
    key_event_t event;
    while (keys && xQueueReceive(keys,&event,0)==pdTRUE) {
        // Route by what was on screen when the button was pressed. The
        // simulation may have reached HOME before the queue is drained.
        if (event.time_us<intro_end_us) {
            if (intro_skip(&guard,event.button,event.edge,event.time_us) && game.page==INTRO) {
                game_action(&game,KEY_OK);
                changed=true;
            }
            continue;
        }
        if (event.edge==BSP_BTN_PRESS && game_wake(&game)) {
            guard=(key_guard_t){.wait_release=true,.deadline_us=event.time_us+10000000};
            changed=true;
            continue;
        }
        int action=key_action(&guard,event.button,event.edge,event.time_us);
        if (event.edge==BSP_BTN_RELEASE && event.button!=BSP_BTN_OK)
            game_release(&game,event.button==BSP_BTN_UP?KEY_UP:KEY_DOWN);
        if (action) {
            game_action(&game,(Action)action);
            changed=true;
        }
    }
    return changed;
}

static void animate(void) {
    static Settings initial;
    initial=load_settings();
    game_init(&game,initial);
    if (!start_buttons()) game.page=SCENIC;
    int64_t intro_end_us=game.page==INTRO?INT64_MAX:0;
    start_writer();
    present(-1,false);
    bsp_display_backlight(initial.brightness);
    uint32_t last=millis(),window=last,lit=last;
    unsigned intro_frames=1,intro_slow=0,intro_peak=0;
    if (bsp_i2c_init()==ESP_OK) {
        sound_start(initial.volume);
        menu_motion_start();
    }
    reports=xQueueCreate(1,sizeof(stats_t));
    if (reports && xTaskCreate(monitor,"monitor",4096,&initial,tskIDLE_PRIORITY+1,NULL)!=pdPASS) {
        vQueueDelete(reports);
        reports=NULL;
    }
    if (!reports) ESP_LOGW(TAG,"No memory for battery monitor or record storage");
    Settings confirmed=initial;
    TickType_t tick=xTaskGetTickCount();
    unsigned frames=0,late=0,remainder=0,active_us=0,peak_us=0,slow=0;
    int last_battery=-1,level=initial.brightness;
    for (;;) {
        remainder+=configTICK_RATE_HZ;
        if (!xTaskDelayUntil(&tick,remainder/FPS)) {
            ++late;
            vTaskDelay(1);
            tick=xTaskGetTickCount();
        }
        remainder%=FPS;
        uint32_t now=millis();
        Page before=game.page;
        bool was_asleep=game.asleep;
        game_step(&game,now-last);
        last=now;
        bool changed=input(intro_end_us);
        bool follow=game.page==HOME && !game.asleep;
        menu_motion_enable(follow);
        if (follow) game.pose=menu_motion_read();
        int next_level=game.asleep?0:game.config.brightness;
        if (level!=next_level) {
            level=next_level;
            bsp_display_backlight(level);
        }
        sound_quiet(game.asleep);
        sound_volume(game.config.volume);
        sound_play(game_sound(&game));

        int soc=battery;
        bool moving=game.page==INTRO || game.page==PLAY || game.page==HOME ||
                    (game.page==SCENIC && !meadow_paused());
        bool transition=before!=game.page || was_asleep!=game.asleep;
        if (!game.asleep && (moving || changed || transition || soc!=last_battery)) {
            int64_t started=esp_timer_get_time();
            if (follow && !transition && !changed && soc==last_battery)
                present_menu();
            else
                present(soc,moving && !transition && !follow);
            if (before==INTRO && game.page==HOME) {
                intro_end_us=esp_timer_get_time();
                ESP_LOGI(TAG,"Intro %s, menu ready, %u frames in %u ms, %u over budget, peak %u us",
                         changed?"skipped":"complete",intro_frames,(unsigned)(now-lit),intro_slow,intro_peak);
            }
            unsigned draw_us=(unsigned)(esp_timer_get_time()-started);
            if (game.page==INTRO) {
                ++intro_frames;
                intro_slow+=draw_us>1000000u/FPS;
                if (draw_us>intro_peak) intro_peak=draw_us;
            }
            active_us+=draw_us;
            if (draw_us>peak_us) peak_us=draw_us;
            slow+=draw_us>1000000u/FPS;
            ++frames;
            last_battery=soc;
        }
        // A single queue always carries the most recent confirmed snapshot.
        // NVS commits occur off the render path, never for a held volume key.
        bool save_now=(!game.editing || game.asleep) &&
            (settings_pack(confirmed)!=settings_pack(game.config) ||
             confirmed.best!=game.config.best);
        if (save_now) confirmed=game.config;
        // Keep the full-screen handover separate from steady-state windows.
        if (transition && (before==INTRO || before==HOME || game.page==HOME)) {
            window=now;
            frames=late=active_us=peak_us=slow=0;
        }
        bool report=now-window>=10000;
        if (save_now || report) {
            stats_t s={.config=confirmed,.frames=frames,.elapsed_ms=report?now-window:0,
                       .overruns=late,.peak_us=peak_us,.slow=slow,.page=game.page,
                       .stack_free=uxTaskGetStackHighWaterMark(NULL),
                       .active_us=active_us};
            if (reports) (void)xQueueOverwrite(reports,&s);
            else if (report) log_stats(s);
            if (report) {
                window=now;
                frames=late=active_us=peak_us=slow=0;
            }
        }
    }
}

void app_main(void) {
    vTaskPrioritySet(NULL, tskIDLE_PRIORITY + 2);
    esp_err_t err = display_init();
    if (err == ESP_OK) animate();
    else ESP_LOGE(TAG, "LCD startup failed (%s)", esp_err_to_name(err));
}
