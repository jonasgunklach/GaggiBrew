#pragma once
#include <stdbool.h>
#include <stdint.h>
#include "machine_state.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Keeps `settings` and the machine in step, and tells it which screen is open.
 * The machine's own profiles and settings always win when the two connect. */
void sync_update(uint32_t now_ms, machine_state_t *out); /* call every 50 ms or so */
bool sync_present(void); /* a machine is talking */
void sync_tare(void);
#ifdef __cplusplus
}
#endif
