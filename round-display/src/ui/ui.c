/* Main screen: home, brewing, steam, scale, manual, flush and descale share one layout. */
#include "ui.h"
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "parts.h"
#include "shots.h"

typedef struct {
  lv_obj_t *box, *value, *caption;
} chip_t;

static const ui_host_t *host;
static lv_obj_t *stage, *ring, *title, *big, *unit, *body, *main_btn, *main_text, *side_btn, *menu_icon, *close_icon;
static lv_obj_t *live_graph;
static chip_t left, right;
static lv_obj_t *done, *done_time, *done_weight, *done_flow, *cookie;
static lv_obj_t *notice, *notice_cookie, *notice_text;

static lv_obj_t *ambient, *ambient_text;
static screen_t idle_state;

static view_t view;
static machine_state_t state;
static bool was_brewing, was_steaming, have_result, graph_view, show_pressure;
static uint32_t shot_start, shot_end, notice_until, now;
static float result_weight;
static int manual_flow = 20, descale_step;

/* Shot history. When full, every second point is dropped and the spacing doubles. */
#define HISTORY 120
static uint8_t hist_bar[HISTORY], hist_flow[HISTORY];
static int hist_count;
static uint32_t hist_step, hist_next;

static const char *const DESCALE_STEPS[] = {
    "Fill the tank with\nwater and descaler",
    "Lock in the\nblind basket",
    "Put a 2 litre jug under\nthe wand and open\nthe steam valve",
    "Flip the brew switch\nto start",
};
#define DESCALE_LAST 3

ui_mode_t ui_mode(void) {
  return view == VIEW_MANUAL ? MODE_MANUAL : view == VIEW_FLUSH ? MODE_FLUSH
         : view == VIEW_DESCALE ? MODE_DESCALE : MODE_BREW;
}
int ui_manual_flow(void) { return manual_flow; }
bool ui_menu_open(void) { return list_is_open() || dial_is_open() || rename_is_open(); }

static void close_menus(void) {
  list_close();
  dial_close();
  rename_close();
}

void show_view(view_t v) {
  view = v;
  descale_step = 0;
}

void ui_go_home(void) {
  close_menus();
  show_view(VIEW_HOME);
  have_result = false;
}

void ui_message(const char *text) {
  bool same = is_shown(notice) && !strcmp(lv_label_get_text(notice_text), text);
  set_text(notice_text, text);
  set_shown(notice, true);
  if (!same) cookie_pop(notice_cookie); /* the machine repeats its messages */
  notice_until = now + 1800;
}

int ui_brightness(void) { return dial_value(&settings.brightness); }

/* ---- Burn-in protection ----
 * Awake: the whole picture shifts a few pixels every minute, so edges do not stay put.
 * Ambient: black, with only a small dim text that moves around. Off: all pixels dark. */
#define MOVE_EVERY_MS 60000

void ui_set_idle(screen_t s) {
  if (s == idle_state) return;
  idle_state = s;
  if (s != SCREEN_ON) {
    close_menus();
    have_result = false;
  }
  set_shown(ambient, s != SCREEN_ON);
  set_shown(ambient_text, s == SCREEN_AMBIENT);
  set_shown(stage, s == SCREEN_ON);
}

static void protect_pixels(void) {
  static const int8_t shift[][2] = {{0, 0}, {3, 0}, {3, 3}, {0, 3}, {-3, 3}, {-3, 0}, {-3, -3}, {0, -3}, {3, -3}};
  uint32_t minute = now / MOVE_EVERY_MS;
  static uint32_t last_minute;
  if (idle_state == SCREEN_AMBIENT) {
    char text[64];
    snprintf(text, sizeof text, "%s\n%s", lv_label_get_text(title), is_shown(big) ? lv_label_get_text(big) : "");
    set_text(ambient_text, text);
    float a = minute * 2.4f; /* jumps far enough that no spot repeats soon */
    lv_obj_align(ambient_text, LV_ALIGN_CENTER, lroundf(110 * cosf(a)), lroundf(130 * sinf(a)));
  } else if (minute != last_minute) {
    last_minute = minute;
    const int8_t *s = shift[minute % (sizeof shift / sizeof *shift)];
    lv_obj_set_style_translate_x(stage, s[0], 0);
    lv_obj_set_style_translate_y(stage, s[1], 0);
  }
}

