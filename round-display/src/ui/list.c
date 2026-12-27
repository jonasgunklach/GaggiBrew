/* All menus: lists of cards. build() below is the whole menu tree. */
#include <stdio.h>
#include <string.h>
#include "parts.h"
#include "shots.h"
#include "ui.h"

#define MAX_ROWS 14
#define CARD_WIDTH 360 /* one length for all; must be even */
typedef enum { ROW_NONE, ROW_PAGE, ROW_ACTION, ROW_TOGGLE, ROW_CHOICE, ROW_NUMBER, ROW_PROFILE, ROW_SHOT } kind_t;
typedef struct {
  kind_t kind;
  page_t page;
  void (*action)(void);
  int *value;
  const char *const *names; /* choice */
  int count, first;         /* choice */
  number_t number;
  lv_obj_t *card;
} row_t;

static lv_obj_t *screen, *list;
static row_t rows[MAX_ROWS];
static int row_count;
static page_t page;
static const tone_t *tone;
static page_t parent;
static bool has_parent;

/* The log shows a few shots at a time, to save memory. */
#define LOG_ROWS 10
static int log_first, log_shot;

static const char *const CURVES[] = {"Slow start and end", "Slow start", "Slow end", "Steady", "Instant"};
static const char *const RATIOS[] = {"1:1", "1:2", "1:3", "1:4"};
static const char *const FLOW_BAR[] = {"Pressure", "Flow"};

/* ---- Cards ---- */
static lv_obj_t *card(int h) {
  lv_obj_t *c = container(list, CARD_WIDTH, h, 36);
  lv_obj_add_flag(c, LV_OBJ_FLAG_SNAPPABLE);
  return c;
}

/* On = filled and squarer, off = dark and rounder. */
static void style_card(row_t *r, const char *info, bool on) {
  lv_obj_set_style_bg_color(r->card, COL(on ? tone->accent : PLAIN.container), 0);
  lv_obj_set_style_radius(r->card, on ? 26 : 42, 0);
  lv_obj_t *name = lv_obj_get_child(r->card, 0), *sub = lv_obj_get_child(r->card, 1);
  lv_obj_set_style_text_color(name, on ? COL_INK : COL_TEXT, 0);
  if (!sub) return;
  lv_obj_set_style_text_color(sub, on ? COL(tone->container) : COL(tone->accent), 0);
  lv_label_set_text(sub, info);
}

static void show_row(row_t *r) {
  char buf[40], n[16];
  switch (r->kind) {
    case ROW_TOGGLE: style_card(r, *r->value ? "On" : "Off", *r->value); break;
    case ROW_CHOICE: style_card(r, r->names[LV_CLAMP(0, *r->value - r->first, r->count - 1)], false); break;
    case ROW_NUMBER:
      number_text(&r->number, *r->value, n, sizeof n);
      snprintf(buf, sizeof buf, n[0] == 'O' ? "%s" : "%s %s", n, r->number.unit);
      style_card(r, buf, false);
      break;
    case ROW_PROFILE: {
      const profile_t *p = &settings.profiles[r->count];
      number_text(&(number_t){.decimals = 1}, p->v[DOSE], n, sizeof n);
      int y = profile_yield(p);
      snprintf(buf, sizeof buf, "%d\xC2\xB0   %s > %d.%d g", p->v[BREW_C], n, y / 10, y % 10);
      style_card(r, buf, r->count == settings.active);
      break;
    }
    default: break;
  }
}

static void go(void *p) { list_open((page_t)(intptr_t)p); }
static void rebuild(void *unused) { list_refresh(); }
/* Later, because the card that was tapped is deleted. */
static void go_later(page_t p) { lv_async_call(go, (void *)(intptr_t)p); }

