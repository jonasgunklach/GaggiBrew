#pragma once
#include "machine_state.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Made-up machine data. Plays once: heat up, ready, shot, rest, steam. Then it
 * stays ready until demo_next_scene(). Temperature and final weight
 * follow the chosen profile; the pressure curve does not. In the manual, flush and descale
 * screens it flips the brew switch by itself after a few seconds. */
void demo_read(uint32_t now_ms, machine_state_t *out);
void demo_next_scene(void);
void demo_tare(void);
#ifdef __cplusplus
}
#endif