/* The first touch only wakes the screen. */
static void on_wake(lv_event_t *e) { lv_indev_wait_release(lv_indev_get_act()); }

/* ---- Touch ---- */
static bool switches_on(void) { return state.brew_active || state.steam_active; }

static void on_main_btn(lv_event_t *e) {
  if (state.link == LINK_NONE) host->start_demo();
  if (state.link != LINK_OK || switches_on()) return;
  switch (view) {
    case VIEW_HOME: list_open(PAGE_PROFILES); break;
    case VIEW_SCALE: host->tare(); break;
    case VIEW_DESCALE:
      if (descale_step < DESCALE_LAST) descale_step++;
      break;
    default: break;
  }
}
static void leave_view(void) {
  /* Leaving a cleaning or manual screen with the switch on would start a normal shot. */
  if (!switches_on()) show_view(VIEW_HOME);
}
static void on_side_btn(lv_event_t *e) {
  if (state.link != LINK_OK || switches_on()) return;
  if (view == VIEW_HOME) list_open(PAGE_MENU);
  else leave_view();
}
static void on_left_chip(lv_event_t *e) {
  int *v = active_profile()->v;
  if (state.brew_active) host->tare(); /* reset the weight at the first drops */
  else if (view == VIEW_SCALE)
    dial_open(&(number_t){"Dose", "grams", "Ground coffee in the basket", &v[DOSE], 50, 300, 1, 1, false});
  else if (state.steam_active)
    dial_open(&(number_t){"Steam", "\xC2\xB0" "C", "For all profiles", &settings.steam_c, 110, 165, 1, 0, false});
  else if (view == VIEW_HOME)
    dial_open(&(number_t){"Brew temperature", "\xC2\xB0" "C", "For this profile", &v[BREW_C], 80, 100, 1, 0, false});
}
static void on_right_chip(lv_event_t *e) {
  if (switches_on()) return;
  if (view == VIEW_HOME) show_pressure = !show_pressure;
  else if (view == VIEW_SCALE) list_open(PAGE_SHOT);
}
static void on_stage_click(lv_event_t *e) {
  if (state.brew_active && view == VIEW_HOME) graph_view = !graph_view;
}
static void on_stage_hold(lv_event_t *e) {
  if (host->long_press && state.link == LINK_OK && view != VIEW_MANUAL) host->long_press();
}
static void on_stage_ring(lv_event_t *e) {
  float f;
  if (view == VIEW_MANUAL && ring_touched(e, &f)) manual_flow = lroundf(f * MANUAL_MAX_FLOW);
}
static void on_done_click(lv_event_t *e) { have_result = false; }
static void on_notice_click(lv_event_t *e) { notice_until = now; }

/* ---- Layout ---- */
static chip_t chip(int x, lv_event_cb_t cb) {
  chip_t c;
  c.box = button(stage, 136, 80, x, 64, cb, NULL);
  lv_obj_set_style_radius(c.box, 28, 0);
  c.value = label(c.box, &font_large, COL_TEXT, 0, -13);
  c.caption = label(c.box, &font_small, COL_TEXT, 0, 20);
  return c;
}

