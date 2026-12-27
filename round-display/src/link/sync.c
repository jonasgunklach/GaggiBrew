#include "sync.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "idle.h"
#include "nextion.h"
#include "settings.h"
#include "ui/ui.h"

/* The machine talks all the time, except while it stores settings or shakes the valve in descaling. */
#define LOST_MS 2500
#define LOST_LONG_MS 8000
#define SETTLE_MS 1000     /* several quick changes become one save: the machine's flash wears out */
#define AFTER_SHOT_MS 1500 /* stay on the shot page for the last values */
#define RETRY_MS 3000
#define RETRY_SAVE_MS 8000
#define MAX_TRIES 3

/* Pages and triggers of the original screen */
enum { P_HOME = 0, P_MANUAL = 4, P_FLUSH = 5, P_DESCALE = 6, P_BOILER = 7, P_SYSTEM = 8, P_SHOT = 9, P_BREWING = 10, P_LED = 15 };
enum { T_SAVE_PAGE = 1, T_TARE = 2, T_TARE_SHOT = 4, T_SEND_ALL = 6, T_LOAD_PROFILE = 7, T_SAVE_PROFILE = 8 };

typedef enum { STEP_NONE, STEP_PAGE, STEP_SEND_ALL, STEP_LOAD, STEP_SAVE_PROFILE, STEP_SAVE_PAGE } step_t;

static nx_status_t st;
static uint32_t now;
static step_t step;
static int step_arg, tries;
static uint32_t step_from;

static int page = -1;        /* page the machine believes is open, -1 = unknown */
static int running = -1;     /* profile the machine is using */
static int stored_active;    /* profile the machine starts with */
static bool have_all;        /* general settings received */
static bool boot_upload;     /* the machine sends everything by itself once, when it starts */
static uint32_t quiet_until;
static unsigned have;        /* profiles received, one bit each */
static bool synced;
static settings_t base;      /* what the machine has, as far as we know */
static int page_saved = -1;  /* settings page that is stored but still open */

/* ---- Settings <-> the screen's variables ---- */
typedef struct {
  const char *name;
  int value; /* index */
} var_t;
#define COUNT(a) (int)(sizeof(a) / sizeof *(a))

/* Several values share one variable, depending on pressure or flow control. */
static const var_t COMMON[] = {
    {"piState", PI_ON}, {"piFlowState", PI_IS_FLOW}, {"pi.piPumped.val", PI_FILLED},
    {"piRPressure", PI_BAR_ENDS}, {"pi.piAbove.val", PI_WEIGHT},
    {"skState", SK_ON}, {"sk.skBar.val", SK_BAR}, {"sk.skFlow.val", SK_FLOW}, {"sk.skBelow.val", SK_BELOW},
    {"sk.skAbv.val", SK_ABOVE}, {"sk.skWAbv.val", SK_WEIGHT}, {"sk.skRamp.val", RAMP_TIME}, {"skCrv", RAMP_CURVE},
    {"paState", TR_ON}, {"paType", TR_IS_FLOW}, {"ppState", PF_ON}, {"ppType", PF_IS_FLOW},
    {"sT.setPoint.val", BREW_C}, {"shotState", STOP_ON_WEIGHT}, {"dS.numDose.val", DOSE},
    {"dS.numDoseForced.val", YIELD_OVERRIDE}, {"shotPreset", RATIO}};
static const var_t PI_P[] = {{"pi.piTime.val", PI_TIME_P}, {"pi.piFlow.val", PI_FLOW_P}, {"pi.piBar.val", PI_BAR_P}, {"sk.skTime.val", SK_TIME_P}};
static const var_t PI_F[] = {{"pi.piTime.val", PI_TIME_F}, {"pi.piFlow.val", PI_FLOW_F}, {"pi.piBar.val", PI_BAR_F}, {"sk.skTime.val", SK_TIME_F}};
static const char *const TRANSITION[] = {"tp.tStart.val", "tp.tEnd.val", "tp.tHold.val", "tp.hLim.val", "tp.tSlope.val", "paCrv", "tp.tLim.val"};
static const char *const PROFILING[] = {"pf.pStart.val", "pf.pEnd.val", "pf.pSlope.val", "pfCrv", "pf.pLim.val"};

static void move(const char *name, int *value, bool to_machine) {
  if (to_machine) nx_set(name, *value);
  else *value = nx_get(name);
}

