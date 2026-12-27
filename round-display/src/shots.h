#pragma once
#include <stdbool.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* Log of the last shots, newest first. */
#define SHOT_LOG 50
#define SHOT_POINTS 60
#define SHOT_MIN_MS 5000 /* shorter ones are the switch being tapped */

typedef struct {
  uint16_t number; /* counts up forever, 1 = first */
  uint8_t demo;    /* made-up data */
  uint8_t points;
  char profile[25];
  uint8_t temperature;              /* target, deg C */
  uint8_t bar[SHOT_POINTS], flow[SHOT_POINTS]; /* tenths, evenly spread over the shot */
  uint8_t max_bar;                  /* tenths */
  uint16_t dose, target, weight;    /* tenths of a gram; weight 0 = no scale */
  uint16_t time;                    /* tenths of a second */
} shot_t;

int shots_count(void);
const shot_t *shots_get(int i); /* 0 = newest */
void shots_add(const shot_t *s); /* gives it the next number */
void shots_clear(void);

/* For storing. Changes whenever the log does. */
typedef struct {
  uint16_t count, next_number;
  shot_t shots[SHOT_LOG]; /* newest first */
} shot_log_t;
extern shot_log_t shot_log;
uint32_t shots_revision(void);
bool shots_valid(const shot_log_t *l);
#ifdef __cplusplus
}
#endif
