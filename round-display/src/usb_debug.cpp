#include "usb_debug.h"
#include <Arduino.h>
#include <lvgl.h>
#include "board/display.h"
#include "demo_source.h"
#include "idle.h"
#include "link/port.h"
#include "source.h"

/* Commands, one per line: "T x y" finger down or moved, "U" finger up, "P" frame times,
 * "S" screenshot, "I n" pretend n idle seconds passed, "N" next demo scene, "D 1" demo on, "D 0" off,
 * "L" from now on this USB port is the machine link, until the next restart. */
static void run_command(const char *line) {
  int x, y;
  if (sscanf(line, "T %d %d", &x, &y) == 2) display_fake_touch(true, x, y);
  else if (sscanf(line, "I %d", &x) == 1) idle_skip(x * 1000);
  else if (line[0] == 'D') source_demo(line[2] != '0');
  else if (line[0] == 'L') {
    Serial.println("LINK");
    Serial.flush();
    port_use_usb();
  } else if (line[0] == 'N') demo_next_scene();
  else if (line[0] == 'U') display_fake_touch(false, 0, 0);
  else if (line[0] == 'P') {
    display_stats_t s = display_take_stats();
    Serial.printf("STATS frames=%u busy_ms=%u worst_ms=%u pixels=%u over_ms=%u blocks=%u misaligned=%u turn_us=%u send_us=%u wait_us=%u free=%u bright=%u\n", s.frames, s.busy_ms,
                  s.worst_ms, s.pixels, s.period_ms, s.blocks, s.misaligned, s.turn_us, s.send_us, s.wait_us, (unsigned)ESP.getFreeHeap(), display_last_brightness());
  } else if (line[0] == 'S') {
    static uint8_t *copy;
    const size_t size = 466 * 466 * 2;
    if (!copy) copy = (uint8_t *)ps_malloc(size);
    if (!copy) {
      Serial.println("ERROR no memory");
      return;
    }
    display_capture(copy);
    lv_obj_invalidate(lv_scr_act());
    lv_refr_now(NULL);
    display_capture(NULL);
    Serial.printf("SHOT %u\n", (unsigned)size);
    for (size_t sent = 0; sent < size;) sent += Serial.write(copy + sent, min<size_t>(size - sent, 2048));
    Serial.flush();
  }
}

void usb_debug_poll(void) {
  static char line[32];
  static size_t n;
  if (port_uses_usb()) return;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\n') {
      line[n] = 0;
      n = 0;
      run_command(line);
    } else if (n < sizeof line - 1) line[n++] = c;
  }
}