static void move_profile(int i, profile_t *p, bool to_machine) {
  char name[16];
  int *v = p->v;
  snprintf(name, sizeof name, "home.qPf%d.txt", i + 1);
  if (to_machine) nx_set_text(name, p->name);
  else nx_get_text(name, p->name, sizeof p->name);
  for (int k = 0; k < COUNT(COMMON); k++) move(COMMON[k].name, &v[COMMON[k].value], to_machine);
  const var_t *pi = v[PI_IS_FLOW] ? PI_F : PI_P;
  for (int k = 0; k < COUNT(PI_P); k++) move(pi[k].name, &v[pi[k].value], to_machine);
  for (int k = 0; k < COUNT(TRANSITION); k++) move(TRANSITION[k], &v[(v[TR_IS_FLOW] ? TR_F : TR_P) + k], to_machine);
  for (int k = 0; k < COUNT(PROFILING); k++) move(PROFILING[k], &v[(v[PF_IS_FLOW] ? PF_F : PF_P) + k], to_machine);
}

/* The machine stores the tank light as on, disco, red, green, blue in one number. */
static int light_to_number(const settings_t *s) {
  int level = s->led_level * 255 / 100, c[3];
  for (int i = 0; i < 3; i++) { /* red, green, blue sit at 0, 120 and 240 degrees */
    int away = abs((s->led_hue - i * 120 + 540) % 360 - 180);
    int share = away <= 60 ? 60 : away >= 120 ? 0 : 120 - away;
    c[i] = s->led_white ? level : level * share / 60;
  }
  return s->led_on << 25 | s->led_disco << 24 | c[0] << 16 | c[1] << 8 | c[2];
}
static void light_from_number(settings_t *s, int n) {
  int r = n >> 16 & 255, g = n >> 8 & 255, b = n & 255;
  int hi = r > g ? (r > b ? r : b) : (g > b ? g : b), lo = r < g ? (r < b ? r : b) : (g < b ? g : b);
  s->led_on = n >> 25 & 1;
  s->led_disco = n >> 24 & 1;
  s->led_level = (hi * 100 + 254) / 255;
  if (!hi) return;
  s->led_white = lo > hi / 2;
  if (s->led_white) return;
  int d = hi - lo;
  s->led_hue = ((hi == r ? 60 * (g - b) / d : hi == g ? 120 + 60 * (b - r) / d : 240 + 60 * (r - g) / d) + 360) % 360;
}

static void move_page(int p, settings_t *s, bool to_machine) {
  switch (p) {
    case P_BOILER:
      move("sT.steamSetPoint.val", &s->steam_c, to_machine);
      move("sT.offSet.val", &s->offset_c, to_machine);
      move("sT.hpwr.val", &s->hpwr, to_machine);
      move("sT.mDiv.val", &s->main_div, to_machine);
      move("sT.bDiv.val", &s->brew_div, to_machine);
      break;
    case P_SYSTEM: {
      int pump = s->pump_zero;
      move("sP.n1.val", &s->sleep_min, to_machine);
      move("warmupState", &s->warmup, to_machine);
      move("sP.lc1.val", &s->load_cell_1, to_machine);
      move("sP.lc2.val", &s->load_cell_2, to_machine);
      move("sP.pump_zero.val", &s->pump_zero, to_machine);
      if (pump - s->pump_zero == 1) s->pump_zero = pump; /* the machine rounds some down when sending */
      break;
    }
    case P_BREWING:
      move("bckHome", &s->home_on_finish, to_machine);
      move("basketPrefill", &s->prefill, to_machine);
      move("deltaState", &s->brew_delta, to_machine);
      break;
    case P_LED:
      if (to_machine) nx_set("ledNum", light_to_number(s));
      else if (nx_get("ledNum") != light_to_number(s)) light_from_number(s, nx_get("ledNum"));
      break;
  }
}
static const int SETTING_PAGES[] = {P_BOILER, P_SYSTEM, P_BREWING, P_LED};

static bool page_differs(int p) {
  const settings_t *a = &settings, *b = &base;
  switch (p) {
    case P_BOILER:
      return a->steam_c != b->steam_c || a->offset_c != b->offset_c || a->hpwr != b->hpwr ||
             a->main_div != b->main_div || a->brew_div != b->brew_div;
    case P_SYSTEM:
      return a->sleep_min != b->sleep_min || a->warmup != b->warmup || a->load_cell_1 != b->load_cell_1 ||
             a->load_cell_2 != b->load_cell_2 || a->pump_zero != b->pump_zero;
    case P_BREWING:
      return a->home_on_finish != b->home_on_finish || a->prefill != b->prefill || a->brew_delta != b->brew_delta;
    default: return light_to_number(a) != light_to_number(b);
  }
}
static bool profile_differs(int i) { return memcmp(&settings.profiles[i], &base.profiles[i], sizeof(profile_t)); }

