#include "nextion.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* The machine reads nothing while it waits for the screen at start-up, so keep announcing. */
#define SILENCE_MS 1500
#define ANNOUNCE_MS 500

#define MAX_NUMBERS 96
typedef struct {
  char name[22];
  int32_t value;
} number_t;
static number_t numbers[MAX_NUMBERS];
static int number_count;
static char names[5][25]; /* home.qPf1.txt to home.qPf5.txt */

static void (*send)(const uint8_t *, size_t);
static void (*lock)(bool);
static nx_status_t st;
static uint32_t now, announced_at, decimals_at;

/* Events wait here for a moment when the machine is not waiting for an answer:
 * its library throws away anything that arrives in between. */
#define QUEUE 8
typedef struct {
  uint8_t kind, id;
  bool tracked;
} event_t;
static event_t queue[QUEUE];
static int queued;
static bool tracking, got_read;

void nx_init(void (*send_fn)(const uint8_t *, size_t), void (*lock_fn)(bool)) {
  send = send_fn;
  lock = lock_fn;
}
void nx_begin(void) { lock(true); }
void nx_end(void) { lock(false); }

/* ---- Values. Call these with the lock held. ---- */
static number_t *number(const char *name, bool create) {
  for (int i = 0; i < number_count; i++)
    if (!strcmp(numbers[i].name, name)) return &numbers[i];
  if (!create || number_count == MAX_NUMBERS || strlen(name) >= sizeof numbers->name) return NULL;
  number_t *n = &numbers[number_count++];
  strcpy(n->name, name);
  n->value = 0;
  return n;
}
static char *profile_name(const char *name) {
  if (strncmp(name, "home.qPf", 8) || name[8] < '1' || name[8] > '5' || strcmp(name + 9, ".txt")) return NULL;
  return names[name[8] - '1'];
}
void nx_set(const char *name, int value) {
  number_t *n = number(name, true);
  if (n) n->value = value;
}
int nx_get(const char *name) {
  number_t *n = number(name, false);
  return n ? n->value : 0;
}
void nx_set_text(const char *name, const char *text) {
  char *p = profile_name(name);
  if (p) snprintf(p, sizeof names[0], "%s", text);
}
void nx_get_text(const char *name, char *out, size_t size) {
  const char *p = profile_name(name);
  snprintf(out, size, "%s", p ? p : "");
}
void nx_status(nx_status_t *out) {
  lock(true);
  *out = st;
  lock(false);
}

/* ---- Events ---- */
static void push(uint8_t kind, int id, bool tracked) {
  if (queued == QUEUE) return;
  queue[queued++] = (event_t){kind, id, tracked};
  if (tracked) {
    tracking = got_read = st.settled = false;
    st.sent_at = st.uploads_since = 0;
  }
}
void nx_page(int id) { push('P', id, true); }
void nx_trigger(int id) { push('T', id, true); }
void nx_tare(int id) { push('T', id, false); }

static void send_event(void) {
  if (!queued) return;
  event_t e = queue[0];
  memmove(queue, queue + 1, --queued * sizeof *queue);
  const uint8_t bytes[] = {0x23, 2, e.kind, e.id};
  send(bytes, sizeof bytes);
  if (e.tracked) {
    tracking = true;
    st.sent_at = now ? now : 1;
  }
}

/* ---- Lines from the machine ---- */
static void answer(const char *name) {
  uint8_t out[40];
  size_t n = 0;
  const char *text = profile_name(name);
  if (text || (strlen(name) > 4 && !strcmp(name + strlen(name) - 4, ".txt"))) {
    out[n++] = 0x70;
    if (text) {
      memcpy(out + n, text, strlen(text));
      n += strlen(text);
    }
  } else { /* always answer, even something unknown: a missing answer reads as 4294967295 */
    uint32_t v = nx_get(name);
    out[n++] = 0x71;
    for (int i = 0; i < 4; i++) out[n++] = v >> (8 * i);
  }
  memset(out + n, 0xFF, 3);
  send(out, n + 3);
  /* These two are asked for all the time on their pages. */
  bool polled = !strcmp(name, "h0.val") || !strcmp(name, "ledNum");
  if (polled) send_event();
  if (tracking && strcmp(name, "h0.val")) got_read = true;
}

