#include "shots.h"
#include <string.h>

shot_log_t shot_log;
static uint32_t revision;

int shots_count(void) { return shot_log.count; }
const shot_t *shots_get(int i) { return &shot_log.shots[i]; }
uint32_t shots_revision(void) { return revision; }

void shots_add(const shot_t *s) {
  memmove(&shot_log.shots[1], &shot_log.shots[0], (SHOT_LOG - 1) * sizeof(shot_t));
  shot_log.shots[0] = *s;
  if (++shot_log.next_number == 0) shot_log.next_number = 1;
  shot_log.shots[0].number = shot_log.next_number;
  if (shot_log.count < SHOT_LOG) shot_log.count++;
  revision++;
}

void shots_clear(void) {
  memset(&shot_log, 0, sizeof shot_log);
  revision++;
}

bool shots_valid(const shot_log_t *l) {
  if (l->count > SHOT_LOG) return false;
  for (int i = 0; i < l->count; i++)
    if (l->shots[i].points > SHOT_POINTS || !memchr(l->shots[i].profile, 0, sizeof l->shots[i].profile)) return false;
  return true;
}