/* ---- Steps: one request at a time, each repeated until the machine has reacted ---- */
static int mode_number(void) {
  static const int modes[2][2][2][2] = /* pre-infusion on, by flow, profiling on, by flow */
      {{{{0, 0}, {2, 8}}, {{0, 0}, {2, 8}}}, {{{1, 1}, {4, 12}}, {{7, 7}, {10, 11}}}};
  if (page == P_MANUAL) return 3;
  if (page == P_FLUSH) return 5;
  if (page == P_DESCALE) return 6;
  const int *v = active_profile()->v;
  return modes[!!v[PI_ON]][!!v[PI_IS_FLOW]][!!v[PF_ON]][!!v[PF_IS_FLOW]];
}

static void send_step(void) {
  step_from = now;
  nx_begin();
  switch (step) {
    case STEP_PAGE:
      page = step_arg;
      nx_set("modeSelect", mode_number());
      nx_page(page);
      break;
    case STEP_SEND_ALL:
      base = settings;
      nx_trigger(T_SEND_ALL); break;
    case STEP_LOAD:
      nx_set("pId", step_arg + 1);
      nx_trigger(T_LOAD_PROFILE);
      break;
    case STEP_SAVE_PROFILE:
      base.profiles[step_arg] = settings.profiles[step_arg];
      move_profile(step_arg, &base.profiles[step_arg], true);
      nx_set("pId", step_arg + 1);
      nx_trigger(T_SAVE_PROFILE);
      break;
    case STEP_SAVE_PAGE: nx_trigger(T_SAVE_PAGE); break;
    default: break;
  }
  nx_end();
}
static void start(step_t s, int arg) {
  step = s;
  step_arg = arg;
  tries = 1;
  send_step();
}

static void receive_profile(int i) {
  profile_t *known = &base.profiles[i], old = *known;
  nx_begin();
  move_profile(i, known, false);
  nx_end();
  /* Show what the machine really has, unless it was changed here in the meantime. */
  if (synced && !memcmp(&settings.profiles[i], &old, sizeof old)) settings.profiles[i] = *known;
  have |= 1u << i;
}

static void receive_all(bool profile_too) {
  char name[16];
  nx_begin();
  for (int i = 0; i < COUNT(SETTING_PAGES); i++) move_page(SETTING_PAGES[i], &base, false);
  for (int i = 0; i < PROFILE_COUNT; i++) {
    snprintf(name, sizeof name, "home.qPf%d.txt", i + 1);
    nx_get_text(name, base.profiles[i].name, sizeof base.profiles[i].name);
  }
  stored_active = nx_get("pId") - 1;
  nx_end();
  if (stored_active < 0 || stored_active >= PROFILE_COUNT) stored_active = 0;
  receive_profile(stored_active);
  if (profile_too) running = stored_active;
  have_all = true;
}

static void finish_step(void) {
  switch (step) {
    case STEP_SEND_ALL:
      receive_all(false);
      running = -1;
      break;
    case STEP_LOAD:
      receive_profile(step_arg);
      running = step_arg;
      break;
    case STEP_SAVE_PROFILE:
      stored_active = step_arg; /* saving also makes it the one to start with */
      running = -1;             /* stored, but not in use until loaded */
      break;
    case STEP_SAVE_PAGE: page_saved = page; break;
    default: break;
  }
  step = STEP_NONE;
}

/* The wire has no checksums. A damaged temperature must not get into the settings. */
static bool plausible(void) {
  nx_begin();
  int brew = nx_get("sT.setPoint.val"), steam = nx_get("sT.steamSetPoint.val");
  nx_end();
  return brew > 0 && brew <= 120 && (step != STEP_SEND_ALL || (steam > 0 && steam <= 165));
}

/* True while the current step still runs. */
static bool step_busy(void) {
  if (step == STEP_NONE) return false;
  bool upload = step == STEP_SEND_ALL || step == STEP_LOAD;
  if (st.settled && (!upload || (st.uploads_since && plausible())) && now - step_from >= (page == P_LED ? 400 : 0)) {
    finish_step();
    return false;
  }
  bool save = step == STEP_SAVE_PROFILE || step == STEP_SAVE_PAGE;
  if (now - step_from < (save ? RETRY_SAVE_MS : RETRY_MS)) return true;
  if (tries++ < MAX_TRIES) {
    send_step();
    return true;
  }
  /* No reaction. Forget what we believed and ask for everything again. */
  if (save) ui_message("Could not\nsave that");
  step = STEP_NONE;
  page_saved = running = -1;
  have_all = synced = false;
  have = 0;
  boot_upload = false;
  page = -1;
  return false;
}

