#include <assert.h>
#include <stdio.h>
#include "key_guard.h"
#include "panel.h"

// Simulate a controller that consumes the actual framebuffer on completion,
// not at submission. An early overwrite or byte swap changes the readback.
static _Alignas(4) uint16_t image[240][320];
static int pending, done, fault_row;
static bool fail_submit;

static uint16_t color(int x, int y) {
    return (uint16_t)((x * 1877 + y * 239 + 1) | 1);
}

static void reset_panel(void) {
    pending = fault_row = -1;
    done = 0;
    fail_submit = false;
    for (int y = 0; y < 240; ++y)
        for (int x = 0; x < 320; ++x)
            image[y][x] = color(x, y);
}

static int submit(int first) {
    assert(pending == -1 && first == done && first + PANEL_ROWS <= 240);
    assert(((uintptr_t)image[first] & 3) == 0);
    panel_mask(image, first, 30);
    pending = first;
    return fail_submit && first == fault_row ? 1 : 0;
}

static int complete(void) {
    assert(pending == done);
    if (pending == fault_row) return 2;
    for (int y = done; y < done + PANEL_ROWS; ++y) {
        for (int x = 0; x < 320; ++x) {
            uint16_t expected = bsp_display_pixel_outside_rounded_rect(x, y, 320, 240, 30)
                                    ? 0 : color(x, y);
            assert(image[y][x] == expected);
        }
    }
    done += PANEL_ROWS;
    pending = -1;
    return 0;
}

static void test_panel(void) {
    // A paused still is sent in full with no renderer running.
    reset_panel();
    panel_scan_t scan = {0};
    assert(panel_sync(&scan, 240, submit, complete) == 0);
    assert(done == 240 && pending == -1 && scan.released == 240);

    // The first terrain swath is clipped according to the camera offset.
    for (int first = 1; first <= 4; ++first) {
        reset_panel();
        scan = (panel_scan_t){0};
        assert(panel_sync(&scan, 0, submit, complete) == 0);
        assert(pending == 0 && done == 0);
        for (int begin = 0; begin < 240;) {
            int end = begin ? begin + 4 : first;
            if (end > 240) end = 240;
            assert(panel_sync(&scan, end, submit, complete) == 0);
            assert(done >= end && done < end + PANEL_ROWS);
            assert(pending == (done < 240 ? done : -1));
            for (int y = begin; y < end; ++y)
                memset(image[y], 0xee, sizeof(image[y]));
            begin = end;
        }
        assert(panel_sync(&scan, 240, submit, complete) == 0);
        assert(done == 240 && pending == -1);
    }
}

static void test_faults(void) {
    for (int submission = 0; submission <= 1; ++submission) {
        for (int y = 0; y < 240; y += PANEL_ROWS) {
            reset_panel();
            fault_row = y;
            fail_submit = submission;
            panel_scan_t scan = {0};
            int expected = submission ? 1 : 2;
            assert(panel_sync(&scan, 240, submit, complete) == expected);
            assert(scan.released == y && pending == y);
            // Even if the link recovers, an uncertain transfer is terminal.
            fault_row = -1;
            assert(panel_sync(&scan, 240, submit, complete) == expected);
            assert(scan.released == y && done == y && pending == y);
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

static void test_skip(void) {
    key_guard_t keys = {.wait_release=true, .deadline_us=10000000};
    assert(!intro_skip(&keys,BSP_BTN_OK,BSP_BTN_PRESS,0));
    assert(!intro_skip(&keys,BSP_BTN_OK,BSP_BTN_LONG,500000));
    assert(!intro_skip(&keys,BSP_BTN_OK,BSP_BTN_RELEASE,600000));
    assert(!intro_skip(&keys,BSP_BTN_DOWN,BSP_BTN_PRESS,700000));
    assert(!intro_skip(&keys,BSP_BTN_DOWN,BSP_BTN_RELEASE,800000));
    assert(intro_skip(&keys,BSP_BTN_OK,BSP_BTN_PRESS,900000));
    assert(!keys.ok_pressed);
    assert(!key_action(&keys,BSP_BTN_OK,BSP_BTN_LONG,1400000));
    assert(!key_action(&keys,BSP_BTN_OK,BSP_BTN_RELEASE,1500000));
    assert(!key_action(&keys,BSP_BTN_OK,BSP_BTN_PRESS,1600000));
    assert(key_action(&keys,BSP_BTN_OK,BSP_BTN_RELEASE,1700000)==3);
    // Presses queued while the last frame was being displayed still belong to the intro.
    assert(intro_skip(&keys,BSP_BTN_OK,BSP_BTN_PRESS,25999000));
    assert(!key_action(&keys,BSP_BTN_OK,BSP_BTN_RELEASE,26040000));
}

int main(void) {
    test_skip();
    test_panel();
    test_faults();
    test_keys();
    puts("Panel mask, DMA ownership, fault handling and key actions: PASS");
    return 0;
}