void ui_create(const ui_host_t *h) {
  host = h;
  lv_obj_t *scr = lv_scr_act();
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

  stage = overlay(leave_view);
  set_shown(stage, true);
  lv_obj_add_event_cb(stage, on_stage_click, LV_EVENT_SHORT_CLICKED, NULL);
  lv_obj_add_event_cb(stage, on_stage_hold, LV_EVENT_LONG_PRESSED, NULL);
  lv_obj_add_event_cb(stage, on_stage_ring, LV_EVENT_PRESSED, NULL);
  lv_obj_add_event_cb(stage, on_stage_ring, LV_EVENT_PRESSING, NULL);
  lv_obj_add_event_cb(stage, on_stage_ring, LV_EVENT_RELEASED, NULL);
  ring = ring_create(stage);
  title = label(stage, &font_large, COL_TEXT, 0, -142);
  big = label(stage, &font_numbers, COL_TEXT, 0, -64);
  unit = label(stage, &font_small, COL_TEXT, 0, 4);
  body = label(stage, &font_medium, COL_TEXT, 0, -10);
  live_graph = graph_create(stage, 330, 108);
  lv_obj_align(live_graph, LV_ALIGN_CENTER, 0, -38);
  left = chip(-71, on_left_chip);
  right = chip(71, on_right_chip);

  /* Split button: the main action, and the menu or a cross to leave. */
  main_btn = button(stage, 246, 62, -33, 148, on_main_btn, NULL);
  main_text = label(main_btn, &font_small, COL_INK, 0, 0);
  side_btn = button(stage, 60, 62, 126, 148, on_side_btn, NULL);
  menu_icon = container(side_btn, 24, 20, 0);
  lv_obj_center(menu_icon);
  for (int i = 0; i < 3; i++) {
    lv_obj_t *line = container(menu_icon, 24, 4, 2);
    lv_obj_set_y(line, i * 8);
    lv_obj_set_style_bg_color(line, COL_INK, 0);
  }
  close_icon = label(side_btn, &font_large, COL_INK, 0, -4);
  lv_label_set_text(close_icon, "x");

  done = overlay(NULL);
  lv_obj_add_event_cb(done, on_done_click, LV_EVENT_CLICKED, NULL);
  cookie = cookie_create(done, 450, COL(READY.accent));
  lv_color_t ink = COL(0x0B2A05);
  lv_label_set_text(label(done, &font_large, ink, 0, -112), "Shot done");
  done_time = label(done, &font_numbers, ink, 0, -34);
  lv_label_set_text(label(done, &font_small, ink, 0, 34), "seconds");
  done_weight = label(done, &font_large, ink, 0, 82);
  done_flow = label(done, &font_small, ink, 0, 122);

  list_init();
  dial_init();
  rename_init();

  ambient = overlay(NULL);
  lv_obj_add_event_cb(ambient, on_wake, LV_EVENT_PRESSED, NULL);
  ambient_text = label(ambient, &font_medium, COL(0x9A8D84), 0, 0);

  notice = overlay(NULL);
  lv_obj_add_event_cb(notice, on_notice_click, LV_EVENT_CLICKED, NULL);
  notice_cookie = cookie_create(notice, 400, COL(HEAT.accent));
  notice_text = label(notice, &font_large, COL_INK, 0, 0);
  lv_obj_set_style_text_line_space(notice_text, 4, 0);
}

/* ---- What each view shows ---- */
static void look(const tone_t *t, const char *name, const char *button_text, bool button_works, bool side) {
  lv_color_t box = COL(t->container), text = COL(t->on_container);
  set_text_color(title, COL(t->accent));
  set_text_color(unit, COL(t->accent));
  set_text(title, name);
  chip_t *chips[] = {&left, &right};
  for (int i = 0; i < 2; i++) {
    set_bg(chips[i]->box, box);
    set_text_color(chips[i]->value, text);
    set_text_color(chips[i]->caption, text);
  }
  /* Filled = button. Dark = just a label. */
  set_text(main_text, button_text);
  set_bg(main_btn, button_works ? COL(t->accent) : box);
  set_text_color(main_text, button_works ? COL_INK : text);
  set_bg(side_btn, COL(t->accent));
  set_shown(side_btn, side);
  lv_obj_set_x(main_btn, side ? -33 : 0);
  set_shown(menu_icon, view == VIEW_HOME);
  set_shown(close_icon, view != VIEW_HOME);
}

