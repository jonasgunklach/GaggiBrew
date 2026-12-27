/* One screen for every number: drag along the edge, or tap minus and plus. */
#include <stdio.h>
#include <string.h>
#include "parts.h"

static lv_obj_t *screen, *ring, *title, *value_label, *unit, *hint;
static number_t num;
static int value, repeats;

void number_text(const number_t *n, int v, char *buf, int size) {
  if (n->zero_is_off && v == 0) snprintf(buf, size, "Off");
  else if (n->decimals == 1) snprintf(buf, size, "%s%d.%d", v < 0 ? "-" : "", LV_ABS(v) / 10, LV_ABS(v) % 10);
  else snprintf(buf, size, "%d", v);
}

static void show(void) {
  char buf[16];
  number_text(&num, value, buf, sizeof buf);
  bool fits = strlen(buf) <= 5 && buf[0] != 'O'; /* the number font has no letters */
  const lv_font_t *font = fits ? &font_numbers : &font_large;
  if (lv_obj_get_style_text_font(value_label, 0) != font) lv_obj_set_style_text_font(value_label, font, 0);
  set_text(value_label, buf);
  ring_set(ring, (float)(value - num.min) / (num.max - num.min), COL(HEAT.accent), COL(HEAT.container), false);
}

static void set_value(int v) {
  value = LV_CLAMP(num.min, v, num.max);
  show();
}

static void on_ring(lv_event_t *e) {
  float f;
  if (!ring_touched(e, &f)) return;
  int steps = f * (num.max - num.min) / num.step + 0.5f;
  set_value(num.min + steps * num.step);
}

static void on_step(lv_event_t *e) {
  int dir = (int)(intptr_t)lv_event_get_user_data(e);
  switch (lv_event_get_code(e)) {
    case LV_EVENT_PRESSED: repeats = 0; break;
    case LV_EVENT_LONG_PRESSED_REPEAT: /* hold to go faster */
      set_value(value + dir * num.step * (++repeats > 10 ? 10 : 1));
      break;
    case LV_EVENT_SHORT_CLICKED: set_value(value + dir * num.step); break;
    default: break;
  }
}

static void on_save(lv_event_t *e) {
  *num.value = value;
  dial_close();
  list_refresh();
}

void dial_open(const number_t *n) {
  num = *n;
  set_text(title, n->title);
  set_text(unit, n->unit);
  set_text(hint, n->hint ? n->hint : "");
  set_value(*n->value);
  set_shown(screen, true);
}
void dial_close(void) { set_shown(screen, false); }
bool dial_is_open(void) { return is_shown(screen); }
int dial_value(const int *setting) { return dial_is_open() && num.value == setting ? value : *setting; }

static void step_button(int x, const char *sign, int dir) {
  lv_obj_t *b = button(screen, 88, 66, x, 150, on_step, (void *)(intptr_t)dir);
  lv_obj_remove_event_cb(b, on_step);
  lv_obj_add_event_cb(b, on_step, LV_EVENT_ALL, (void *)(intptr_t)dir);
  lv_obj_set_style_bg_color(b, COL(HEAT.container), 0);
  lv_label_set_text(label(b, &font_large, COL(HEAT.on_container), 0, -2), sign);
}

void dial_init(void) {
  screen = overlay(dial_close);
  lv_obj_add_event_cb(screen, on_ring, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(screen, on_ring, LV_EVENT_PRESSING, NULL);
  lv_obj_add_event_cb(screen, on_ring, LV_EVENT_RELEASED, NULL);
  ring = ring_create(screen);
  title = label(screen, &font_medium, COL(HEAT.accent), 0, -138);
  value_label = label(screen, &font_numbers, COL_TEXT, 0, -58);
  unit = label(screen, &font_small, COL(HEAT.accent), 0, 14);
  hint = label(screen, &font_small, COL(0xBFA899), 0, 72);
  lv_obj_set_width(hint, 330);
  step_button(-107, "-", -1);
  step_button(107, "+", 1);
  lv_obj_t *save = button(screen, 118, 66, 0, 150, on_save, NULL);
  lv_obj_set_style_bg_color(save, COL(HEAT.accent), 0);
  lv_label_set_text(label(save, &font_medium, COL_INK, 0, 0), "Save");
}
