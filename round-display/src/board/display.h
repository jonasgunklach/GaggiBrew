#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
void display_init(void);            /* panel, touch and LVGL */
void display_brightness(uint8_t v); /* 0 = off */

/* For usb_debug.cpp */
unsigned display_last_brightness(void);
typedef struct {
  unsigned frames, busy_ms, worst_ms, pixels, period_ms;
  unsigned turn_us, send_us, wait_us; /* turning, sending, drawing core held up */
  unsigned blocks, misaligned; /* the panel garbles blocks that do not start even and end odd */
} display_stats_t;
display_stats_t display_take_stats(void);     /* since the last call */
void display_capture(uint8_t *panel_pixels);  /* copy everything sent to the panel; NULL = stop */
void display_fake_touch(bool down, int x, int y); /* in picture coordinates */
#ifdef __cplusplus
}
#endif
