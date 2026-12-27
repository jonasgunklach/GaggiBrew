#pragma once
#include <lvgl.h>
#include "settings.h"

LV_FONT_DECLARE(font_numbers)
LV_FONT_DECLARE(font_large)
LV_FONT_DECLARE(font_medium)
LV_FONT_DECLARE(font_small)

#define COL(hex) lv_color_hex(hex)
#define COL_TEXT COL(0xFFF1E8)
#define COL_INK COL(0x1C1008)

/* One colour family per kind of screen: accent, filled container, text on the container. */
typedef struct {
  uint32_t accent, container, on_container;
} tone_t;
extern const tone_t HEAT, READY, BREW, STEAM, PLAIN;

/* Setters that do nothing when nothing changes, so the panel redraws little. */
void set_text(lv_obj_t *label, const char *text);
void set_number(lv_obj_t *label, float v, int decimals, const char *suffix);
void set_text_color(lv_obj_t *o, lv_color_t c);
void set_bg(lv_obj_t *o, lv_color_t c);
void set_shown(lv_obj_t *o, bool shown);
bool is_shown(const lv_obj_t *o);

lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int x, int y);
lv_obj_t *container(lv_obj_t *parent, int w, int h, int radius);
lv_obj_t *button(lv_obj_t *parent, int w, int h, int x, int y, lv_event_cb_t cb, void *arg);
lv_obj_t *overlay(void (*swipe_back)(void)); /* hidden full black screen */
void on_swipe_right(lv_obj_t *o, void (*back)(void));

/* Progress ring along the edge, open at the bottom for buttons. */
lv_obj_t *ring_create(lv_obj_t *parent);
void ring_set(lv_obj_t *ring, float fraction, lv_color_t color, lv_color_t track, bool wavy);
/* Finger on the ring: gives the fraction it points at. Call on PRESSED, PRESSING and RELEASED. */
bool ring_touched(lv_event_t *e, float *fraction);

/* Filled scalloped circle that pops in. */
lv_obj_t *cookie_create(lv_obj_t *parent, int size, lv_color_t color);
void cookie_pop(lv_obj_t *cookie);

/* Pressure and flow lines. The arrays must stay valid; values are tenths. */
lv_obj_t *graph_create(lv_obj_t *parent, int w, int h);
void graph_set(lv_obj_t *graph, const uint8_t *bar, const uint8_t *flow, int count, int width);

/* Menus */
typedef enum {
  PAGE_MENU, PAGE_PROFILES, PAGE_SHOT, PAGE_EDIT, PAGE_PREINFUSION, PAGE_SOAK, PAGE_TRANSITION,
  PAGE_PROFILING, PAGE_CLEAN, PAGE_SETTINGS, PAGE_TEMPERATURE, PAGE_BREWING, PAGE_SCREEN,
  PAGE_LIGHT, PAGE_CALIBRATION, PAGE_RESET, PAGE_LOG, PAGE_LOG_SHOT, PAGE_LOG_CLEAR
} page_t;
void list_init(void);
void list_open(page_t page);
void list_refresh(void);
void list_close(void);
bool list_is_open(void);

typedef struct {
  const char *title, *unit, *hint;
  int *value;
  int min, max, step, decimals;
  bool zero_is_off;
} number_t;
void dial_init(void);
void dial_open(const number_t *n);
void dial_close(void);
bool dial_is_open(void);
int dial_value(const int *setting); /* what the dial shows if it is editing this, else the setting */
void number_text(const number_t *n, int value, char *buf, int size);

void rename_init(void);
void rename_open(char *name, int size);
void rename_close(void);
bool rename_is_open(void);

/* Main screen views */
typedef enum { VIEW_HOME, VIEW_SCALE, VIEW_MANUAL, VIEW_FLUSH, VIEW_DESCALE } view_t;
void show_view(view_t v);