static void on_number(const char *name, int32_t v) {
  if (!strcmp(name, "currentTemp")) {
    if (now - decimals_at > 500) st.temperature = v; /* else wait for the decimal that follows */
  } else if (!strcmp(name, "dE.val")) {
    st.temperature = nx_get("currentTemp") + v / 10.0f;
    decimals_at = now;
  } else if (!strcmp(name, "pressure.val")) st.pressure = v / 10.0f;
  else if (!strcmp(name, "flow.val")) st.flow = v > 0 ? v / 10.0f : 0;
  else if (!strcmp(name, "j0.val")) st.level = v, st.level_count++;
  else if (!strcmp(name, "targetState")) st.steaming = v;
  else if (!strcmp(name, "timerState")) {
    if (v && !st.brewing) st.weight = 0; /* the machine sends no weight until there is some */
    st.brewing = v;
    st.in_loop = true;
  } else if (!strcmp(name, "systemUpTime")) {
    st.uptime_s = v;
    if (got_read) st.settled = true;
    send_event(); /* once per round of the machine's loop, before it asks for anything */
  } else if (!strcmp(name, "dS.numDoseForced.val")) { /* last value of a profile */
    st.uploads++;
    if (tracking) st.uploads_since++;
  }
}

static void line(char *s) {
  while (*s && (*s < ' ' || *s > '~')) s++; /* noise from switching on */
  char *value = strchr(s, '=');
  if (!strncmp(s, "get ", 4)) answer(s + 4);
  else if (!strncmp(s, "page ", 5)) st.popups += !strcmp(s + 5, "popupMSG");
  else if (value && value[1] == '"') {
    *value = 0;
    value += 2;
    size_t n = strlen(value);
    if (n && value[n - 1] == '"') value[n - 1] = 0;
    if (!strcmp(s, "popupMSG.t0.txt")) snprintf(st.popup, sizeof st.popup, "%s", value);
    else if (!strcmp(s, "weight.txt")) st.weight = strtof(value, NULL);
    else if (!strcmp(s, "splash.build_version.txt")) { /* the machine has just started */
      st.boots++;
      st.in_loop = st.brewing = st.steaming = false;
      st.uploads = 0;
      queued = 0;
      /* It asks for the mode before anything else can react. An old "Flush" would start the pump
       * at once if the brew switch is still on. */
      nx_set("modeSelect", 0);
      nx_set("h0.val", 0);
    } else nx_set_text(s, value);
  } else if (value) {
    *value = 0;
    int32_t v = (int32_t)strtoul(value + 1, NULL, 10); /* negative ones arrive as big ones */
    /* Not a setting change: the machine switches the warm-up notice off during every shot. */
    if (!strcmp(s, "warmupState") && st.brewing) v = nx_get(s);
    nx_set(s, v);
    on_number(s, v);
  } else return; /* not from the machine */
  st.heard_at = now;
}

void nx_receive(const uint8_t *data, size_t n, uint32_t now_ms) {
  static char buf[80];
  static size_t len;
  static int ends;
  lock(true);
  now = now_ms;
  for (size_t i = 0; i < n; i++) {
    if (data[i] == 0xFF) {
      if (++ends < 3) continue;
      if (len < sizeof buf) {
        buf[len] = 0;
        line(buf);
      }
      len = ends = 0;
    } else {
      ends = 0;
      if (len < sizeof buf) buf[len++] = data[i]; /* full = damaged, dropped at its end */
    }
  }
  lock(false);
}

void nx_poll(uint32_t now_ms) {
  static const uint8_t ready[] = {0x88, 0xFF, 0xFF, 0xFF};
  lock(true);
  if ((!st.heard_at || now_ms - st.heard_at > SILENCE_MS) && now_ms - announced_at >= ANNOUNCE_MS) {
    announced_at = now_ms;
    send(ready, sizeof ready);
  }
  lock(false);
}