static void all_received(void) {
  int brightness = settings.brightness; /* only the display has this */
  settings = base;
  settings.brightness = base.brightness = brightness;
  settings.active = settings.startup = base.active = base.startup = stored_active;
  synced = true;
}

/* Ends with the profile the machine starts with, so nothing needs to be loaded afterwards. */
static int next_missing(void) {
  for (int i = 1; i <= PROFILE_COUNT; i++) {
    int k = (stored_active + i) % PROFILE_COUNT;
    if (!(have & 1u << k)) return k;
  }
  return -1;
}

/* The machine starts using the values when their page closes. */
static void page_was_saved(void) {
  nx_begin();
  move_page(page_saved, &base, false);
  nx_end();
  page_saved = -1;
}

static void next_step(bool brewing, uint32_t brew_changed) {
  static settings_t seen;
  static uint32_t changed_at;
  if (memcmp(&seen, &settings, sizeof seen)) {
    seen = settings;
    changed_at = now;
  }
  if ((int32_t)(now - quiet_until) < 0) return;
  ui_mode_t mode = ui_mode();
  int mode_page = mode == MODE_MANUAL ? P_MANUAL : mode == MODE_FLUSH ? P_FLUSH : mode == MODE_DESCALE ? P_DESCALE : P_HOME;
  bool special = page == P_MANUAL || page == P_FLUSH || page == P_DESCALE;

  if (boot_upload && st.uploads) {
    boot_upload = false;
    step = STEP_SEND_ALL;
    if (plausible()) receive_all(true); /* else it is asked for below */
    step = STEP_NONE;
  }
  if (brewing) {
    /* Changing page would change what the pump does, so only a normal shot may: it stays the same.
     * After a restart of this display the page is unknown; then wait for the switch to go off. */
    if (page < 0 || special) return;
    if (page_saved >= 0) page_was_saved();
    int wanted = synced ? settings.active : stored_active;
    if (have_all && running != wanted && now - brew_changed < 3000) start(STEP_LOAD, wanted);
    else if (page != P_SHOT) start(STEP_PAGE, P_SHOT);
    return;
  }
  if (page < 0) {
    /* If the machine was on its home page already, it does not react. */
    page = P_HOME;
    nx_begin();
    nx_page(P_HOME);
    nx_end();
    quiet_until = now + 600;
    return;
  }
  if (page_saved >= 0) {
    page_was_saved();
    start(STEP_PAGE, P_HOME);
    return;
  }
  for (int i = 0; i < COUNT(SETTING_PAGES); i++)
    if (page == SETTING_PAGES[i]) {
      start(STEP_SAVE_PAGE, 0);
      return;
    }
  if (page == P_SHOT && now - brew_changed < AFTER_SHOT_MS) return;
  if (page != mode_page && (page != P_HOME || synced)) {
    if (page == P_DESCALE) running = -1; /* descaling leaves the brew temperature at 9 degrees */
    start(STEP_PAGE, page == P_HOME ? mode_page : P_HOME);
    return;
  }
  if (page != P_HOME) return;

  /* Only the home page from here on */
  if (!have_all) {
    start(STEP_SEND_ALL, 0);
    return;
  }
  if (st.steaming) return;
  int missing = next_missing();
  if (missing >= 0) {
    start(STEP_LOAD, missing);
    return;
  }
  if (!synced) all_received();
  if (now - changed_at >= SETTLE_MS) {
    for (int i = 0; i < PROFILE_COUNT; i++)
      if (profile_differs(i)) {
        start(STEP_SAVE_PROFILE, i);
        return;
      }
    if (stored_active != settings.startup) {
      start(STEP_SAVE_PROFILE, settings.startup);
      return;
    }
  }
  if (running != settings.active) {
    start(STEP_LOAD, settings.active);
    return;
  }
  if (now - changed_at >= SETTLE_MS)
    for (int i = 0; i < COUNT(SETTING_PAGES); i++)
      if (page_differs(SETTING_PAGES[i])) {
        int p = SETTING_PAGES[i];
        nx_begin();
        move_page(p, &settings, true);
        nx_end();
        start(STEP_PAGE, p);
        return;
      }
}

