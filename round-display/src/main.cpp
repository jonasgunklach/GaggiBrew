#include <Arduino.h>
#include <lvgl.h>
#include "board/display.h"
#include "idle.h"
#include "link/port.h"
#include "source.h"
#include "store.h"
#include "ui/ui.h"
#include "usb_debug.h"

void setup() {
  static const ui_host_t host = {source_tare, source_long_press, source_start_demo};
  Serial.setTxTimeoutMs(200);
  Serial.begin(115200);
  store_load();
  display_init();
  ui_create(&host);
  port_start();
}

void loop() {
  static uint32_t last_tick = millis(), last_update = 0;
  static screen_t screen = SCREEN_ON;
  static int backlight = -1;
  uint32_t now = millis();
  lv_tick_inc(now - last_tick);
  last_tick = now;

  if (now - last_update >= 50) {
    last_update = now;
    machine_state_t s;
    source_read(now, &s);
    screen = idle_update(now, &s, lv_disp_get_inactive_time(NULL));
    ui_set_idle(screen);
    ui_update(now, &s);
    store_update(now);
  }
  usb_debug_poll();
  lv_timer_handler();
  int wanted = idle_backlight(screen, ui_brightness());
  if (wanted != backlight) display_brightness(backlight = wanted); /* after the first frame is drawn */
  delay(1);
}
