#pragma once
#include "machine_state.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Where the values come from: the machine, or the demo if someone asked for it. */
void source_read(uint32_t now_ms, machine_state_t *out);
void source_tare(void);
void source_long_press(void);
void source_start_demo(void);
void source_demo(bool on); /* ends by itself as soon as a machine is connected */
bool source_is_demo(void);
#ifdef __cplusplus
}
#endif
