#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Everything the Gen 2 screen can change. Order and units follow the firmware's
 * default_profiles.h; weights, bar and ml/s are whole tenths, as on its screen link. */
enum {
  PI_ON, PI_IS_FLOW, PI_TIME_P, PI_BAR_P, PI_FLOW_F, PI_TIME_F, PI_BAR_F, PI_FLOW_P,
  PI_FILLED, PI_BAR_ENDS, PI_WEIGHT,
  SK_ON, SK_TIME_P, SK_TIME_F, SK_BAR, SK_FLOW, SK_BELOW, SK_ABOVE, SK_WEIGHT,
  RAMP_TIME, RAMP_CURVE,
  TR_ON, TR_IS_FLOW,
  TR_P, /* start, end, hold, hold limit, slope, curve, limit */
  TR_F = TR_P + 7,
  PF_ON = TR_F + 7, PF_IS_FLOW,
  PF_P, /* start, end, slope, curve, limit */
  PF_F = PF_P + 5,
  BREW_C = PF_F + 5, STOP_ON_WEIGHT, DOSE, YIELD_OVERRIDE, RATIO,
  PROFILE_VALUES
};
enum { CURVE_IN_OUT, CURVE_IN, CURVE_OUT, CURVE_LINEAR, CURVE_INSTANT };

#define PROFILE_COUNT 5
typedef struct {
  char name[25];
  int v[PROFILE_VALUES];
} profile_t;

typedef struct {
  int active, startup;
  profile_t profiles[PROFILE_COUNT];
  int steam_c, offset_c, hpwr, main_div, brew_div;
  int home_on_finish, brew_delta, prefill;
  int warmup, sleep_min, brightness;
  int load_cell_1, load_cell_2, pump_zero; /* pump_zero: ml per click x 10000 */
  int led_on, led_disco, led_white, led_hue, led_level;
} settings_t;

extern settings_t settings;
void settings_reset(void);
bool settings_valid(const settings_t *s); /* safe to use after reading it from flash */
void settings_reset_profile(int i);
profile_t *active_profile(void);
int profile_yield(const profile_t *p); /* tenths of a gram */

/* Planned pressure and flow, in tenths; NO_VALUE where that one is not controlled. */
#define NO_VALUE 255
int profile_curve(const profile_t *p, uint8_t *bar, uint8_t *flow, int points); /* returns seconds */
#ifdef __cplusplus
}
#endif
