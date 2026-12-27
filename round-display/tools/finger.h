/* A finger and a screen for tests that run the real UI code on a computer. */
#pragma once
#undef NDEBUG
#include <assert.h>
#include <lvgl.h>
#include <stdio.h>
#include <string.h>
#include "machine_state.h"
#include "ui/parts.h"
#include "ui/ui.h"
static lv_color_t buf[466 * 466];
static lv_indev_data_t finger;
static uint32_t now;
static int frame;
static screen_t screen;
static machine_state_t s;

static void flush(lv_disp_drv_t *d, const lv_area_t *a, lv_color_t *c) { lv_disp_flush_ready(d); }
static void read_touch(lv_indev_drv_t *d, lv_indev_data_t *data) { *data = finger; }

static void run(uint32_t ms); /* let time pass; every test has its own */
static void drag(int x0, int y0, int x1, int y1) {
  finger.state = LV_INDEV_STATE_PRESSED;
  for (int i = 0; i <= 10; i++) {
    finger.point.x = x0 + (x1 - x0) * i / 10;
    finger.point.y = y0 + (y1 - y0) * i / 10;
    run(15);
  }
  finger.state = LV_INDEV_STATE_RELEASED;
  run(700);
}
static void tap(int x, int y) { drag(x, y, x, y); }
__attribute__((unused)) static void hold(int x, int y) {
  finger.state = LV_INDEV_STATE_PRESSED;
  finger.point.x = x;
  finger.point.y = y;
  run(700);
  finger.state = LV_INDEV_STATE_RELEASED;
  run(300);
}
static void back(void) { drag(120, 233, 330, 233); }
static void save(void) {
  char name[32];
  lv_obj_invalidate(lv_scr_act());
  lv_refr_now(NULL);
  snprintf(name, sizeof name, "frame%02d.raw", frame++);
  FILE *f = fopen(name, "wb");
  fwrite(buf, sizeof buf, 1, f);
  fclose(f);
}
/* Open a menu row the way a finger would: scroll until it is in the middle, then tap it. */
static bool find_text(lv_obj_t *o, const char *text, lv_area_t *where) {
  if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
  if (lv_obj_check_type(o, &lv_label_class) && strcmp(lv_label_get_text(o), text) == 0) {
    *where = o->coords;
    return true;
  }
  for (int i = lv_obj_get_child_cnt(o) - 1; i >= 0; i--)
    if (find_text(lv_obj_get_child(o, i), text, where)) return true;
  return false;
}
static void choose(const char *text) {
  lv_area_t a;
  for (int i = 0; i < 20; i++) {
    if (!find_text(lv_scr_act(), text, &a)) {
      printf("not found: %s\n", text);
      assert(0);
    }
    int y = (a.y1 + a.y2) / 2;
    if (y > 130 && y < 330) {
      tap(233, y);
      return;
    }
    drag(233, 233, 233, y > 233 ? 150 : 316);
  }
  assert(!"could not scroll to row");
}
static void screen_init(void) {
  static lv_disp_draw_buf_t db;
  static lv_disp_drv_t drv;
  static lv_indev_drv_t touch;
  lv_init();
  lv_disp_draw_buf_init(&db, buf, NULL, 466 * 466);
  lv_disp_drv_init(&drv);
  drv.hor_res = drv.ver_res = 466;
  drv.flush_cb = flush;
  drv.draw_buf = &db;
  drv.full_refresh = 1;
  lv_disp_drv_register(&drv);
  lv_indev_drv_init(&touch);
  touch.type = LV_INDEV_TYPE_POINTER;
  touch.read_cb = read_touch;
  lv_indev_drv_register(&touch);
}
