/* Name editor: letters sit around the edge. Slide to one and let go to add it. */
#include <ctype.h>
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "parts.h"

#define DEG (3.14159265f / 180)
static const char *const sets[] = {"ABCDEFGHIJKLMNOPQRSTUVWXYZ", "ABCDEFGHIJKLMNOPQRSTUVWXYZ", "0123456789.:-+/&%()'"};
static const char *const set_names[] = {"Aa", "AA", "12"};
static lv_obj_t *screen, *letters, *text_label, *big, *set_label;
static char text[25], *target;
static int target_size, set, picked = -1;

static char letter(int i) {
  int n = strlen(text);
  char c = sets[set][i];
  return set == 0 && n > 0 && text[n - 1] != ' ' ? tolower((unsigned char)c) : c;
}

static void show(void) {
  char buf[30], one[2] = {picked >= 0 ? letter(picked) : 0, 0};
  snprintf(buf, sizeof buf, "%s_", text);
  set_text(text_label, buf);
  set_text(big, one);
  set_shown(text_label, picked < 0);
  lv_obj_invalidate(letters);
}

static void add(char c) {
  int n = strlen(text);
  if (n + 1 < LV_MIN(target_size, (int)sizeof text)) text[n] = c, text[n + 1] = 0;
}

static void draw_letters(lv_event_t *e) {
  lv_draw_label_dsc_t d;
  lv_draw_label_dsc_init(&d);
  d.align = LV_TEXT_ALIGN_CENTER;
  int n = strlen(sets[set]);
  for (int i = 0; i < n; i++) {
    float a = (i * 360.0f / n - 90) * DEG;
    int x = 233 + lroundf(207 * cosf(a)), y = 233 + lroundf(207 * sinf(a));
    d.font = i == picked ? &font_large : &font_small;
    d.color = i == picked ? COL(BREW.accent) : COL_TEXT;
    int h = lv_font_get_line_height(d.font);
    lv_area_t box = {x - 24, y - h / 2, x + 24, y + h / 2 + 1};
    char s[2] = {letter(i), 0};
    lv_draw_label(lv_event_get_draw_ctx(e), &d, &box, s, NULL);
  }
}

static void on_touch(lv_event_t *e) {
  static bool sliding;
  lv_event_code_t code = lv_event_get_code(e);
  lv_point_t p;
  lv_indev_get_point(lv_indev_get_act(), &p);
  float x = p.x - 233, y = p.y - 233;
  if (code == LV_EVENT_PRESSED) sliding = x * x + y * y > 165 * 165;
  if (!sliding) return;
  int n = strlen(sets[set]);
  if (code == LV_EVENT_RELEASED) {
    if (picked >= 0) add(letter(picked));
    picked = -1;
  } else {
    /* Sliding back to the middle cancels. */
    picked = x * x + y * y < 110 * 110 ? -1 : (int)lroundf((atan2f(y, x) / DEG + 450) * n / 360) % n;
  }
  show();
}

static void on_set(lv_event_t *e) {
  set = (set + 1) % 3;
  set_text(set_label, set_names[set]);
  show();
}
static void on_space(lv_event_t *e) {
  add(' ');
  show();
}
static void on_delete(lv_event_t *e) {
  int n = strlen(text);
  if (n > 0) text[n - 1] = 0;
  show();
}
static void on_save(lv_event_t *e) {
  while (text[0] && text[strlen(text) - 1] == ' ') text[strlen(text) - 1] = 0;
  if (text[0]) strcpy(target, text); /* an empty name keeps the old one */
  rename_close();
  list_refresh();
}

void rename_open(char *name, int size) {
  target = name;
  target_size = size;
  snprintf(text, sizeof text, "%s", name);
  picked = -1;
  show();
  set_shown(screen, true);
}
void rename_close(void) { set_shown(screen, false); }
bool rename_is_open(void) { return is_shown(screen); }

static lv_obj_t *key(int w, int x, int y, const char *name, lv_event_cb_t cb, bool filled) {
  lv_obj_t *b = button(screen, w, 62, x, y, cb, NULL);
  lv_obj_set_style_bg_color(b, COL(filled ? BREW.accent : BREW.container), 0);
  lv_obj_t *l = label(b, &font_small, filled ? COL_INK : COL(BREW.on_container), 0, 0);
  lv_label_set_text(l, name);
  return l;
}

void rename_init(void) {
  screen = overlay(NULL); /* no swipe: sliding picks letters */
  lv_obj_add_event_cb(screen, on_touch, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(screen, on_touch, LV_EVENT_PRESSING, NULL);
  lv_obj_add_event_cb(screen, on_touch, LV_EVENT_RELEASED, NULL);
  letters = container(screen, 466, 466, 0);
  lv_obj_add_event_cb(letters, draw_letters, LV_EVENT_DRAW_MAIN, NULL);
  lv_label_set_text(label(screen, &font_small, COL(BREW.accent), 0, -130), "Name");
  text_label = label(screen, &font_medium, COL_TEXT, 0, -68);
  lv_obj_set_width(text_label, 300);
  big = label(screen, &font_large, COL(BREW.accent), 0, -68);
  set_label = key(84, -98, 20, set_names[0], on_set, false);
  key(96, 0, 20, "space", on_space, false);
  key(84, 98, 20, "del", on_delete, false);
  key(180, 0, 94, "Save", on_save, true);
}