/* ---- Messages of the machine ---- */
static void show_popup(const char *text) {
  static const struct {
    const char *theirs, *ours; /* NULL = not worth showing */
    bool wake;
  } known[] = {
      {"Update successful!", NULL}, {"Profile ", NULL}, {"Nope!", NULL}, {"FINISHED", NULL}, {"getProfile", NULL},
      {"Dropping beats", NULL},
      {"Filling boiler", "Filling\nthe boiler"},
      {"Fill the water", "Fill the\nwater tank"},
      {"TEMP READ", "No temperature\nHeater is off", true},
      {"COOLDOWN", "Too hot\nHeater is off", true},
      {"TURN STEAM", "Turn the steam\nswitch off", true},
      {"Brew Switch", "Turn the brew\nswitch off", true},
      {"Releasing", "Releasing\npressure"},
      {"Data out", "The machine\nrefused that"},
      {"WATCHDOG", "The machine\nrestarted itself"},
  };
  for (int i = 0; i < COUNT(known); i++)
    if (!strncmp(text, known[i].theirs, strlen(known[i].theirs))) {
      if (known[i].wake) idle_wake();
      if (known[i].ours) ui_message(known[i].ours);
      return;
    }
  char copy[48];
  snprintf(copy, sizeof copy, "%s", text);
  char *cut = strchr(copy + strlen(copy) / 3, ' ');
  if (cut) *cut = '\n';
  ui_message(copy);
}

bool sync_present(void) {
  bool slow = step == STEP_SAVE_PROFILE || step == STEP_SAVE_PAGE || page == P_DESCALE;
  return st.heard_at && now - st.heard_at < (slow ? LOST_LONG_MS : LOST_MS);
}

void sync_tare(void) {
  nx_begin();
  nx_tare(st.brewing ? T_TARE_SHOT : T_TARE);
  nx_end();
}

void sync_update(uint32_t now_ms, machine_state_t *out) {
  static uint32_t boots, popups, brew_changed, level_from;
  static bool was_brewing, scales, finished;
  static int water = 100;
  nx_status(&st);
  now = now_ms;
  /* The other task may have heard something a moment after now_ms was taken. */
  if ((int32_t)(now - st.heard_at) < 0) now = st.heard_at;

  if (st.boots != boots) {
    boots = st.boots;
    page = P_HOME;
    page_saved = running = -1;
    have_all = synced = scales = false;
    have = 0;
    boot_upload = true;
    step = STEP_NONE;
    base = settings; /* values the machine does not send keep what is here */
    ui_go_home(); /* never carry "Flush" over into a machine that has just started */
  }
  if (st.popups != popups) {
    popups = st.popups;
    if (!strcmp(st.popup, "FINISHED")) finished = true;
    show_popup(st.popup);
  }
  if (st.brewing != was_brewing) {
    was_brewing = st.brewing;
    brew_changed = now;
  }

  nx_begin();
  nx_set("scEn.val", 1); /* always send the weight */
  nx_set("h0.val", page == P_MANUAL ? ui_manual_flow() : 0);
  nx_end();
  bool present = sync_present(), was_busy = step != STEP_NONE;
  if (present && st.in_loop && !step_busy()) next_step(st.brewing, brew_changed);

  *out = (machine_state_t){.link = LINK_OK};
  if (!present) out->link = LINK_NONE;
  else if (st.brewing && page < 0) out->link = LINK_SWITCH_OFF;
  else if (!synced && !(st.brewing && have_all)) out->link = LINK_STARTING;

  /* One variable carries both the water level and the progress of descaling. */
  if (page != P_DESCALE) {
    finished = false;
    level_from = 0;
    if (st.level_count) water = st.level;
  } else if (was_busy || step != STEP_NONE) level_from = st.level_count; /* still the water level */
  if (page == P_HOME && !st.brewing && fabsf(st.weight) >= 0.1f) scales = true; /* a guessed weight is 0 then */

  if (out->link != LINK_OK) return;
  out->brew_active = st.brewing;
  out->steam_active = st.steaming;
  out->scales_present = scales;
  out->temperature = st.temperature;
  out->pressure = st.pressure;
  out->pump_flow = st.flow;
  out->weight = st.weight;
  out->water_level = water < 0 ? 0 : water > 100 ? 100 : water;
  out->uptime_s = st.uptime_s;
  if (page == P_DESCALE && st.level_count > level_from)
    out->descale_percent = finished || st.level >= 99 ? 100 : st.level;
  else if (finished) out->descale_percent = 100;
}
