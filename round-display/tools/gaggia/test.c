/* The display's real code against the machine's real firmware. Run with ../link_test.sh. */
#include <fcntl.h>
#include <math.h>
#include <pthread.h>
#include <signal.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>
#include "../finger.h"
#include "idle.h"
#include "link/nextion.h"
#include "link/sync.h"
#include "settings.h"
#include "shots.h"
#include "sim.h"
#include "source.h"

static sim_t *sim;
static int wire[2]; /* display, machine */
static pid_t machine;
static volatile bool cut, noise;
static int hottest;
static bool descaling;

/* ---- The display's link task ---- */
static pthread_mutex_t mutex = PTHREAD_MUTEX_INITIALIZER;
static void lock(bool on) { on ? pthread_mutex_lock(&mutex) : pthread_mutex_unlock(&mutex); }
static void send_bytes(const uint8_t *d, size_t n) {
  if (!cut) assert(write(wire[0], d, n) == (ssize_t)n);
}
static uint32_t clock_ms(void) {
  static double from;
  struct timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  double v = t.tv_sec + t.tv_nsec / 1e9;
  if (!from) from = v;
  return 1000 + (v - from) * sim->speed * 1000;
}
static void *link_task(void *unused) {
  uint8_t b[256];
  for (;;) {
    ssize_t n = recv(wire[0], b, sizeof b, MSG_DONTWAIT);
    if (n > 0 && noise && rand() % 20 == 0) b[rand() % n] ^= 1 << rand() % 8;
    if (n > 0 && !cut) nx_receive(b, n, clock_ms());
    nx_poll(clock_ms());
    if (n <= 0) usleep(1000 / sim->speed);
  }
  return NULL;
}

static void tick(void) {
  static uint32_t last_update;
  uint32_t t = clock_ms();
  lv_tick_inc(t - now);
  now = t;
  if (now - last_update >= 50) {
    last_update = now;
    source_read(now, &s);
    screen = idle_update(now, &s, lv_disp_get_inactive_time(NULL));
    ui_set_idle(screen);
    ui_update(now, &s);
    if (sim->loops > 5) {
      /* The one thing that must never happen: a nonsense temperature in use. */
      int c = sim->running_setpoint;
      if (c > hottest) hottest = c;
      if (!((c >= 80 && c <= 100) || (descaling && c == 9))) printf("setpoint %d\n", c), assert(0);
      assert(sim->running_steam >= 110 && sim->running_steam <= 165);
    }
  }
  lv_timer_handler();
  usleep(300);
}
static void run(uint32_t ms) {
  for (uint32_t end = clock_ms() + ms; (int32_t)(clock_ms() - end) < 0;) tick();
}
#define WAIT(what, ms) wait_for(#what, ms); for (uint32_t end = clock_ms() + ms; !(what);) { tick(); if ((int32_t)(clock_ms() - end) > 0) { printf("line %d: waited in vain for %s\n", __LINE__, #what); report(); exit(1); } }
static void wait_for(const char *what, int ms) {}
static void report(void) {
  printf("  link %d temp %.1f bar %.1f brew %d steam %d | machine page %d mode %d profile %d set %d active %d stored %d writes %d pump %d\n",
         s.link, s.temperature, s.pressure, s.brew_active, s.steam_active, sim->page, sim->mode, sim->running_profile,
         sim->running_setpoint, sim->brew_active, sim->stored_profile, sim->flash_writes, sim->pump);
}
static void ok(const char *what) { printf("ok  %s\n", what); fflush(stdout); }

static const char *shared, *program;
static void machine_on(void) {
  char fd[12];
  snprintf(fd, sizeof fd, "%d", wire[1]);
  sim->loops = 0;
  if (!(machine = fork())) {
    execl(program, program, shared, fd, NULL);
    _exit(9);
  }
}
static void machine_off(void) {
  kill(machine, SIGKILL);
  waitpid(machine, NULL, 0);
  sim->brew_active = sim->pump = sim->loops = 0;
}
static bool shown(const char *text) {
  lv_area_t a;
  return find_text(lv_scr_act(), text, &a);
}
static void menu(void) {
  tap(359, 381);
  assert(list_is_open());
}
static void pull(int fd) { /* what was on its way is lost */
  char b[512];
  while (recv(fd, b, sizeof b, MSG_DONTWAIT) > 0) {}
}

