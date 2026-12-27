#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Pretends to be the machine's Nextion screen: remembers every value the machine writes,
 * answers every value it asks for, and tells it about "page changes" and "button presses".
 * nx_receive and nx_poll run in the link task, everything else in the UI task. */

typedef struct {
  uint32_t heard_at;     /* last complete line from the machine */
  uint32_t boots;        /* how often the machine has started */
  bool in_loop;          /* start-up is over: the main loop talks */
  bool brewing, steaming;
  float temperature, pressure, flow, weight;
  int level;             /* water in percent, or progress while descaling */
  uint32_t level_count;  /* how often level was written */
  uint32_t uptime_s;
  uint32_t uploads;      /* complete profiles received */
  uint32_t popups;
  char popup[48];
  /* About the last tracked event */
  bool settled;          /* the machine has read what it wanted and carried on */
  uint32_t sent_at;      /* 0 = still waiting for a good moment */
  uint32_t uploads_since;
} nx_status_t;

void nx_init(void (*send)(const uint8_t *data, size_t n), void (*lock)(bool on));
void nx_receive(const uint8_t *data, size_t n, uint32_t now);
void nx_poll(uint32_t now);
void nx_status(nx_status_t *out);

void nx_set(const char *name, int value);
void nx_set_text(const char *name, const char *text);
int nx_get(const char *name);
void nx_get_text(const char *name, char *out, size_t size);

/* Ask for all values to change together with the event, between nx_begin and nx_end. */
void nx_begin(void);
void nx_end(void);
void nx_page(int id);
void nx_trigger(int id);
void nx_tare(int id);    /* a trigger that reads nothing and may interrupt others */
#ifdef __cplusplus
}
#endif
