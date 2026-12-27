#include "parts.h"
#include <src/draw/sw/lv_draw_sw.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define DEG (3.14159265f / 180)

const tone_t HEAT = {0xFFB077, 0x5B2B0A, 0xFFDCC5};
const tone_t READY = {0xA8E58B, 0x1F4A17, 0xD0FFB8};
const tone_t BREW = {0xFFAFD2, 0x5E1F42, 0xFFD8E8};
const tone_t STEAM = {0x8AD8FF, 0x0B4560, 0xC9ECFF};
const tone_t PLAIN = {0xE6D3C6, 0x33261E, 0xF3E0D3};

/* ---- Small helpers ---- */
void set_text(lv_obj_t *l, const char *text) {
  if (strcmp(lv_label_get_text(l), text) != 0) lv_label_set_text(l, text);
}
void set_number(lv_obj_t *l, float v, int decimals, const char *suffix) {
  char buf[24];
  if (v < 0 && v > -0.05f) v = 0;
  snprintf(buf, sizeof buf, "%.*f%s", decimals, (double)v, suffix);
  set_text(l, buf);
}
void set_text_color(lv_obj_t *o, lv_color_t c) {
  if (lv_obj_get_style_text_color(o, 0).full != c.full) lv_obj_set_style_text_color(o, c, 0);
}
void set_bg(lv_obj_t *o, lv_color_t c) {
  if (lv_obj_get_style_bg_color(o, 0).full != c.full) lv_obj_set_style_bg_color(o, c, 0);
}
bool is_shown(const lv_obj_t *o) { return !lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN); }
void set_shown(lv_obj_t *o, bool shown) {
  if (is_shown(o) == shown) return;
  if (shown) lv_obj_clear_flag(o, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(o, LV_OBJ_FLAG_HIDDEN);
}

lv_obj_t *label(lv_obj_t *parent, const lv_font_t *font, lv_color_t color, int x, int y) {
  lv_obj_t *l = lv_label_create(parent);
  lv_obj_set_style_text_font(l, font, 0);
  lv_obj_set_style_text_color(l, color, 0);
  lv_obj_set_style_text_align(l, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_align(l, LV_ALIGN_CENTER, x, y);
  lv_label_set_text(l, "");
  return l;
}

lv_obj_t *container(lv_obj_t *parent, int w, int h, int radius) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_set_size(o, w, h);
  lv_obj_set_style_radius(o, radius, 0);
  lv_obj_set_style_bg_opa(o, radius ? LV_OPA_COVER : LV_OPA_TRANSP, 0);
  lv_obj_clear_flag(o, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  return o;
}

lv_obj_t *button(lv_obj_t *parent, int w, int h, int x, int y, lv_event_cb_t cb, void *arg) {
  lv_obj_t *b = container(parent, w, h, h / 2);
  lv_obj_align(b, LV_ALIGN_CENTER, x, y);
  lv_obj_add_flag(b, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_radius(b, h / 4, LV_STATE_PRESSED); /* shape changes under the finger */
  lv_obj_add_event_cb(b, cb, LV_EVENT_CLICKED, arg);
  return b;
}

static bool ring_dragging;

static void gesture(lv_event_t *e) {
  if (ring_dragging) return; /* following the ring, not swiping back */
  if (lv_indev_get_gesture_dir(lv_indev_get_act()) != LV_DIR_RIGHT) return;
  lv_indev_wait_release(lv_indev_get_act()); /* no click when the finger lifts */
  ((void (*)(void))lv_event_get_user_data(e))();
}
void on_swipe_right(lv_obj_t *o, void (*back)(void)) {
  lv_obj_clear_flag(o, LV_OBJ_FLAG_GESTURE_BUBBLE);
  lv_obj_add_event_cb(o, gesture, LV_EVENT_GESTURE, (void *)back);
}

lv_obj_t *overlay(void (*swipe_back)(void)) {
  lv_obj_t *o = container(lv_scr_act(), 466, 466, 0);
  lv_obj_set_style_bg_color(o, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(o, LV_OPA_COVER, 0);
  lv_obj_add_flag(o, LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_HIDDEN);
  if (swipe_back) on_swipe_right(o, swipe_back);
  return o;
}

/* ---- Ring. Angles are degrees clockwise from 3 o'clock. ---- */
#define RING_START 150
#define RING_SWEEP 240
#define RING_WIDTH 16
#define RING_RADIUS 215 /* middle of the line */
#define RING_GAP 8      /* space between progress and track */
#define WAVE_HEIGHT 5
#define WAVE_COUNT 17

typedef struct {
  float sweep;
  lv_color_t color, track;
  bool wavy;
} ring_t;

static lv_point_t on_ring(const lv_obj_t *o, float sweep, float radius) {
  float a = (RING_START + sweep) * DEG;
  lv_point_t p = {(o->coords.x1 + o->coords.x2 + 1) / 2 + lroundf(radius * cosf(a)),
                  (o->coords.y1 + o->coords.y2 + 1) / 2 + lroundf(radius * sinf(a))};
  return p;
}

/* Both ring shapes are worked out once, with soft edges, for every pixel: how much of it is
 * covered (0-255), and where along the ring it sits (hundredths of a degree from the start). */
#define SIZE 466
#define BAND_IN (RING_RADIUS - RING_WIDTH)
#define BAND_OUT (RING_RADIUS + RING_WIDTH)
static uint8_t *smooth_shape, *wavy_shape;
static uint16_t *position;

static float wave_offset(float sweep) { return WAVE_HEIGHT * sinf(sweep / RING_SWEEP * WAVE_COUNT * 360 * DEG); }
static uint8_t coverage(float distance, float half_width) {
  return 255 * LV_CLAMP(0, half_width - distance + 0.5f, 1);
}

/* Distance from a point to the wave; "along" and "off" are pixels along and away from the ring. */
static float wave_distance(float along, float off) {
#define STEPS 128 /* points per wave */
  static float height[STEPS];
  const float step = RING_RADIUS * RING_SWEEP * DEG / WAVE_COUNT / STEPS;
  if (height[STEPS / 4] == 0)
    for (int i = 0; i < STEPS; i++) height[i] = WAVE_HEIGHT * sinf(i * 360 * DEG / STEPS);
  int middle = floorf(along / step), reach = 10 / step;
  float best = 1e9f;
  for (int i = middle - reach; i <= middle + reach; i++) {
    float x0 = i * step - along, y0 = height[i & (STEPS - 1)] - off;
    float dx = step, dy = height[(i + 1) & (STEPS - 1)] - off - y0;
    float t = LV_CLAMP(0, -(x0 * dx + y0 * dy) / (dx * dx + dy * dy), 1);
    float x = x0 + t * dx, y = y0 + t * dy;
    best = LV_MIN(best, x * x + y * y);
  }
  return sqrtf(best);
}

static void make_shapes(void) {
  smooth_shape = calloc(SIZE, SIZE);
  wavy_shape = calloc(SIZE, SIZE);
  position = calloc(SIZE * SIZE, sizeof *position);
  LV_ASSERT_MALLOC(position);
  for (int y = 0; y < SIZE; y++)
    for (int x = 0; x < SIZE; x++) {
      float dx = x - (SIZE - 1) / 2.0f, dy = y - (SIZE - 1) / 2.0f, r2 = dx * dx + dy * dy;
      if (r2 < BAND_IN * BAND_IN || r2 > BAND_OUT * BAND_OUT) continue;
      float r = sqrtf(r2), sweep = fmodf(atan2f(dy, dx) / DEG - RING_START + 720, 360);
      int i = y * SIZE + x;
      position[i] = sweep * 100;
      smooth_shape[i] = coverage(fabsf(r - RING_RADIUS), RING_WIDTH / 2.0f);
      wavy_shape[i] = coverage(wave_distance(sweep * DEG * RING_RADIUS, r - RING_RADIUS), RING_WIDTH / 2.0f - 2);
    }
}

typedef struct {
  float x, y, radius;
} cap_t; /* round end */

static cap_t cap_at(float sweep, bool wavy) {
  float a = (RING_START + sweep) * DEG, r = RING_RADIUS + (wavy ? wave_offset(sweep) : 0);
  return (cap_t){(SIZE - 1) / 2.0f + r * cosf(a), (SIZE - 1) / 2.0f + r * sinf(a), RING_WIDTH / 2.0f - (wavy ? 2 : 0)};
}

static void draw_part(lv_draw_ctx_t *ctx, lv_obj_t *o, float from, float to, lv_color_t color, bool wavy) {
  const uint8_t *shape = wavy ? wavy_shape : smooth_shape;
  const uint16_t first = from * 100, last = to * 100;
  const cap_t caps[2] = {cap_at(from, wavy), cap_at(to, wavy)};
  const int left = o->coords.x1, top = o->coords.y1;
  static lv_opa_t mask[SIZE];
  lv_draw_sw_blend_dsc_t d;
  memset(&d, 0, sizeof d);
  d.color = color;
  d.opa = LV_OPA_COVER;
  d.mask_buf = mask;
  d.mask_res = LV_DRAW_MASK_RES_CHANGED;

  const int y_end = LV_MIN(ctx->clip_area->y2 - top, SIZE - 1);
  for (int y = LV_MAX(ctx->clip_area->y1 - top, 0); y <= y_end; y++) {
    /* The ring crosses a row on the left and on the right. */
    float dy = y - (SIZE - 1) / 2.0f;
    if (fabsf(dy) >= BAND_OUT) continue;
    int outer = ceilf(sqrtf(BAND_OUT * BAND_OUT - dy * dy));
    int inner = fabsf(dy) < BAND_IN ? floorf(sqrtf(BAND_IN * BAND_IN - dy * dy)) : 0;
    for (int side = 0; side < 2; side++) {
      int x1 = side ? SIZE / 2 + inner : SIZE / 2 - outer, x2 = side ? SIZE / 2 + outer : SIZE / 2 - inner - 1;
      x1 = LV_MAX3(x1, 0, ctx->clip_area->x1 - left);
      x2 = LV_MIN3(x2, SIZE - 1, ctx->clip_area->x2 - left);
      if (x1 > x2) continue;
      bool any = false;
      for (int x = x1; x <= x2; x++) {
        int i = y * SIZE + x;
        uint8_t c = shape[i] && position[i] >= first && position[i] <= last ? shape[i] : 0;
        mask[x - x1] = c;
        any |= c;
      }
      for (int k = 0; k < 2; k++) {
        const cap_t *cap = &caps[k];
        if (fabsf(y - cap->y) > cap->radius + 1) continue;
        int a = LV_MAX(x1, (int)(cap->x - cap->radius - 1)), b = LV_MIN(x2, (int)(cap->x + cap->radius + 2));
        for (int x = a; x <= b; x++) {
          float cx = x - cap->x, cy = y - cap->y;
          uint8_t c = coverage(sqrtf(cx * cx + cy * cy), cap->radius);
          if (c > mask[x - x1]) mask[x - x1] = c;
          any |= c;
        }
      }
      if (!any) continue;
      lv_area_t area = {left + x1, top + y, left + x2, top + y};
      d.blend_area = d.mask_area = &area;
      lv_draw_sw_blend(ctx, &d);
    }
  }
}

static void ring_draw(lv_event_t *e) {
  lv_obj_t *o = lv_event_get_target(e);
  const ring_t *r = lv_obj_get_user_data(o);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  float rest = r->sweep > 0 ? r->sweep + RING_GAP : 0;
  if (rest < RING_SWEEP) draw_part(ctx, o, rest, RING_SWEEP, r->track, false);
  if (r->sweep > 0) draw_part(ctx, o, 0, r->sweep, r->color, r->wavy);
}

/* Redraw only the part between two positions; a full ring is slow on the panel. */
static void redraw_between(lv_obj_t *o, float from, float to) {
  lv_area_t a = {LV_COORD_MAX, LV_COORD_MAX, LV_COORD_MIN, LV_COORD_MIN};
  for (float s = from - 4; s <= to + RING_GAP + 4; s += 2) {
    lv_point_t p = on_ring(o, s, RING_RADIUS);
    a.x1 = LV_MIN(a.x1, p.x);
    a.x2 = LV_MAX(a.x2, p.x);
    a.y1 = LV_MIN(a.y1, p.y);
    a.y2 = LV_MAX(a.y2, p.y);
  }
  lv_area_increase(&a, RING_WIDTH / 2 + WAVE_HEIGHT + 3, RING_WIDTH / 2 + WAVE_HEIGHT + 3);
  lv_obj_invalidate_area(o, &a);
}

void ring_set(lv_obj_t *o, float fraction, lv_color_t color, lv_color_t track, bool wavy) {
  ring_t *r = lv_obj_get_user_data(o);
  float old = r->sweep, sweep = roundf(LV_CLAMP(0, fraction, 1) * RING_SWEEP * 10) / 10;
  bool restyle = color.full != r->color.full || track.full != r->track.full || wavy != r->wavy;
  if (!restyle && sweep == old) return;
  *r = (ring_t){sweep, color, track, wavy};
  if (restyle || fabsf(sweep - old) > 40) lv_obj_invalidate(o);
  else redraw_between(o, LV_MIN(old, sweep), LV_MAX(old, sweep));
}

bool ring_touched(lv_event_t *e, float *fraction) {
  lv_point_t p;
  lv_indev_get_point(lv_indev_get_act(), &p);
  float x = p.x - 233, y = p.y - 233;
  float sweep = fmodf(atan2f(y, x) / DEG - RING_START + 720, 360);
  if (lv_event_get_code(e) == LV_EVENT_PRESSED)
    ring_dragging = x * x + y * y > 170 * 170 && (sweep < RING_SWEEP + 8 || sweep > 352);
  if (lv_event_get_code(e) == LV_EVENT_RELEASED) ring_dragging = false;
  if (!ring_dragging) return false;
  *fraction = sweep > RING_SWEEP + (360 - RING_SWEEP) / 2 ? 0 : LV_MIN(sweep / RING_SWEEP, 1);
  return true;
}

lv_obj_t *ring_create(lv_obj_t *parent) {
  if (!position) make_shapes();
  lv_obj_t *o = container(parent, 466, 466, 0);
  ring_t *r = lv_mem_alloc(sizeof *r);
  memset(r, 0, sizeof *r);
  lv_obj_set_user_data(o, r);
  lv_obj_center(o);
  lv_obj_add_event_cb(o, ring_draw, LV_EVENT_DRAW_MAIN, NULL);
  return o;
}

/* ---- Cookie. Its scale (256 = full) lives in user_data. ---- */
#define LOBES 12

static void cookie_draw(lv_event_t *e) {
  lv_obj_t *o = lv_event_get_target(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  float outer = lv_obj_get_width(o) / 2.0f * (intptr_t)lv_obj_get_user_data(o) / 280; /* room to overshoot */
  float lobe = outer * 0.22f, middle = outer - lobe;
  int cx = (o->coords.x1 + o->coords.x2) / 2, cy = (o->coords.y1 + o->coords.y2) / 2;
  lv_draw_rect_dsc_t d;
  lv_draw_rect_dsc_init(&d);
  d.bg_color = lv_obj_get_style_bg_color(o, 0);
  d.radius = LV_RADIUS_CIRCLE;
  for (int i = 0; i <= LOBES; i++) {
    bool body = i == LOBES;
    float a = i * 360.0f / LOBES * DEG, r = body ? middle + lobe * 0.72f : lobe;
    float x = cx + (body ? 0 : middle * cosf(a)), y = cy + (body ? 0 : middle * sinf(a));
    lv_area_t box = {lroundf(x - r), lroundf(y - r), lroundf(x + r), lroundf(y + r)};
    lv_draw_rect(ctx, &d, &box);
  }
}

static void cookie_grow(void *o, int32_t v) {
  lv_obj_set_user_data(o, (void *)(intptr_t)v);
  lv_obj_invalidate(o);
}

void cookie_pop(lv_obj_t *o) {
  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, o);
  lv_anim_set_exec_cb(&a, cookie_grow);
  lv_anim_set_values(&a, 170, 256);
  lv_anim_set_time(&a, 450);
  lv_anim_set_path_cb(&a, lv_anim_path_overshoot);
  lv_anim_start(&a);
}

lv_obj_t *cookie_create(lv_obj_t *parent, int size, lv_color_t color) {
  lv_obj_t *o = container(parent, size, size, 0);
  lv_obj_set_user_data(o, (void *)(intptr_t)256);
  lv_obj_set_style_bg_color(o, color, 0);
  lv_obj_center(o);
  lv_obj_add_event_cb(o, cookie_draw, LV_EVENT_DRAW_MAIN, NULL);
  return o;
}

/* ---- Graph ---- */
#define GRAPH_MAX 100 /* 10 bar or 10 ml/s */
typedef struct {
  const uint8_t *bar, *flow;
  int count, width; /* points present, points that fill the width */
} graph_t;

static void graph_line(lv_draw_ctx_t *ctx, lv_obj_t *o, const graph_t *g, const uint8_t *v, uint32_t color) {
  lv_draw_line_dsc_t d;
  lv_draw_line_dsc_init(&d);
  d.color = COL(color);
  d.width = 6;
  d.round_start = d.round_end = 1;
  int w = lv_obj_get_width(o) - 8, h = lv_obj_get_height(o) - 8;
  lv_point_t last = {0, 0};
  bool have = false;
  for (int i = 0; i < g->count; i++) {
    if (v[i] == NO_VALUE) {
      have = false;
      continue;
    }
    lv_point_t p = {o->coords.x1 + 4 + i * w / LV_MAX(g->width - 1, 1),
                    o->coords.y2 - 4 - LV_MIN(v[i], GRAPH_MAX) * h / GRAPH_MAX};
    if (have) lv_draw_line(ctx, &d, &last, &p);
    last = p;
    have = true;
  }
}

static void graph_draw(lv_event_t *e) {
  lv_obj_t *o = lv_event_get_target(e);
  const graph_t *g = lv_obj_get_user_data(o);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_draw_line_dsc_t grid;
  lv_draw_line_dsc_init(&grid);
  grid.color = COL(0x4A3D35);
  grid.width = 2;
  for (int i = 0; i <= 2; i++) {
    lv_coord_t y = o->coords.y1 + 4 + i * (lv_obj_get_height(o) - 8) / 2;
    lv_point_t a = {o->coords.x1, y}, b = {o->coords.x2, y};
    lv_draw_line(ctx, &grid, &a, &b);
  }
  if (!g->bar) return;
  graph_line(ctx, o, g, g->flow, STEAM.accent);
  graph_line(ctx, o, g, g->bar, BREW.accent);
}

static void graph_free(lv_event_t *e) { lv_mem_free(lv_obj_get_user_data(lv_event_get_target(e))); }

lv_obj_t *graph_create(lv_obj_t *parent, int w, int h) {
  lv_obj_t *o = container(parent, w, h, 0);
  graph_t *g = lv_mem_alloc(sizeof *g);
  memset(g, 0, sizeof *g);
  lv_obj_set_user_data(o, g);
  lv_obj_add_event_cb(o, graph_draw, LV_EVENT_DRAW_MAIN, NULL);
  lv_obj_add_event_cb(o, graph_free, LV_EVENT_DELETE, NULL);
  return o;
}

void graph_set(lv_obj_t *o, const uint8_t *bar, const uint8_t *flow, int count, int width) {
  *(graph_t *)lv_obj_get_user_data(o) = (graph_t){bar, flow, count, width};
  lv_obj_invalidate(o);
}
