#include "store.h"
#include <Arduino.h>
#include <LittleFS.h>
#include <Preferences.h>
#include "settings.h"
#include "shots.h"

/* Raise this when settings_t changes meaning; stored settings are then ignored. */
#define VERSION 1
#define SAVE_AFTER_MS 1500 /* several quick changes become one write: flash wears out */
#define RETRY_MS 30000

typedef struct {
  uint32_t version;
  settings_t settings;
} record_t;
static record_t stored, current;

/* ---- Shot log: one small file in the 3.4 MB data area ---- */
#define LOG_VERSION 1 /* raise when shot_t changes */
static const char LOG_FILE[] = "/shots", LOG_NEW[] = "/shots.new";
static uint32_t saved_revision;

static void log_load(void) {
  if (!LittleFS.begin(true)) { /* formats it the first time */
    Serial.println("ERROR no storage for the shot log");
    return;
  }
  File f = LittleFS.open(LOG_FILE);
  uint32_t version = 0;
  if (f && f.size() == sizeof version + sizeof shot_log)
    if (f.read((uint8_t *)&version, sizeof version) != sizeof version || version != LOG_VERSION ||
        f.read((uint8_t *)&shot_log, sizeof shot_log) != sizeof shot_log || !shots_valid(&shot_log))
      memset(&shot_log, 0, sizeof shot_log);
  saved_revision = shots_revision();
}

static void log_update(void) {
  if (saved_revision == shots_revision()) return;
  saved_revision = shots_revision();
  /* Written next to the old one and then swapped, so losing power never costs the whole log. */
  File f = LittleFS.open(LOG_NEW, "w");
  uint32_t version = LOG_VERSION;
  bool ok = f && f.write((uint8_t *)&version, sizeof version) == sizeof version &&
            f.write((uint8_t *)&shot_log, sizeof shot_log) == sizeof shot_log;
  if (f) f.close();
  ok = ok && LittleFS.rename(LOG_NEW, LOG_FILE);
  if (ok) Serial.printf("LOGGED shots=%d used=%u of=%u\n", shots_count(), (unsigned)LittleFS.usedBytes(), (unsigned)LittleFS.totalBytes());
  else Serial.println("ERROR shot log not saved");
}

void store_load(void) {
  log_load();
  settings_reset();
  Preferences p;
  if (p.begin("gaggia", true)) { /* fails while nothing has ever been stored */
    if (p.getBytesLength("settings") == sizeof stored) p.getBytes("settings", &stored, sizeof stored);
    p.end();
  }
  if (stored.version == VERSION && settings_valid(&stored.settings)) settings = stored.settings;
  else stored.version = 0;
  settings.active = settings.startup;
}

void store_update(uint32_t now) {
  log_update();
  static record_t seen;
  static uint32_t wait_from, wait;
  current.version = VERSION;
  current.settings = settings;
  current.settings.active = settings.startup; /* choosing a profile is not a setting */
  if (memcmp(&seen, &current, sizeof seen)) {
    memcpy(&seen, &current, sizeof seen);
    wait_from = now;
    wait = SAVE_AFTER_MS;
  }
  if (now - wait_from < wait || !memcmp(&stored, &current, sizeof stored)) return;

  Preferences p;
  bool ok = p.begin("gaggia", false) && p.putBytes("settings", &current, sizeof current) == sizeof current;
  p.end();
  Serial.println(ok ? "SAVED" : "ERROR settings not saved");
  if (ok) memcpy(&stored, &current, sizeof stored);
  wait_from = now;
  wait = RETRY_MS;
}
