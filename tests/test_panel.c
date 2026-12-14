#include <assert.h>
#include <stdio.h>
#include "key_guard.h"
#include "panel.h"

static void test_panel(void) {
    static _Alignas(4) uint16_t image[240 * 320];
    static _Alignas(4) uint8_t strip[PANEL_STRIP_BYTES + 8];
    for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 320; ++x)
            image[y * 320 + x] = (uint16_t)((x * 1877 + y * 239 + 1) | 1);

    // Check every landscape pixel at its expected location on the wire,
    // comparing against the BSP's independent single-pixel corner test.
    for (int first = 0; first < 240; first += PANEL_ROWS) {
        memset(strip, 0xa5, sizeof(strip));
        panel_pack(strip + 4, image, first, 30);
        assert(strip[3] == 0xa5 && strip[PANEL_STRIP_BYTES + 4] == 0xa5);
        for (int y = first; y < first + PANEL_ROWS; ++y) {
            for (int x = 0; x < 320; ++x) {
                int i = 4 + 2 * ((y - first) * 320 + x);
                uint16_t expected = bsp_display_pixel_outside_rounded_rect(x, y, 320, 240, 30)
                                        ? 0 : image[y * 320 + x];
                assert(strip[i] == expected >> 8);
                assert(strip[i + 1] == (expected & 0xff));
            }
        }
    }
}

static void test_keys(void) {
    key_guard_t keys = {.wait_release = true, .deadline_us = 10000000};
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_PRESS, 0) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_LONG, 500000) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_RELEASE, 600000) == 0);
    assert(key_action(&keys, BSP_BTN_UP, BSP_BTN_PRESS, 700000) == 1);
    assert(key_action(&keys, BSP_BTN_UP, BSP_BTN_RELEASE, 800000) == 0);
    assert(key_action(&keys, BSP_BTN_DOWN, BSP_BTN_PRESS, 900000) == 2);
    assert(key_action(&keys, BSP_BTN_DOWN, BSP_BTN_LONG, 1400000) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_PRESS, 1500000) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_LONG, 2000000) == 4);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_RELEASE, 2100000) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_PRESS, 2200000) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_RELEASE, 2300000) == 3);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_CLICK, 2500000) == 0);
    assert(key_action(&keys, BSP_BTN_OK, BSP_BTN_DOUBLE, 2600000) == 0);
    keys.wait_release = true;
    assert(key_action(&keys, BSP_BTN_UP, BSP_BTN_PRESS, 10000001) == 1);
}

int main(void) {
    test_panel();
    test_keys();
    puts("Landscape panel and key actions: PASS");
    return 0;
}