/* Either the big number with its unit, a text, or the live graph. */
static void show_middle(lv_obj_t *which, bool chips) {
  set_shown(big, which == big);
  set_shown(unit, which != body);
  lv_obj_set_y(unit, which == live_graph ? -111 : 4);
  set_shown(body, which == body);
  set_shown(live_graph, which == live_graph);
  set_shown(left.box, chips);
  set_shown(right.box, chips);
}

static void set_chips(float a, int da, const char *sa, const char *ca, float b, int db, const char *sb, const char *cb) {
  set_number(left.value, a, da, sa);
  set_text(left.caption, ca);
  set_number(right.value, b, db, sb);
  set_text(right.caption, cb);
}

static float shot_seconds(void) { return (now - shot_start) / 1000.0f; }

static void view_brewing(void) {
  char goal[24];
  float yield = profile_yield(active_profile()) / 10.0f;
  bool stops = active_profile()->v[STOP_ON_WEIGHT];
  if (stops) snprintf(goal, sizeof goal, "of %.*f g", yield == floorf(yield) ? 0 : 1, (double)yield);
  else snprintf(goal, sizeof goal, "grams");
  look(&BREW, "Brewing", active_profile()->name, false, false);
  show_middle(graph_view ? live_graph : big, true);
  if (graph_view) {
    char line[40];
    set_number(title, shot_seconds(), 1, " s");
    snprintf(line, sizeof line, "%.1f ml/s   %.0f\xC2\xB0", (double)state.pump_flow, (double)state.temperature);
    set_text(unit, line);
  } else {
    set_number(big, shot_seconds(), 1, "");
    set_text(unit, state.scales_present ? "seconds" : "seconds, weight is a guess");
  }
  set_chips(state.weight, 1, "", goal, state.pressure, 1, "", "bar");
  ring_set(ring, yield > 0 ? state.weight / yield : 0, COL(BREW.accent), COL(BREW.container), true);
}

static void view_unlinked(void) {
  bool none = state.link == LINK_NONE, sw = state.link == LINK_SWITCH_OFF;
  look(none ? &HEAT : &PLAIN, none ? "Not connected" : sw ? "Brew switch on" : "Connecting",
       none ? "Show demo" : sw ? "Waiting" : "One moment", none, false);
  show_middle(body, false);
  set_text(body, none ? "No signal from\nthe Gaggia.\n\nThe machine itself\nmay still be hot."
                 : sw ? "Switch it off,\nthen the display\ncan join in." : "Reading profiles\nand settings");
  ring_set(ring, 0, COL(HEAT.accent), COL(none ? HEAT.container : PLAIN.container), false);
}

static void view_home(void) {
  bool steam = state.steam_active;
  float target = steam ? settings.steam_c : active_profile()->v[BREW_C];
  bool ready = state.temperature >= target - READY_BAND_C;
  bool hot = !steam && state.temperature > target + 4;
  bool dry = state.water_level < LOW_WATER_PERCENT;
  bool warming = settings.warmup && state.uptime_s < WARMUP_S;
  const tone_t *t = steam ? &STEAM : dry || hot || !ready || warming ? &HEAT : &READY;
  look(t, dry ? "Add water" : hot ? "Too hot" : steam ? (ready ? "Steam ready" : "Steam")
          : !ready ? "Heating" : warming ? "Warming up" : "Ready",
       active_profile()->name, !steam, !steam);
  show_middle(big, true);
  set_number(big, state.temperature, state.temperature < 99.95f ? 1 : 0, "");
  char on[32];
  snprintf(on, sizeof on, "\xC2\xB0" "C  -  on %u min", (unsigned)(state.uptime_s / 60));
  set_text(unit, on);
  if (steam || show_pressure) set_chips(target, 0, "\xC2\xB0", "target", state.pressure, 1, "", "bar");
  else set_chips(target, 0, "\xC2\xB0", "target", state.water_level, 0, "%", "water");
  /* Wavy while heating, smooth once ready. */
  ring_set(ring, (state.temperature - 20) / (target - 20), COL(t->accent), COL(t->container), !ready);
}

