#include "idle.h"
#include "settings.h"

static uint32_t last_event, skipped;

static bool wake;

void idle_wake(void) { wake = true; }
void idle_skip(uint32_t ms) { skipped += ms; }

screen_t idle_update(uint32_t now, const machine_state_t *s, uint32_t untouched_ms) {
  static bool was_busy, was_ready;
  static link_t was_link;
  bool busy = s->brew_active || s->steam_active;
  float target = active_profile()->v[BREW_C];
  /* Falls back only when clearly colder, so small swings do not wake the screen. */
  bool ready = s->temperature >= target - (was_ready ? 5 : 1.5f);
  if (busy != was_busy || (ready && !was_ready) || s->link != was_link || wake) last_event = now, skipped = 0;
  wake = false;
  was_link = s->link;
  was_busy = busy;
  was_ready = ready;
  if (untouched_ms < 200) skipped = 0;

  uint32_t since_event = now - last_event;
  uint32_t idle = (since_event < untouched_ms ? since_event : untouched_ms) + skipped;
  if (busy) return idle < AMBIENT_AFTER_BUSY_MS ? SCREEN_ON : SCREEN_AMBIENT;
  if (settings.sleep_min && idle >= settings.sleep_min * 60000UL) return SCREEN_OFF;
  return idle < AMBIENT_AFTER_MS ? SCREEN_ON : SCREEN_AMBIENT;
}

uint8_t idle_backlight(screen_t screen, int percent) {
  if (screen == SCREEN_OFF) return 0;
  /* Eyes notice changes far more when it is dark, so the steps grow with the percentage. */
  int level = 255 * percent * percent / 10000;
  if (level < 6) level = 6;
  return screen == SCREEN_AMBIENT && level > 60 ? 60 : level;
}