/* The display restarts while the machine runs on. */
static int after_display_restart(void) {
  /* The machine is in Manual with the switch on. */
  assert(sim->page == 4 && sim->brew_active);
  WAIT(s.link == LINK_SWITCH_OFF, 4000);
  save();
  run(3000);
  assert(sim->page == 4 && sim->mode == 3); /* nothing changed under the running pump */
  sim->brew = 0;
  WAIT(s.link == LINK_OK, 12000);
  assert(sim->page == 0 && sim->mode != 3);
  assert(settings.steam_c == sim->stored_steam && settings.startup == sim->stored_profile);
  assert(settings.profiles[0].v[DOSE] == 191 && !strcmp(settings.profiles[2].name, sim->stored_name[2]));
  ok("display restarted during Manual: waits for the switch, then reads everything");
  assert(sim->flash_writes == atoi(getenv("WRITES")));
  ok("reading wrote nothing to the machine");
  return 0;
}

int main(int argc, char **argv) {
  static const ui_host_t host = {source_tare, source_long_press, source_start_demo};
  setvbuf(stdout, NULL, _IOLBF, 0);
  program = argv[1], shared = argv[2];
  int f = open(shared, O_RDWR | O_CREAT, 0600);
  assert(!ftruncate(f, sizeof *sim));
  sim = mmap(NULL, sizeof *sim, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
  int part = atoi(argv[3]);
  bool restarted = argc > 4;
  if (restarted) {
    wire[0] = atoi(argv[4]);
    frame = 90;
  } else {
    memset(sim, 0, sizeof *sim);
    sim->speed = 4;
    assert(!socketpair(AF_UNIX, SOCK_STREAM, 0, wire));
  }
  now = clock_ms();
  screen_init();
  settings_reset();
  settings.brightness = 60;
  settings.profiles[1].v[DOSE] = 111; /* changed on the display while it was not connected */
  ui_create(&host);
  nx_init(send_bytes, lock);
  pthread_t t;
  pthread_create(&t, NULL, link_task, NULL);
  if (restarted) return after_display_restart();

  /* Nothing connected */
  run(1500);
  assert(s.link == LINK_NONE && s.temperature == 0 && shown("Not connected"));
  save(); /* 0 */
  tap(200, 381);
  run(500);
  assert(source_is_demo() && s.demo && s.link == LINK_OK);
  ok("no machine: says so, demo only when asked for");

  /* First start of a machine */
  machine_on();
  WAIT(s.link == LINK_STARTING, 5000);
  assert(!source_is_demo());
  save(); /* 1 */
  WAIT(s.link == LINK_OK, 15000);
  assert(settings.profiles[1].v[DOSE] == 200 && settings.brightness == 60);
  WAIT(sim->loops > 5, 1000);
  settings_t factory = settings;
  settings_reset();
  settings.brightness = 60;
  for (int i = 0; i < PROFILE_COUNT; i++)
    for (int k = 0; k < PROFILE_VALUES; k++)
      if (settings.profiles[i].v[k] != factory.profiles[i].v[k]) printf("profile %d value %d: %d, machine %d\n", i, k, settings.profiles[i].v[k], factory.profiles[i].v[k]), assert(0);
  assert(settings.led_level == factory.led_level && settings.led_hue == factory.led_hue && settings.pump_zero == factory.pump_zero);
  settings = factory;
  int writes = sim->flash_writes;
  run(4000);
  assert(sim->flash_writes == writes && sim->running_profile == 0);
  ok("connects, all 5 profiles and settings match the machine, nothing written");
  WAIT(s.temperature > 60, 40000);
  save(); /* 2 heating */
  assert(fabsf(s.temperature - sim->water_c) < 3);

  if (part > 1) goto later_parts;

  /* Changing things */
  menu();
  choose("Shot target");
  choose("Dose");
  tap(340, 383);
  tap(233, 383);
  back(), back();
  WAIT(lroundf(sim->stored_dose[0] * 10) == 181 && sim->running_profile == 0, 8000);
  assert(sim->flash_writes == writes + 1);
  settings.steam_c = 150;
  settings.brew_delta = 0;
  settings.led_hue = 120;
  settings.sleep_min = 20;
  settings.pump_zero = 2510;
  WAIT(sim->stored_steam == 150 && !sim->stored_delta && sim->stored_sleep == 20 && sim->stored_led == 10 << 8 && sim->page == 0, 25000);
  assert(sim->running_steam == 150 && fabsf(sim->stored_pump_zero - 0.2510f) < 1e-5);
  writes = sim->flash_writes;
  run(5000);
  assert(sim->flash_writes == writes && settings.pump_zero == 2510);
  ok("changes are stored in the machine once, and used");
  settings.active = 1;
  WAIT(sim->running_profile == 1 && sim->running_setpoint == 92, 4000);
  run(2000);
  assert(sim->flash_writes == writes && sim->stored_profile == 0);
  ok("choosing a profile loads it, without writing");
  strcpy(settings.profiles[2].name, "Morning");
  settings.profiles[2].v[BREW_C] = 94;
  settings.startup = 3;
  WAIT(!strcmp(sim->stored_name[2], "Morning") && sim->stored_setpoint[2] == 94 && sim->stored_profile == 3 && sim->running_profile == 1, 15000);
  ok("another profile edited, start profile changed");
  settings.active = 0;
  settings.profiles[0].v[PI_IS_FLOW] = 0; /* the firmware's hidden half */
  settings.profiles[0].v[PI_BAR_P] = 25;
  run(6000);
  assert(settings.profiles[0].v[PI_IS_FLOW] == 0 && settings.profiles[0].v[PI_BAR_P] == 25);
  settings_reset_profile(0);
  settings.profiles[0].v[DOSE] = 191;
  WAIT(lroundf(sim->stored_dose[0] * 10) == 191, 8000);

  /* A shot */
  WAIT(s.temperature > 91.5f, 60000);
  run(3000);
  sim->brew = 1;
  uint32_t from = clock_ms();
  WAIT(s.brew_active, 1500);
  printf("    brewing shown after %u ms\n", clock_ms() - from);
  WAIT(sim->page == 9, 1500);
  run(12000);
  assert(s.pressure > 1 && fabsf(s.pressure - sim->bar) < 1.5f && s.pump_flow > 0);
  save(); /* 3 brewing */
  tap(162, 297); /* first drops: reset the weight */
  run(6000);
  assert(s.weight > 0.5f);
  sim->brew = 0;
  WAIT(!s.brew_active, 1500);
  run(500);
  assert(shots_count() == 1 && !shots_get(0)->demo && shots_get(0)->time > 170 && shots_get(0)->time < 210);
  assert(shots_get(0)->max_bar > 10);
  save(); /* 4 done */
  tap(233, 233);
  WAIT(sim->page == 0, 4000);
  ok("shot: live values, weight reset, logged as real");

  /* A change and the switch at the same moment */
  settings.active = 4;
  sim->brew = 1;
  run(2500);
  assert(sim->brew_active && sim->running_profile == 4 && sim->page == 9);
  sim->brew = 0;
  run(3000);
  settings.profiles[4].v[BREW_C] = 91;
  run(1080);
  sim->brew = 1; /* while it is being stored */
  run(4000);
  assert(sim->running_profile == 4 && sim->running_setpoint == 91);
  sim->brew = 0;
  run(6000);
  assert(sim->stored_setpoint[4] == 91);
  settings.active = 0;
  WAIT(sim->running_profile == 0, 4000);
  ok("switch flipped while a profile is loaded or stored");

  /* Steam */
  sim->steam = 1;
  WAIT(s.steam_active, 1500);
  WAIT(s.temperature > 140, 60000);
  save(); /* 5 steam */
  sim->steam = 0;
  WAIT(!s.steam_active, 1500);
  sim->water_c = 93;
  ok("steam");
  machine_off();
  printf("first part ok\n");
  return 0;

later_parts:
  strcpy(settings.profiles[2].name, "Morning");
  settings.profiles[0].v[DOSE] = 191;
  settings.startup = 3;
  settings.steam_c = 150;
  settings.led_hue = 120;
  WAIT(!strcmp(sim->stored_name[2], "Morning") && sim->stored_profile == 3 && sim->stored_steam == 150 && sim->stored_led == 10 << 8, 25000);
  sim->water_c = 93;
  if (part == 3) {
    settings.active = 0;
    goto last_part;
  }

  /* Manual */
  tap(233, 60);
  menu();
  choose("Manual brew");
  WAIT(sim->page == 4 && sim->mode == 3, 3000);
  assert(sim->pump == 0);
  sim->brew = 1;
  WAIT(s.brew_active, 1500);
  drag(60, 140, 95, 95);
  run(1500);
  int slow = sim->pump;
  drag(160, 32, 300, 32);
  run(1500);
  printf("    pump %d%% then %d%% as the ring is turned\n", slow, sim->pump);
  assert(slow > 0 && sim->pump > slow);
  back();
  run(1000);
  assert(ui_mode() == MODE_MANUAL && sim->page == 4);
  sim->brew = 0;
  WAIT(!s.brew_active && sim->pump == 0, 2000);
  run(300);
  tap(233, 233);
  back();
  WAIT(sim->page == 0 && sim->mode != 3, 3000);
  ok("manual: ring steers the pump, no way out while the switch is on");

  /* Flush */
  menu();
  choose("Clean");
  choose("Flush");
  WAIT(sim->page == 5 && sim->mode == 5, 3000);
  assert(sim->pump == 0);
  sim->brew = 1;
  WAIT(sim->pump == 100 && s.brew_active, 2000);
  back();
  run(2000);
  assert(sim->page == 5 && ui_mode() == MODE_FLUSH);
  /* The machine restarts in the middle of it, with the switch still on */
  machine_off();
  run(3500);
  assert(s.link == LINK_NONE);
  machine_on();
  WAIT(sim->loops > 200, 20000);
  run(3000);
  assert(ui_mode() == MODE_BREW && sim->mode != 5);
  sim->brew = 0;
  WAIT(s.link == LINK_OK && sim->page == 0, 15000);
  assert(settings.startup == 3 && settings.active == 3 && !strcmp(settings.profiles[2].name, "Morning"));
  assert(settings.steam_c == 150 && settings.led_hue == 120);
  ok("machine restarts during Flush: back to normal brewing, stored values come back");

  /* Descale */
  shots_clear();
  settings.active = 0;
  WAIT(sim->running_profile == 0, 4000);
  tap(233, 233);
  menu();
  choose("Clean");
  choose("Descale");
  WAIT(sim->page == 6 && sim->mode == 6, 3000);
  run(500);
  assert(s.descale_percent == 0);
  descaling = true;
  sim->brew = 1;
  WAIT(s.brew_active, 1500);
  run(5000);
  assert(s.descale_percent == 0);
  WAIT(s.descale_percent == 2, 240000);
  save(); /* 6 descale */
  assert(s.link == LINK_OK);
  sim->brew = 0;
  WAIT(!s.brew_active && sim->page == 0, 5000);
  WAIT(sim->running_setpoint == 93, 5000);
  descaling = false;
  assert(!shots_count());
  ok("descale: progress, and the brew temperature comes back afterwards");

  machine_off();
  printf("second part ok\n");
  return 0;

last_part:
  /* Cable pulled during a shot */
  sim->water_c = 93;
  run(3000);
  sim->brew = 1;
  run(8000);
  cut = true;
  WAIT(s.link == LINK_NONE, 3500);
  assert(!s.brew_active && s.temperature == 0 && shown("Not connected"));
  sim->brew = 0;
  run(5000);
  pull(wire[0]);
  cut = false;
  WAIT(s.link == LINK_OK, 6000);
  run(3000);
  assert(!shots_count() && sim->page == 0);
  ok("cable pulled during a shot: no old values, no false log entry, recovers");

  /* Broken temperature sensor */
  sim->broken_sensor = 1;
  WAIT(shown("No temperature\nHeater is off"), 4000);
  run(4000);
  assert(shown("No temperature\nHeater is off") && !sim->heater);
  save(); /* 7 */
  sim->broken_sensor = 0;
  run(5000);
  assert(!shown("No temperature\nHeater is off") && s.link == LINK_OK);
  ok("broken sensor: message stays, heater is off");

  /* Damaged bytes on the way to the display, while things are being changed */
  noise = true;
  for (int i = 0; i < 12; i++) {
    settings.active = i % 5;
    run(1500);
  }
  noise = false;
  settings.active = 0;
  run(12000);
  assert(s.link == LINK_OK && sim->running_profile == 0);
  ok("noise on the line");

  /* Built-in or remote scale */
  sim->scales = 1;
  run(500); /* it tares first */
  sim->shot_weight = 18.3f;
  WAIT(s.scales_present && fabsf(s.weight - 18.3f) < 0.06f, 3000);
  sync_tare();
  WAIT(s.weight == 0, 3000);
  sim->scales = 0;
  ok("scale and tare");

  /* The display restarts while Manual is running */
  tap(233, 233);
  if (!ui_menu_open()) menu();
  if (!shown("Manual brew")) back(), menu();
  choose("Manual brew");
  WAIT(sim->page == 4 && sim->mode == 3, 3000);
  sim->brew = 1;
  WAIT(s.brew_active, 1500);
  char fd[12], w[12];
  snprintf(fd, sizeof fd, "%d", wire[0]);
  snprintf(w, sizeof w, "%d", sim->flash_writes);
  setenv("WRITES", w, 1);
  printf("    hottest target ever in use: %d degrees\n", hottest);
  pid_t child = fork();
  if (!child) {
    execl(argv[0], argv[0], program, shared, "2", fd, NULL);
    _exit(9);
  }
  lock(true); /* this display is off now */
  int status;
  waitpid(child, &status, 0);
  machine_off();
  if (status) return 1;
  printf("last part ok\n");
}