static void view_scale(void) {
  float dose = active_profile()->v[DOSE] / 10.0f, yield = profile_yield(active_profile()) / 10.0f;
  look(&PLAIN, "Scale", "Tare", true, true);
  show_middle(big, true);
  set_number(big, state.weight, 1, "");
  set_text(unit, state.scales_present ? "grams" : "no scale connected");
  set_chips(dose, 1, "", "dose", yield, 1, "", "in the cup");
  ring_set(ring, dose > 0 ? state.weight / dose : 0, COL(PLAIN.accent), COL(PLAIN.container), false);
}

static void view_manual(void) {
  char line[32];
  look(&BREW, "Manual", state.brew_active ? "Slide the ring" : "Flip brew switch", false, !state.brew_active);
  show_middle(big, true);
  set_number(big, manual_flow / 10.0f, 1, "");
  if (state.brew_active) snprintf(line, sizeof line, "ml/s  -  %.0f s", (double)shot_seconds());
  else snprintf(line, sizeof line, "ml/s  -  %.0f\xC2\xB0", (double)state.temperature);
  set_text(unit, line);
  set_chips(state.weight, 1, "", "grams", state.pressure, 1, "", "bar");
  ring_set(ring, (float)manual_flow / MANUAL_MAX_FLOW, COL(BREW.accent), COL(BREW.container), false);
}

static void view_flush(void) {
  look(&STEAM, "Flush", state.brew_active ? "Switch off to stop" : "Flip brew switch", false, !state.brew_active);
  show_middle(state.brew_active ? big : body, false);
  set_text(body, "Rinse: portafilter out\n\nBackflush: lock in the\nblind basket");
  set_number(big, shot_seconds(), 0, "");
  set_text(unit, "seconds");
  ring_set(ring, state.brew_active ? state.pressure / 10 : 0, COL(STEAM.accent), COL(STEAM.container), true);
}

static void view_descale(void) {
  char step[16];
  bool finished = state.descale_percent >= 100;
  if (state.brew_active) {
    look(&STEAM, finished ? "Finished" : "Descaling", finished ? "Switch brew off" : "Keep switch on", false, false);
    show_middle(big, !finished);
    set_number(big, state.descale_percent, 0, "");
    set_text(unit, "percent");
    set_chips(shot_seconds() / 60, 0, "", "minutes", state.water_level, 0, "%", "water");
    if (!finished && state.water_level < LOW_WATER_PERCENT) set_text(title, "Add fresh water");
    ring_set(ring, state.descale_percent / 100.0f, COL(STEAM.accent), COL(STEAM.container), !finished);
    return;
  }
  bool last = descale_step == DESCALE_LAST;
  snprintf(step, sizeof step, "Step %d of %d", descale_step + 1, DESCALE_LAST + 1);
  look(&STEAM, "Descale", last ? "Flip brew switch" : "Next", !last, true);
  show_middle(body, false);
  char text[96];
  snprintf(text, sizeof text, "%s\n\n%s", step, DESCALE_STEPS[descale_step]);
  set_text(body, text);
  ring_set(ring, (descale_step + 1.0f) / (DESCALE_LAST + 1), COL(STEAM.accent), COL(STEAM.container), false);
}

static void show_done(void) {
  float seconds = (shot_end - shot_start) / 1000.0f;
  set_number(done_time, seconds, 1, "");
  set_number(done_weight, result_weight, 1, " g");
  set_number(done_flow, seconds > 0 ? result_weight / seconds : 0, 1, " g/s avg");
  if (!is_shown(done)) cookie_pop(cookie);
}

