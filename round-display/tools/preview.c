/* Runs the real UI code on a computer, with scripted taps, and writes raw frames for preview.sh. */
#include "demo_source.h"
#include "settings.h"
#include "shots.h"
#include "finger.h"

static void run(uint32_t ms) {
  for (uint32_t end = now + ms; now < end; now += 10) {
    if (now % 50 == 0) {
      demo_read(now, &s);
      screen = idle_update(now, &s, lv_disp_get_inactive_time(NULL));
      ui_set_idle(screen);
      ui_update(now, &s);
    }
    lv_tick_inc(10);
    lv_timer_handler();
  }
}
/* Menus are locked during a shot, so wait for the heating scene. */
static void menu(void) {
  while (frame > 1 && (s.brew_active || s.steam_active || s.temperature > 60)) {
    demo_next_scene();
    run(1500);
  }
  tap(359, 381);
  assert(list_is_open());
}

int main(void) {
  static const ui_host_t host = {demo_tare, demo_next_scene, NULL};
  screen_init();
  settings_reset();
  ui_create(&host);

  run(12500);
  save(); /* 0 ready */
  menu();
  save(); /* 1 menu */

  /* Shot target: change the dose on the dial */
  choose("Shot target");
  run(100);
  save(); /* 2 shot target */
  choose("Dose");
  assert(dial_is_open());
  tap(340, 383); /* plus */
  save(); /* 3 dial */
  tap(233, 383);
  assert(!dial_is_open() && active_profile()->v[DOSE] == 181);
  choose("Dose");
  drag(80, 100, 233, 18); /* along the ring to the top: half way */
  tap(233, 383);
  assert(active_profile()->v[DOSE] > 170 && active_profile()->v[DOSE] < 180);
  choose("Ratio");
  assert(active_profile()->v[RATIO] == 3);
  settings_reset_profile(0);
  back();
  assert(list_is_open());

  /* Edit profile */
  choose("Edit profile");
  save(); /* 4 edit */
  choose("Pre-infusion");
  save(); /* 5 pre-infusion */
  choose("Controlled by"); /* swaps the rows for the other kind */
  assert(!active_profile()->v[PI_IS_FLOW]);
  choose("Controlled by");
  back();
  choose("Rename");
  assert(rename_is_open());
  for (int i = 0; i < 14; i++) tap(331, 253); /* delete everything */
  finger.state = LV_INDEV_STATE_PRESSED; /* slide to a letter */
  finger.point.x = 233 + 146;
  finger.point.y = 233 + 146;
  run(200);
  save(); /* 6 letter under the finger */
  finger.state = LV_INDEV_STATE_RELEASED;
  run(200);
  tap(233, 26); /* A */
  tap(233, 327);
  printf("typed name: %s\n", active_profile()->name);
  assert(!rename_is_open() && strcmp(active_profile()->name, "Ka") == 0);
  choose("Load factory version");
  save(); /* 7 notice */
  run(2500);
  assert(strcmp(active_profile()->name, "IUIUIU Classic") == 0);
  back();
  save(); /* 8 profiles */
  hold(233, 260); /* hold the next profile to edit it */
  assert(settings.active == 1 && ui_menu_open());
  back();
  settings.active = 0;
  back();
  assert(!ui_menu_open());

  /* Scale */
  menu();
  choose("Scale");
  tap(200, 381);
  assert(s.weight == 0);
  save(); /* 9 scale */
  back();

  /* Every page opens */
  static const char *const pages[] = {"Temperature", "Brewing", "Screen", "Tank light", "Calibration", "Reset"};
  menu();
  choose("Settings");
  save(); /* 10 settings */
  for (int i = 0; i < 6; i++) {
    choose(pages[i]);
    if (i == 3) save(); /* 11 tank light */
    if (i == 4) {
      choose("Load cell 1");
      assert(dial_is_open());
      back();
      assert(!dial_is_open() && list_is_open() && settings.load_cell_1 == 3920);
    }
    back();
  }
  back();
  back();

  /* Menus close by themselves */
  menu();
  run(MENU_IDLE_MS + 500);
  assert(!ui_menu_open());

  /* Manual, flush, descale */
  menu();
  choose("Manual brew");
  assert(ui_mode() == MODE_MANUAL);
  drag(60, 140, 160, 32);
  while (!s.brew_active) run(50);
  run(9000);
  save(); /* 12 manual */
  while (s.brew_active) run(50);
  tap(233, 233); /* shot done */
  back();
  assert(ui_mode() == MODE_BREW);
  menu();
  choose("Clean");
  tap(233, 86); /* the title goes back */
  choose("Clean");
  choose("Flush");
  assert(ui_mode() == MODE_FLUSH);
  save(); /* 13 flush */
  while (!s.brew_active) run(50);
  back();
  assert(ui_mode() == MODE_FLUSH); /* locked while the switch is on */
  while (s.brew_active) run(50);
  back();
  menu();
  choose("Clean");
  choose("Descale");
  tap(200, 381);
  tap(200, 381);
  save(); /* 14 descale step */
  while (!s.brew_active) run(50);
  run(12000);
  save(); /* 15 descaling */
  while (s.brew_active) run(50);
  run(100);
  assert(ui_mode() == MODE_BREW);

  /* Shot */
  while (!s.brew_active) demo_next_scene(), run(50);
  run(20000);
  save(); /* 16 brewing */
  tap(233, 180);
  save(); /* 17 graph */
  tap(359, 381);
  tap(200, 381);
  assert(!ui_menu_open()); /* no menus during a shot */
  while (s.brew_active) run(50);
  run(1000);
  save(); /* 18 done */
  while (!s.steam_active) run(50);
  run(4000);
  save(); /* 19 steam */

  /* Brightness follows the dial before saving */
  menu();
  choose("Settings");
  choose("Screen");
  choose("Brightness");
  drag(95, 95, 60, 150);
  assert(ui_brightness() < 50 && settings.brightness == 85);
  back();
  assert(ui_brightness() == 85);
  back(), back(), back();
  assert(idle_backlight(SCREEN_ON, 100) == 255 && idle_backlight(SCREEN_ON, 10) < 10);

  /* Idle: dim moving text, then off; the first touch only wakes */
  while (s.temperature < 91 || s.brew_active || s.steam_active) run(50);
  tap(233, 60);
  while (screen == SCREEN_ON && !s.brew_active) run(1000);
  if (s.brew_active) { /* the demo plays on; it rests at Ready afterwards */
    while (screen == SCREEN_ON) run(1000);
  }
  assert(screen == SCREEN_AMBIENT);
  run(100);
  save(); /* 20 ambient */
  run(MENU_IDLE_MS + 60000);
  save(); /* 21 ambient, moved */
  tap(359, 381);
  assert(screen == SCREEN_ON && !ui_menu_open());
  tap(359, 381);
  assert(ui_menu_open());
  run(17 * 60000);
  assert(screen == SCREEN_OFF && idle_backlight(screen, 85) == 0 && !ui_menu_open());
  save(); /* 22 off */
  tap(233, 233);
  assert(screen == SCREEN_ON);
  save(); /* 23 awake again, shifted a little */
  /* Shot log: the demo shots are in it; flush and descale are not */
  assert(shots_count() >= 2 && shots_valid(&shot_log));
  const shot_t *shot = shots_get(0);
  assert(shot->time > 280 && shot->time < 300 && shot->weight >= 360 && shot->weight <= 364 && shot->points > 50 && shot->demo);
  assert(strcmp(shots_get(shots_count() - 1)->profile, "Manual") == 0);
  assert(shots_get(0)->number == shots_count());
  shot_t copy = *shot;
  copy.weight = 0;
  while (shots_count() < SHOT_LOG) shots_add(&copy);
  uint16_t last_number = shots_get(0)->number;
  copy.weight = 355;
  shots_add(&copy);
  assert(shots_count() == SHOT_LOG && shots_get(0)->number == last_number + 1);
  assert(shots_get(SHOT_LOG - 1)->number == 2);
  while (s.brew_active || s.steam_active) run(50);
  menu();
  choose("Shot log");
  save(); /* 24 log */
  choose("51  IUIUIU Classic");
  save(); /* 25 one shot */
  drag(233, 330, 233, 60);
  run(500);
  save(); /* 26 its details */
  back();
  for (int i = 0; i < 4; i++) choose("Older");
  choose("2  IUIUIU Classic");
  back();
  choose("Clear log");
  choose("Clear");
  assert(shots_count() == 0 && !ui_menu_open());
  shot_log_t bad_log = shot_log;
  bad_log.count = SHOT_LOG + 1;
  assert(!shots_valid(&bad_log));

  /* Damaged stored settings are refused */
  settings_t bad = settings;
  assert(settings_valid(&bad));
  bad.startup = PROFILE_COUNT;
  assert(!settings_valid(&bad));
  bad = settings, bad.brightness = 0;
  assert(!settings_valid(&bad));
  bad = settings, memset(bad.profiles[1].name, 'x', sizeof bad.profiles[1].name);
  assert(!settings_valid(&bad));

  lv_mem_monitor_t m;
  lv_mem_monitor(&m);
  printf("all taps ok, LVGL memory peak %u of %u\n", (unsigned)m.max_used, (unsigned)m.total_size);
}