static void on_click(lv_event_t *e) {
  row_t *r = lv_event_get_user_data(e);
  switch (r->kind) {
    case ROW_PAGE: go_later(r->page); break;
    case ROW_ACTION: r->action(); break;
    case ROW_TOGGLE: *r->value = !*r->value; show_row(r); break;
    case ROW_CHOICE:
      *r->value = r->first + (*r->value - r->first + 1) % r->count;
      show_row(r);
      if (r->names == FLOW_BAR) lv_async_call(rebuild, NULL); /* other units below */
      break;
    case ROW_NUMBER: dial_open(&r->number); break;
    case ROW_PROFILE:
      settings.active = r->count;
      list_close();
      break;
    case ROW_SHOT:
      log_shot = r->count;
      go_later(PAGE_LOG_SHOT);
      break;
    default: break;
  }
}

static void on_hold(lv_event_t *e) {
  row_t *r = lv_event_get_user_data(e);
  settings.active = r->count;
  lv_indev_wait_release(lv_indev_get_act());
  go_later(PAGE_EDIT);
}

static row_t *add(kind_t kind, const char *name, const char *info) {
  LV_ASSERT(row_count < MAX_ROWS);
  row_t *r = &rows[row_count++];
  *r = (row_t){.kind = kind, .card = card(88)};
  lv_obj_add_flag(r->card, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_style_radius(r->card, 16, LV_STATE_PRESSED);
  lv_obj_add_event_cb(r->card, on_click, LV_EVENT_CLICKED, r);
  bool two = info != NULL;
  lv_label_set_text(label(r->card, &font_medium, COL_TEXT, 0, two ? -16 : 0), name);
  if (two) label(r->card, &font_small, COL_TEXT, 0, 19);
  style_card(r, info, false);
  return r;
}
static void to_page(const char *name, const char *info, page_t p) { add(ROW_PAGE, name, info)->page = p; }
static void action(const char *name, const char *info, void (*fn)(void)) { add(ROW_ACTION, name, info)->action = fn; }
static void toggle(const char *name, int *v) {
  row_t *r = add(ROW_TOGGLE, name, "");
  r->value = v;
  show_row(r);
}
static void choice(const char *name, int *v, const char *const *names, int count, int first) {
  row_t *r = add(ROW_CHOICE, name, "");
  r->value = v;
  r->names = names;
  r->count = count;
  r->first = first;
  show_row(r);
}
static void number(const char *name, int *v, const char *unit, int min, int max, int step, int decimals,
                   bool zero_is_off, const char *hint) {
  row_t *r = add(ROW_NUMBER, name, "");
  r->value = v;
  r->number = (number_t){name, unit, hint, v, min, max, step, decimals, zero_is_off};
  show_row(r);
}
/* Common kinds of profile values */
static void seconds(const char *name, int *v, const char *hint) { number(name, v, "seconds", 0, 90, 1, 0, false, hint); }
static void bar(const char *name, int *v, const char *hint, bool off) { number(name, v, "bar", 0, 120, 1, 1, off, hint); }
static void flow(const char *name, int *v, const char *hint, bool off) { number(name, v, "ml/s", 0, 100, 1, 1, off, hint); }
static void grams(const char *name, int *v, const char *hint) { number(name, v, "grams", 0, 1000, 1, 1, true, hint); }

static void go_back(void);
static void on_header(lv_event_t *e) { go_back(); }

static void header(const char *title, bool back, page_t to) {
  has_parent = back;
  parent = to;
  lv_obj_t *l = label(list, &font_medium, COL(tone->accent), 0, 0);
  lv_label_set_text_fmt(l, "<  %s", title);
  lv_obj_add_flag(l, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_ext_click_area(l, 24);
  lv_obj_add_event_cb(l, on_header, LV_EVENT_CLICKED, NULL);
}

static void graph_card(const uint8_t *p, const uint8_t *f, int points, int total) {
  lv_obj_t *c = card(184);
  lv_obj_set_style_bg_color(c, COL(0x1C1512), 0);
  lv_obj_t *g = graph_create(c, 300, 116);
  lv_obj_align(g, LV_ALIGN_CENTER, 0, -18);
  graph_set(g, p, f, points, points);
  char buf[16];
  lv_label_set_text(label(c, &font_small, COL(BREW.accent), -96, 66), "bar");
  snprintf(buf, sizeof buf, "%d s", total);
  lv_label_set_text(label(c, &font_small, COL(PLAIN.accent), 0, 66), buf);
  lv_label_set_text(label(c, &font_small, COL(STEAM.accent), 96, 66), "ml/s");
}

static void curve_card(void) {
  static uint8_t p[60], f[60];
  int total = profile_curve(active_profile(), p, f, 60);
  graph_card(p, f, 60, total);
}

/* ---- Shot log ---- */
static void fact(const char *value, const char *name) { /* like a row, but not to tap */
  row_t *r = add(ROW_NONE, value, name);
  lv_obj_clear_flag(r->card, LV_OBJ_FLAG_CLICKABLE);
}
static void newer(void) { log_first -= LOG_ROWS; go_later(PAGE_LOG); }
static void older(void) { log_first += LOG_ROWS; go_later(PAGE_LOG); }
static void open_log(void) { log_first = 0; go_later(PAGE_LOG); }
static void clear_log(void) {
  shots_clear();
  list_close();
  ui_message("Shot log\ncleared");
}

static void build_log(void) {
  char name[48], info[48];
  int n = shots_count();
  if (log_first >= n) log_first = 0;
  header("Shot log", true, PAGE_MENU);
  if (!n) fact("No shots yet", "They appear by themselves");
  if (log_first) action("Newer", NULL, newer);
  for (int i = log_first; i < n && i < log_first + LOG_ROWS; i++) {
    const shot_t *s = shots_get(i);
    snprintf(name, sizeof name, "%d  %s", s->number, s->profile);
    if (s->weight) snprintf(info, sizeof info, "%d s   %d.%d g", (s->time + 5) / 10, s->weight / 10, s->weight % 10);
    else snprintf(info, sizeof info, "%d s", (s->time + 5) / 10);
    add(ROW_SHOT, name, info)->count = i;
  }
  if (log_first + LOG_ROWS < n) action("Older", NULL, older);
  if (n) to_page("Clear log", NULL, PAGE_LOG_CLEAR);
}

static void build_log_shot(void) {
  char a[32], b[48];
  const shot_t *s = shots_get(log_shot);
  tone = &BREW;
  snprintf(a, sizeof a, "Shot %d", s->number);
  header(a, true, PAGE_LOG);
  graph_card(s->bar, s->flow, s->points, (s->time + 5) / 10);
  snprintf(b, sizeof b, "%d\xC2\xB0%s", s->temperature, s->demo ? ", made-up demo shot" : "");
  fact(s->profile, b);
  snprintf(a, sizeof a, "%d.%d s", s->time / 10, s->time % 10);
  fact(a, "Time");
  if (s->weight) {
    snprintf(a, sizeof a, "%d.%d g", s->weight / 10, s->weight % 10);
    int ratio = s->dose ? (s->weight * 10 + s->dose / 2) / s->dose : 0;
    if (s->target) snprintf(b, sizeof b, "Target %d.%d g, 1:%d.%d", s->target / 10, s->target % 10, ratio / 10, ratio % 10);
    else snprintf(b, sizeof b, "Ratio 1:%d.%d", ratio / 10, ratio % 10);
    fact(a, b);
  }
  snprintf(a, sizeof a, "%d.%d bar", s->max_bar / 10, s->max_bar % 10);
  fact(a, "Highest pressure");
}

/* ---- Actions ---- */
static void open_scale(void) { list_close(); show_view(VIEW_SCALE); }
static void open_manual(void) { list_close(); show_view(VIEW_MANUAL); }
static void open_flush(void) { list_close(); show_view(VIEW_FLUSH); }
static void open_descale(void) { list_close(); show_view(VIEW_DESCALE); }
static void rename_active(void) { rename_open(active_profile()->name, sizeof active_profile()->name); }
static void make_startup(void) {
  settings.startup = settings.active;
  ui_message("Starts with\nthis profile");
}
static void load_default(void) {
  settings_reset_profile(settings.active);
  ui_message("Factory\nprofile loaded");
  lv_async_call(rebuild, NULL);
}
static void reset_all(void) {
  settings_reset();
  list_close();
  ui_message("Everything\nreset");
}
static void go_back(void) {
  if (has_parent) go_later(parent);
  else list_close();
}

/* ---- The menu tree ---- */
static void build(void) {
  int *v = active_profile()->v;
  const char *name = active_profile()->name;
  tone = &HEAT;
  switch (page) {
    case PAGE_MENU:
      header("Menu", false, 0);
      action("Scale", "Weigh and tare", open_scale);
      to_page("Shot target", "Dose, ratio, stop", PAGE_SHOT);
      to_page("Edit profile", name, PAGE_EDIT);
      {
        char info[24];
        int n = shots_count();
        snprintf(info, sizeof info, n == 1 ? "%d shot" : "%d shots", n);
        action("Shot log", info, open_log);
      }
      action("Manual brew", "Steer the flow live", open_manual);
      to_page("Clean", "Flush, descale", PAGE_CLEAN);
      to_page("Settings", "Heat, screen, light", PAGE_SETTINGS);
      break;
    case PAGE_PROFILES:
      header("Hold to edit", false, 0);
      for (int i = 0; i < PROFILE_COUNT; i++) {
        row_t *r = add(ROW_PROFILE, settings.profiles[i].name, "");
        r->count = i;
        lv_obj_add_event_cb(r->card, on_hold, LV_EVENT_LONG_PRESSED, r);
        show_row(r);
      }
      break;
    case PAGE_SHOT:
      header("Shot target", true, PAGE_MENU);
      toggle("Stop on weight", &v[STOP_ON_WEIGHT]);
      number("Dose", &v[DOSE], "grams", 50, 300, 1, 1, false, "Ground coffee in the basket");
      choice("Ratio", &v[RATIO], RATIOS, 4, 1);
      grams("Fixed weight", &v[YIELD_OVERRIDE], "Ignores dose and ratio.\n0 = off");
      break;
    case PAGE_EDIT:
      tone = &BREW;
      header(name, true, PAGE_PROFILES);
      curve_card();
      to_page("Pre-infusion", v[PI_ON] ? "On" : "Off", PAGE_PREINFUSION);
      to_page("Soak", v[SK_ON] ? "On" : "Off", PAGE_SOAK);
      to_page("Transition", v[TR_ON] ? "On" : "Off", PAGE_TRANSITION);
      to_page("Profiling", v[PF_ON] ? "On" : "Off", PAGE_PROFILING);
      number("Brew temperature", &v[BREW_C], "\xC2\xB0" "C", 80, 100, 1, 0, false, "For this profile");
      action("Rename", name, rename_active);
      action("Use at startup", settings.startup == settings.active ? "Now: this one" : "Now: another one", make_startup);
      action("Load factory version", "Undo all changes", load_default);
      break;
    case PAGE_PREINFUSION: {
      tone = &BREW;
      bool f = v[PI_IS_FLOW];
      header("Pre-infusion", true, PAGE_EDIT);
      toggle("Pre-infusion", &v[PI_ON]);
      choice("Controlled by", &v[PI_IS_FLOW], FLOW_BAR, 2, 0);
      seconds("Longest time", &v[f ? PI_TIME_F : PI_TIME_P], "Then soaking starts");
      flow("Flow", &v[f ? PI_FLOW_F : PI_FLOW_P], f ? "Target" : "Limit", false);
      bar("Pressure", &v[f ? PI_BAR_F : PI_BAR_P], f ? "Limit" : "Target", false);
      toggle("End at pressure", &v[PI_BAR_ENDS]);
      number("End at volume", &v[PI_FILLED], "ml", 0, 700, 5, 0, true, "Water pumped. 0 = off");
      grams("End at weight", &v[PI_WEIGHT], "First drops in the cup.\n0 = off");
      break;
    }
    case PAGE_SOAK:
      tone = &BREW;
      header("Soak", true, PAGE_EDIT);
      toggle("Soak", &v[SK_ON]);
      seconds("Longest time", &v[v[PI_IS_FLOW] ? SK_TIME_F : SK_TIME_P], "Then the main phase starts");
      bar("Hold pressure", &v[SK_BAR], "0 = off, pump rests", true);
      flow("Hold flow", &v[SK_FLOW], "0 = off, pump rests", true);
      grams("End at weight", &v[SK_WEIGHT], "0 = off");
      bar("End above", &v[SK_ABOVE], "Pressure rises to this.\n0 = off", true);
      bar("End below", &v[SK_BELOW], "Pressure falls to this.\n0 = off", true);
      seconds("Ramp time", &v[RAMP_TIME], "From soak to main phase");
      choice("Ramp shape", &v[RAMP_CURVE], CURVES, 5, 0);
      break;
    case PAGE_TRANSITION:
    case PAGE_PROFILING: {
      bool tr = page == PAGE_TRANSITION;
      int *type = &v[tr ? TR_IS_FLOW : PF_IS_FLOW];
      int *t = &v[tr ? (*type ? TR_F : TR_P) : (*type ? PF_F : PF_P)];
      void (*target)(const char *, int *, const char *, bool) = *type ? flow : bar;
      void (*limit)(const char *, int *, const char *, bool) = *type ? bar : flow;
      tone = &BREW;
      header(tr ? "Transition" : "Profiling", true, PAGE_EDIT);
      toggle(tr ? "Transition" : "Profiling", &v[tr ? TR_ON : PF_ON]);
      choice("Controlled by", type, FLOW_BAR, 2, 0);
      target("Start", &t[0], NULL, false);
      target("End", &t[1], NULL, false);
      if (tr) {
        seconds("Hold time", &t[2], "Stay at the start value");
        limit("Hold limit", &t[3], "0 = off", true);
        t += 2;
      }
      seconds("Slope time", &t[2], "From start to end");
      choice("Slope shape", &t[3], CURVES, 5, 0);
      limit("Limit", &t[4], "0 = off", true);
      break;
    }
    case PAGE_CLEAN:
      tone = &STEAM;
      header("Clean", true, PAGE_MENU);
      action("Flush", "Rinse or backflush", open_flush);
      action("Descale", "About 50 minutes", open_descale);
      break;
    case PAGE_SETTINGS:
      header("Settings", true, PAGE_MENU);
      to_page("Temperature", "Steam, boiler tuning", PAGE_TEMPERATURE);
      to_page("Brewing", "Prefill, brew delta", PAGE_BREWING);
      to_page("Screen", "Brightness, sleep", PAGE_SCREEN);
      to_page("Tank light", settings.led_on ? "On" : "Off", PAGE_LIGHT);
      to_page("Calibration", "Scales, pump", PAGE_CALIBRATION);
      to_page("Reset", "Back to factory", PAGE_RESET);
      break;
    case PAGE_TEMPERATURE:
      header("Temperature", true, PAGE_SETTINGS);
      number("Steam", &settings.steam_c, "\xC2\xB0" "C", 110, 165, 1, 0, false, "For all profiles");
      number("Offset", &settings.offset_c, "\xC2\xB0" "C", 0, 20, 1, 0, false, "Sensor minus real water\ntemperature");
      number("Heater pulse", &settings.hpwr, "HPWR", 50, 1500, 10, 0, false, "Boiler tuning.\nUsually leave as is");
      number("Idle divider", &settings.main_div, "M. DIV", 1, 20, 1, 0, false, "Boiler tuning.\nUsually leave as is");
      number("Brew divider", &settings.brew_div, "B. DIV", 1, 20, 1, 0, false, "Boiler tuning.\nUsually leave as is");
      break;
    case PAGE_BREWING:
      header("Brewing", true, PAGE_SETTINGS);
      toggle("Home after shot", &settings.home_on_finish);
      toggle("Brew delta", &settings.brew_delta);
      toggle("Basket prefill", &settings.prefill);
      break;
    case PAGE_SCREEN:
      header("Screen", true, PAGE_SETTINGS);
      number("Brightness", &settings.brightness, "%", 10, 100, 5, 0, false, "Shows as you turn");
      number("Sleep after", &settings.sleep_min, "minutes", 0, 60, 1, 0, true, "Dims after 2 minutes.\n0 = never fully off");
      toggle("Warm-up notice", &settings.warmup);
      break;
    case PAGE_LIGHT:
      header("Tank light", true, PAGE_SETTINGS);
      toggle("Light", &settings.led_on);
      toggle("Disco while brewing", &settings.led_disco);
      toggle("White", &settings.led_white);
      number("Colour", &settings.led_hue, "colour wheel", 0, 359, 1, 0, false, "0 red, 120 green, 240 blue");
      number("Light level", &settings.led_level, "%", 0, 100, 1, 0, false, NULL);
      break;
    case PAGE_CALIBRATION:
      header("Calibration", true, PAGE_SETTINGS);
      number("Load cell 1", &settings.load_cell_1, "factor", -20000, 20000, 1, 0, false, "Built-in scales only");
      number("Load cell 2", &settings.load_cell_2, "factor", -20000, 20000, 1, 0, false, "Built-in scales only");
      number("Pump zero", &settings.pump_zero, "ml x 10000", 2100, 3100, 5, 0, false, "Water per pump stroke");
      break;
    case PAGE_LOG: build_log(); break;
    case PAGE_LOG_SHOT: build_log_shot(); break;
    case PAGE_LOG_CLEAR:
      header("Clear log?", true, PAGE_LOG);
      to_page("Keep it", NULL, PAGE_LOG);
      action("Clear", "Deletes all shots", clear_log);
      break;
    case PAGE_RESET:
      header("Reset all?", true, PAGE_SETTINGS);
      to_page("Keep everything", NULL, PAGE_SETTINGS);
      action("Reset", "Profiles and settings", reset_all);
      break;
  }
}

static void fill(void) {
  lv_obj_clean(list);
  row_count = 0;
  build();
  lv_obj_update_layout(list);
}

/* Put this row in the middle. */
static void center_row(int i) {
  lv_obj_t *c = rows[i].card;
  lv_obj_scroll_by(list, 0, 233 - (c->coords.y1 + c->coords.y2) / 2, LV_ANIM_OFF);
}

void list_open(page_t p) {
  page_t from = page;
  bool was_open = list_is_open();
  page = p;
  fill();
  int start = 0;
  for (int i = 0; i < row_count; i++) {
    if (was_open && rows[i].kind == ROW_PAGE && rows[i].page == from) start = i; /* coming back */
    if (rows[i].kind == ROW_PROFILE && rows[i].count == settings.active) start = i;
    if (was_open && from == PAGE_LOG_SHOT && rows[i].kind == ROW_SHOT && rows[i].count == log_shot) start = i;
  }
  lv_obj_scroll_to_y(list, 0, LV_ANIM_OFF);
  center_row(start);
  /* At the top, use the whole screen: title, then as many cards as fit. */
  if (start == 0) lv_obj_scroll_to_y(list, 78, LV_ANIM_OFF);
  set_shown(screen, true);
}

void list_refresh(void) {
  if (!list_is_open()) return;
  int y = lv_obj_get_scroll_y(list);
  fill();
  lv_obj_scroll_to_y(list, y, LV_ANIM_OFF);
}

void list_close(void) { set_shown(screen, false); }
bool list_is_open(void) { return is_shown(screen); }

void list_init(void) {
  screen = overlay(go_back);
  list = container(screen, CARD_WIDTH, 466, 0); /* only as wide as the cards: less to redraw */
  lv_obj_center(list);
  lv_obj_set_ext_click_area(list, (466 - CARD_WIDTH) / 2);
  lv_obj_add_flag(list, LV_OBJ_FLAG_SCROLLABLE | LV_OBJ_FLAG_CLICKABLE);
  lv_obj_set_scroll_dir(list, LV_DIR_VER);
  lv_obj_set_scroll_snap_y(list, LV_SCROLL_SNAP_CENTER);
  lv_obj_set_scrollbar_mode(list, LV_SCROLLBAR_MODE_OFF);
  lv_obj_set_flex_flow(list, LV_FLEX_FLOW_COLUMN);
  lv_obj_set_flex_align(list, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_top(list, 150, 0); /* title above, first card in the middle */
  lv_obj_set_style_pad_bottom(list, 190, 0);
  lv_obj_set_style_pad_row(list, 8, 0);
}
