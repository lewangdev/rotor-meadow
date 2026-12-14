#pragma once

#include <stdint.h>
#include <string.h>
#include "bsp_display_rounding.h"

enum {
    PANEL_WIDTH = 320, PANEL_HEIGHT = 240, PANEL_ROWS = 24,
    PANEL_STRIP_BYTES = PANEL_WIDTH * PANEL_ROWS * 2,
};
_Static_assert(PANEL_HEIGHT % PANEL_ROWS == 0, "require whole DMA strips");

// The ST7789 reads native little-endian RGB565. Touch only the pixels
// outside its rounded corners, before handing this strip to the SPI engine.
static inline void panel_mask(uint16_t frame[][PANEL_WIDTH], int first, int radius) {
    if (first >= radius && first + PANEL_ROWS <= PANEL_HEIGHT - radius) return;
    for (int y = first; y < first + PANEL_ROWS; ++y) {
        if (y >= radius && y < PANEL_HEIGHT - radius) continue;
        int32_t left = 0, right = PANEL_WIDTH - 1;
        bsp_display_rounded_row_span(y, PANEL_WIDTH, PANEL_HEIGHT, radius, &left, &right);
        memset(frame[y], 0, sizeof(uint16_t) * left);
        memset(frame[y] + right + 1, 0, sizeof(uint16_t) * (PANEL_WIDTH - 1 - right));
    }
}

// Rows [0,released) belong to the renderer. SPI may still be reading
// [released,submitted). All later rows must retain the previous image.
typedef struct {
    int released, submitted, error;
} panel_scan_t;

// end is exclusive. Calling with zero starts DMA before the renderer runs.
// Each completion frees a strip and immediately starts the next one. An
// error is terminal because even a failed submission may have reached SPI.
static inline int panel_sync(panel_scan_t *scan, int end, int (*submit)(int), int (*wait)(void)) {
    if (end > PANEL_HEIGHT) end = PANEL_HEIGHT;
    while (!scan->error) {
        if (scan->submitted == scan->released && scan->submitted < PANEL_HEIGHT) {
            scan->error = submit(scan->submitted);
            if (scan->error) break;
            scan->submitted += PANEL_ROWS;
        }
        if (scan->released >= end) break;
        scan->error = wait();
        if (scan->error) break;
        scan->released = scan->submitted;
    }
    return scan->error;
}
