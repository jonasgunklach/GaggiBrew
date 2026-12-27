#include "demo_source.h"
#include <math.h>
#include "settings.h"
#include "ui/ui.h"

enum { HEAT, READY, SHOT, REST, STEAM, SCENES };
static const uint32_t duration_ms[SCENES] = {12000, 5000, 29000, 9000, 20000};
static int scene;
static bool resting; /* played once: stay at Ready until skipped */
static uint32_t scene_time, mode_time, last_ms;
static ui_mode_t last_mode;
static float on_scale = 186.4f, tare; /* a cup */

static float clampf(float v, float lo, float hi) { return v < lo ? lo : v > hi ? hi : v; }
static float lerp(float a, float b, float t) { return a + (b - a) * clampf(t, 0, 1); }

void demo_tare(void) { tare = on_scale; }

void demo_next_scene(void) {
  resting = false;
  scene = (scene + 1) % SCENES;
  scene_time = 0;
}

static void special_mode(ui_mode_t mode, float brew_c, machine_state_t *s) {
  static const float run_s[] = {0, 20, 8, 25};
  float t = mode_time / 1000.0f - 6; /* time to look around before the switch flips */
  if (mode == MODE_DESCALE) t -= 6;
  s->temperature = brew_c;
  s->brew_active = t >= 0 && t < run_s[mode];
  if (!s->brew_active) return;
  if (mode == MODE_MANUAL) {
    s->pump_flow = ui_manual_flow() / 10.0f;
    s->pressure = lerp(0, s->pump_flow * 3, t / 4);
    s->weight = clampf(t - 4, 0, 99) * s->pump_flow * 0.8f;
  } else if (mode == MODE_FLUSH) {
    s->pressure = lerp(0, 8, t / 3);
  } else {
    s->descale_percent = lerp(0, 100, t / 20);
  }
}

void demo_read(uint32_t now_ms, machine_state_t *out) {
  const float brew_c = active_profile()->v[BREW_C], yield = profile_yield(active_profile()) / 10.0f;
  uint32_t passed = now_ms - last_ms;
  last_ms = now_ms;
  machine_state_t s = {.scales_present = true, .demo = true, .temperature = brew_c, .water_level = 72,
                       .uptime_s = now_ms / 1000, .weight = on_scale - tare};

  ui_mode_t mode = ui_mode();
  if (mode != last_mode) mode_time = 0;
  last_mode = mode;
  if (mode != MODE_BREW) {
    if (!ui_menu_open()) mode_time += passed;
    special_mode(mode, brew_c, &s);
    *out = s;
    return;
  }

  if (!ui_menu_open()) scene_time += passed; /* the scenes wait while a menu is open */
  if (scene_time >= duration_ms[scene] && !resting) {
    demo_next_scene();
    if (scene == HEAT) scene = READY, resting = true;
  }
  float t = scene_time / 1000.0f, wobble = sinf(now_ms / 700.0f);
  switch (scene) {
    case HEAT:
      s.temperature = lerp(24, brew_c, 1 - powf(1 - clampf(t / 11, 0, 1), 1.7f));
      break;
    case READY:
      s.temperature += 0.2f * wobble;
      break;
    case SHOT: {
      s.brew_active = true;
      s.temperature += 0.3f * wobble;
      if (t < 8) s.pressure = lerp(0, 3, t / 3);            /* preinfusion */
      else if (t < 11) s.pressure = lerp(3, 9, (t - 8) / 3);
      else s.pressure = lerp(9, 6, (t - 11) / 18) + 0.05f * wobble;
      s.pump_flow = t < 8 ? lerp(4, 1, t / 6) : lerp(1.4f, 2.1f, (t - 8) / 20);
      float w = clampf(t - 7, 0, 22);
      s.weight = (yield + 0.4f) * powf(w / 22, 1.15f);
      s.weight_flow = w > 0 ? lerp(0.6f, 2.0f, w / 12) : 0;
      break;
    }
    case REST:
      s.weight = yield + 0.4f;
      break;
    case STEAM:
      s.steam_active = true;
      s.temperature = lerp(brew_c, settings.steam_c, t / 11);
      s.pressure = lerp(0.2f, 2.0f, (t - 2) / 9);
      break;
  }
  *out = s;
}
