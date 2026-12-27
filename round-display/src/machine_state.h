#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef enum {
  LINK_OK,
  LINK_NONE,      /* nothing heard */
  LINK_STARTING,  /* reading its settings */
  LINK_SWITCH_OFF /* waiting for the brew switch to go off */
} link_t;

/* Live values from the machine (or the demo). */
typedef struct {
  link_t link;          /* unless LINK_OK, all other values are empty */
  bool brew_active;
  bool steam_active;
  bool scales_present;
  bool demo;            /* made-up values */
  float temperature;    /* deg C */
  float pressure;       /* bar */
  float pump_flow;      /* ml/s */
  float weight_flow;    /* g/s */
  float weight;         /* g */
  uint16_t water_level; /* percent */
  uint32_t uptime_s;
  uint8_t descale_percent;
} machine_state_t;
