#include "source.h"
#include "demo_source.h"
#include "link/sync.h"

static bool demo;

void source_demo(bool on) { demo = on; }
void source_start_demo(void) { demo = true; }
bool source_is_demo(void) { return demo; }

void source_read(uint32_t now, machine_state_t *out) {
  sync_update(now, out);
  if (sync_present()) demo = false;
  if (demo) demo_read(now, out);
}
void source_tare(void) {
  if (demo) demo_tare();
  else sync_tare();
}
void source_long_press(void) {
  if (demo) demo_next_scene();
}
