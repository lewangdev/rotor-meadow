#include "menu_motion.h"
#include <stdlib.h>

enum { G = 8192, DPS = 64, Q = 256, STALE_MS = 300 };

static int limit(int x, int maximum) {
    return x > maximum ? maximum : x < -maximum ? -maximum : x;
}
static int deadband(int x, int margin) {
    return x - limit(x, margin);
}

// Damped motion in Q8 degrees. Short substeps keep the spring stable on a
// missed sample. A small hysteresis stops the last degree from flickering.
static int spring(MenuSpring *s, int target, int bound, int ms) {
    target = limit(target, bound*Q);
    while (ms > 0) {
        int step = ms > 12 ? 12 : ms;
        int accel = (target-s->angle)*480 - s->speed*29;
        s->speed = limit(s->speed + accel*step/1000, 320*Q);
        s->angle = limit(s->angle + s->speed*step/1000, bound*Q);
        ms -= step;
    }
    if (abs(s->angle - s->display*Q) > 2*Q/3)
        s->display = (s->angle + (s->angle < 0 ? -Q/2 : Q/2))/Q;
    return s->display;
}

MenuPose menu_motion_sample(MenuMotionFilter *f, uint32_t now_ms,
                            const int16_t a[3], const int16_t w[3]) {
    uint32_t dt = now_ms - f->last_ms;
    if (dt > STALE_MS) *f = (MenuMotionFilter){0};
    f->last_ms = now_ms;
    uint32_t norm = 0;
    for (int i=0; i<3; ++i) norm += (uint32_t)((int)a[i]*a[i]);
    bool gravity = norm >= 6800u*6800u && norm <= 9600u*9600u;
    if (!f->ready) {
        // Learn a steady grip over several samples, including gyro zero bias.
        // A button tap or a sweep through neutral cannot set the reference.
        bool steady = gravity;
        for (int i=0; i<3; ++i)
            if (abs(w[i]) > 14*DPS ||
                (f->settling && abs(a[i]-f->neutral[i]) > 450)) steady = false;
        if (!steady) f->settling = 0;
        else {
            ++f->settling;
            for (int i=0; i<3; ++i) {
                f->neutral[i] += (a[i]-f->neutral[i])/f->settling;
                f->bias[i] += (w[i]-f->bias[i])/f->settling;
            }
            if (f->settling >= 6) f->ready = true;
        }
        return (MenuPose){0};
    }

    // Clockwise landscape: screen right, up, outward = sensor X, -Y, -Z.
    // Project onto the original grip so banking works flat or nearly vertical.
    // Acceleration sets the held pose. Gyro lead gives a quick kick on a
    // shake and naturally decays without integrating bias into the attitude.
    const int *n = f->neutral;
    int wx = w[0]-f->bias[0], wy = w[1]-f->bias[1], wz = w[2]-f->bias[2];
    int bank = gravity ? deadband(n[0]-a[0],240)*2 : 0;
    int nose = gravity ? deadband((a[2]*n[1]-a[1]*n[2])/G,240)*2 : 0;
    int roll_rate = deadband((wy*n[2]-wz*n[1])/G,3*DPS);
    int pitch_rate = deadband(-wx,3*DPS);
    int yaw_rate = deadband(-(wx*n[0]+wy*n[1]+wz*n[2])/G,3*DPS);
    int ms = dt > 90 ? 90 : (int)dt;
    return (MenuPose){
        spring(&f->bank,bank + roll_rate/4,22,ms),
        spring(&f->nose,nose + pitch_rate/4,13,ms),
        spring(&f->turn,bank/4 + yaw_rate/2,16,ms)
    };
}

#ifdef ESP_PLATFORM
#include <stdatomic.h>
#include "bsp_motion.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "meadow-imu";
typedef struct { MenuPose pose; uint32_t time_ms, session; } Reading;
static QueueHandle_t latest;
static TaskHandle_t worker;
static atomic_uint session;  // odd = active, changes across each menu visit

static uint32_t millis(void) {
    return (uint32_t)(esp_timer_get_time()/1000);
}

static void sample_task(void *arg) {
    (void)arg;
    bool online = false, reported = false, moved = false;
    uint32_t active = 0, last_good = 0;
    MenuMotionFilter filter = {0};
    for (;;) {
        uint32_t current = atomic_load(&session);
        if (!(current & 1u)) {
            ulTaskNotifyTake(pdTRUE,portMAX_DELAY);
            continue;
        }
        if (!online) {
            esp_err_t err = bsp_motion_init();
            if (err != ESP_OK) {
                ESP_LOGW(TAG,"Motion unavailable (%s)",esp_err_to_name(err));
                ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(30000));
                continue;
            }
            ESP_LOGI(TAG,"QMI8658A ready");
            online = true;
            active = 0;
            continue;
        }
        uint32_t start = millis();
        if (current != active) {
            active = current;
            filter = (MenuMotionFilter){0};
            last_good = start;
        }
        int16_t a[3], w[3];
        esp_err_t err = bsp_motion_read(a,w);
        uint32_t now = millis();
        if (err == ESP_OK) {
            last_good = now;
            MenuPose p = menu_motion_sample(&filter,now,a,w);
            Reading value = {p,now,current};
            xQueueOverwrite(latest,&value);
            if (filter.ready && !reported) {
                reported = true;
                ESP_LOGI(TAG,"Neutral grip acquired");
            }
            if (!moved && (abs(p.roll)>=5 || abs(p.pitch)>=5 || abs(p.yaw)>=5)) {
                moved = true;
                ESP_LOGI(TAG,"Menu motion roll=%d pitch=%d yaw=%d",p.roll,p.pitch,p.yaw);
            }
        } else if (now-last_good > 1500) {
            online = false;
            ESP_LOGW(TAG,"Motion stalled, retrying");
            ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(2000));
            continue;
        }
        uint32_t elapsed = now-start;
        uint32_t period = err == ESP_ERR_NOT_FINISHED ? 13 : 25;
        ulTaskNotifyTake(pdTRUE,pdMS_TO_TICKS(elapsed < period ? period-elapsed : 1));
    }
}

void menu_motion_start(void) {
    if (worker) return;
    latest = xQueueCreate(1,sizeof(Reading));
    if (latest && xTaskCreate(sample_task,"menu-imu",3072,NULL,
                              tskIDLE_PRIORITY+2,&worker)==pdPASS) return;
    if (latest) vQueueDelete(latest);
    latest = NULL;
    worker = NULL;
    ESP_LOGW(TAG,"No memory for motion");
}

void menu_motion_enable(bool enabled) {
    uint32_t previous = atomic_load(&session);
    if (!worker || (previous & 1u) == (unsigned)enabled) return;
    atomic_store(&session,previous+1);
    xTaskNotifyGive(worker);
}

MenuPose menu_motion_read(void) {
    Reading r;
    if (latest && xQueuePeek(latest,&r,0)==pdTRUE &&
        r.session==atomic_load(&session) && millis()-r.time_ms <= STALE_MS)
        return r.pose;
    return (MenuPose){0};
}
#else
void menu_motion_start(void) {}
void menu_motion_enable(bool enabled) { (void)enabled; }
MenuPose menu_motion_read(void) { return (MenuPose){0}; }
#endif
