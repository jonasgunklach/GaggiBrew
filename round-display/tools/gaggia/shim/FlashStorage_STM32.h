#pragma once
#include <Arduino.h>
/* Keeps its content between restarts of the simulated machine. */
extern uint8_t sim_flash[8192];
extern int sim_flash_writes;
struct Flash {
  template <typename T> void get(int at, T &v) { memcpy((void *)&v, sim_flash + at, sizeof v); }
  template <typename T> void put(int at, const T &v) { memcpy(sim_flash + at, (const void *)&v, sizeof v); sim_flash_writes++; delay(1200); /* erasing flash stops everything */ }
};
static Flash EEPROM;
