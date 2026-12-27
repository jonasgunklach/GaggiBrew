#pragma once
/* Shared between the simulated machine and the test that operates it. */
#include <stdint.h>
typedef struct {
  /* set by the test */
  volatile int brew, steam, broken_sensor, scales;
  volatile float speed;
  /* set by the machine */
  volatile uint32_t loops, starts;
  volatile int pump, valve, heater, flash_writes, page, mode;
  volatile float water_c, bar;
  volatile int running_profile, running_setpoint, running_steam;
  volatile float running_pi_bar;
  volatile int brew_active;
  /* the machine's flash, survives restarts */
  uint8_t flash[8192];
  /* what is stored there, readable */
  volatile int stored_profile, stored_setpoint[5], stored_steam, stored_delta, stored_sleep, stored_led;
  volatile float stored_dose[5], stored_pump_zero;
  char stored_name[5][25];
  volatile float shot_weight, manual_flow;
} sim_t;
