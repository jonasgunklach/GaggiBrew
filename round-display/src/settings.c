#include "settings.h"
#include <math.h>
#include <string.h>

settings_t settings;

/* Factory profiles of the Gaggiuino Gen 2 firmware (src/eeprom_data/default_profiles.h). */
static const profile_t factory[PROFILE_COUNT] = {
    {"IUIUIU Classic",
     {1, 1, 10, 20, 30, 20, 40, 30, 600, 1, 40, 1, 7, 30, 0, 0, 20, 0, 40, 5, 2, 1, 0, 75, 60, 0, 30, 4, 0, 30, 0, 0, 0, 0, 0, 0, 0, 1, 1, 0, 0, 0, 0, 0, 25, 10, 15, 0, 60, 93, 1, 180, 0, 2}},
    {"Londinium",
     {1, 1, 0, 0, 90, 10, 40, 0, 650, 1, 0, 1, 15, 10, 0, 0, 7, 0, 0, 1, 2, 1, 0, 90, 90, 4, 30, 0, 0, 30, 0, 0, 0, 0, 0, 0, 0, 1, 0, 90, 30, 20, 0, 30, 0, 0, 0, 0, 0, 92, 1, 200, 0, 2}},
    {"Adaptive",
     {1, 1, 0, 0, 70, 20, 30, 0, 600, 1, 0, 1, 0, 6, 30, 0, 0, 0, 0, 0, 3, 1, 0, 0, 90, 0, 0, 6, 0, 0, 0, 20, 0, 90, 6, 0, 90, 1, 1, 0, 0, 30, 0, 30, 0, 25, 30, 0, 90, 95, 1, 180, 0, 2}},
    {"Filter 2.1",
     {1, 1, 0, 0, 40, 15, 10, 0, 600, 1, 0, 1, 0, 90, 0, 2, 0, 0, 450, 0, 0, 1, 1, 0, 0, 0, 0, 0, 0, 0, 2, 30, 0, 0, 10, 0, 90, 1, 1, 0, 0, 0, 0, 0, 30, 30, 5, 0, 90, 89, 1, 180, 0, 2}},
    {"Blooming espresso",
     {1, 1, 0, 0, 40, 20, 70, 0, 650, 1, 0, 1, 0, 30, 0, 0, 6, 0, 50, 5, 2, 1, 1, 0, 0, 0, 0, 0, 0, 0, 20, 20, 1, 90, 0, 4, 90, 1, 1, 0, 0, 0, 0, 0, 20, 20, 15, 0, 60, 93, 1, 180, 0, 2}},
};

void settings_reset_profile(int i) { settings.profiles[i] = factory[i]; }

void settings_reset(void) {
  settings = (settings_t){.steam_c = 155, .offset_c = 7, .hpwr = 550, .main_div = 5, .brew_div = 3,
                          .brew_delta = 1, .sleep_min = 16, .brightness = 85,
                          .load_cell_1 = 3920, .load_cell_2 = 4210, .pump_zero = 2225,
                          .led_on = 1, .led_disco = 1, .led_hue = 300, .led_level = 4};
  memcpy(settings.profiles, factory, sizeof factory);
}

bool settings_valid(const settings_t *s) {
  if (s->active < 0 || s->active >= PROFILE_COUNT || s->startup < 0 || s->startup >= PROFILE_COUNT) return false;
  if (s->brightness < 10 || s->brightness > 100 || s->sleep_min < 0 || s->sleep_min > 60) return false;
  for (int i = 0; i < PROFILE_COUNT; i++)
    if (!memchr(s->profiles[i].name, 0, sizeof s->profiles[i].name)) return false;
  return true;
}

profile_t *active_profile(void) { return &settings.profiles[settings.active]; }

int profile_yield(const profile_t *p) {
  return p->v[YIELD_OVERRIDE] >= 10 ? p->v[YIELD_OVERRIDE] : p->v[DOSE] * p->v[RATIO];
}

/* ---- Planned curve, following updateProfilerPhases() in gaggiuino.ino ---- */
typedef struct {
  bool flow;
  float from, to, seconds;
  int curve;
} phase_t;

static float ease(int curve, float t) {
  switch (curve) {
    case CURVE_IN: return t * t;
    case CURVE_OUT: return 1 - (1 - t) * (1 - t);
    case CURVE_IN_OUT: return t < 0.5f ? 2 * t * t : 1 - 2 * (1 - t) * (1 - t);
    case CURVE_LINEAR: return t;
    default: return 1;
  }
}

int profile_curve(const profile_t *p, uint8_t *bar, uint8_t *flow, int points) {
  const int *v = p->v;
  phase_t ph[6];
  int n = 0;
  if (v[PI_ON]) {
    bool f = v[PI_IS_FLOW];
    float target = f ? v[PI_FLOW_F] : v[PI_BAR_P];
    ph[n++] = (phase_t){f, target, target, f ? v[PI_TIME_F] : v[PI_TIME_P], CURVE_INSTANT};
  }
  if (v[SK_ON]) {
    bool f = v[SK_BAR] == 0; /* nothing to hold: pump off, shown as zero flow */
    float target = f ? v[SK_FLOW] : v[SK_BAR];
    ph[n++] = (phase_t){f, target, target, v[PI_IS_FLOW] ? v[SK_TIME_F] : v[SK_TIME_P], CURVE_INSTANT};
  }
  int main_start = n;
  if (!v[PF_ON]) {
    ph[n++] = (phase_t){false, 90, 90, 20, CURVE_INSTANT};
  } else {
    if (v[TR_ON]) {
      const int *t = &v[v[TR_IS_FLOW] ? TR_F : TR_P];
      if (t[0] > 0 && t[2] > 0) ph[n++] = (phase_t){v[TR_IS_FLOW], t[0], t[0], t[2], CURVE_INSTANT};
      if (t[4] > 0) ph[n++] = (phase_t){v[TR_IS_FLOW], t[0], t[1], t[4], t[5]};
    }
    const int *m = &v[v[PF_IS_FLOW] ? PF_F : PF_P];
    ph[n++] = (phase_t){v[PF_IS_FLOW], m[0], m[1], m[2], m[3]};
  }
  if (main_start > 0 && v[RAMP_TIME] > 0 && v[RAMP_CURVE] != CURVE_INSTANT && ph[main_start].from > 0) {
    memmove(&ph[main_start + 1], &ph[main_start], (n - main_start) * sizeof *ph);
    n++;
    phase_t *before = &ph[main_start - 1], *after = &ph[main_start + 1];
    ph[main_start] = (phase_t){after->flow, before->flow == after->flow ? before->to : 0, after->from,
                               v[RAMP_TIME], v[RAMP_CURVE]};
  }
  float total = 0;
  for (int i = 0; i < n; i++) total += ph[i].seconds;
  if (ph[n - 1].seconds < 15) total += 15 - ph[n - 1].seconds; /* the last phase runs until stopped */

  for (int i = 0; i < points; i++) {
    float t = total * i / (points - 1);
    int k = 0;
    while (k < n - 1 && t >= ph[k].seconds) t -= ph[k++].seconds;
    float x = ph[k].seconds > 0 ? fminf(t / ph[k].seconds, 1) : 1;
    float value = ph[k].from + (ph[k].to - ph[k].from) * ease(ph[k].curve, x);
    bar[i] = ph[k].flow ? NO_VALUE : lroundf(value);
    flow[i] = ph[k].flow ? lroundf(value) : NO_VALUE;
  }
  return lroundf(total);
}