/* ---- Shot history ---- */
static void record_shot(void) {
  if (now < hist_next) return;
  if (hist_count == HISTORY) {
    for (int i = 0; i < HISTORY / 2; i++) {
      hist_bar[i] = hist_bar[i * 2];
      hist_flow[i] = hist_flow[i * 2];
    }
    hist_count = HISTORY / 2;
    hist_step *= 2;
  }
  hist_bar[hist_count] = LV_CLAMP(0, lroundf(state.pressure * 10), 250);
  hist_flow[hist_count++] = LV_CLAMP(0, lroundf(state.pump_flow * 10), 250);
  hist_next = now + hist_step;
  graph_set(live_graph, hist_bar, hist_flow, hist_count, HISTORY);
}

/* Add the finished shot to the log. */
static void log_shot(void) {
  if (shot_end - shot_start < SHOT_MIN_MS || hist_count < 2) return;
  const profile_t *p = active_profile();
  shot_t r = {.demo = state.demo, .temperature = p->v[BREW_C], .dose = p->v[DOSE],
              .target = p->v[STOP_ON_WEIGHT] && view != VIEW_MANUAL ? profile_yield(p) : 0,
              .weight = state.scales_present ? LV_MAX(0, lroundf(result_weight * 10)) : 0,
              .time = (shot_end - shot_start) / 100};
  snprintf(r.profile, sizeof r.profile, "%s", view == VIEW_MANUAL ? "Manual" : p->name);
  r.points = LV_MIN(hist_count, SHOT_POINTS);
  for (int i = 0; i < r.points; i++) {
    int from = i * (hist_count - 1) / (r.points - 1);
    r.bar[i] = hist_bar[from];
    r.flow[i] = hist_flow[from];
  }
  for (int i = 0; i < hist_count; i++) r.max_bar = LV_MAX(r.max_bar, hist_bar[i]);
  shots_add(&r);
}

void ui_update(uint32_t now_ms, const machine_state_t *s) {
  now = now_ms;
  state = *s;
  if (s->link != LINK_OK) {
    /* A shot that was running is not logged: nobody knows how it ended. */
    if (ui_menu_open()) close_menus();
    was_brewing = was_steaming = have_result = false;
    if ((int32_t)(now - notice_until) >= 0) set_shown(notice, false);
    set_shown(done, false);
    protect_pixels();
    view_unlinked();
    return;
  }
  bool brew_start = s->brew_active && !was_brewing, brew_end = !s->brew_active && was_brewing;
  bool steam_start = s->steam_active && !was_steaming;
  was_brewing = s->brew_active;
  was_steaming = s->steam_active;

  /* The switches on the machine always win over menus. */
  if (brew_start || steam_start) {
    close_menus();
    have_result = false;
    if (view == VIEW_SCALE || steam_start) show_view(VIEW_HOME);
  }
  if (brew_start) {
    shot_start = hist_next = now;
    hist_count = 0;
    hist_step = 400;
  }
  if (s->brew_active) {
    result_weight = s->weight;
    record_shot();
  }
  if (brew_end) {
    shot_end = now;
    have_result = view == VIEW_HOME || view == VIEW_MANUAL;
    if (have_result) log_shot();
    if (view == VIEW_DESCALE) show_view(VIEW_HOME);
  }
  if (settings.home_on_finish && now - shot_end >= HOME_ON_FINISH_MS) have_result = false;
  if (ui_menu_open() && lv_disp_get_inactive_time(NULL) > MENU_IDLE_MS) close_menus();
  if ((int32_t)(now - notice_until) >= 0) set_shown(notice, false);

  if (have_result) show_done();
  set_shown(done, have_result);
  protect_pixels();
  if (have_result || ui_menu_open()) return; /* covered: draw nothing below */

  switch (view) {
    case VIEW_HOME: s->brew_active ? view_brewing() : view_home(); break;
    case VIEW_SCALE: view_scale(); break;
    case VIEW_MANUAL: view_manual(); break;
    case VIEW_FLUSH: view_flush(); break;
    case VIEW_DESCALE: view_descale(); break;
  }
}
