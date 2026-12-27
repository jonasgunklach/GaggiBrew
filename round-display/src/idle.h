#pragma once
#include "machine_state.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Protects the AMOLED panel from burn-in when nobody is looking. */
#define AMBIENT_AFTER_MS (2 * 60 * 1000)
#define AMBIENT_AFTER_BUSY_MS (5 * 60 * 1000) /* brewing, steaming, descaling */

typedef enum { SCREEN_ON, SCREEN_AMBIENT, SCREEN_OFF } screen_t;
screen_t idle_update(uint32_t now_ms, const machine_state_t *s, uint32_t untouched_ms);
uint8_t idle_backlight(screen_t screen, int percent); /* value for the panel, 0-255 */
void idle_wake(void); /* something important to show */
void idle_skip(uint32_t ms); /* testing: pretend this much time has passed */
#ifdef __cplusplus
}
#endif
