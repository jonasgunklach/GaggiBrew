#pragma once
#include <stdint.h>
/* Keeps the settings and the shot log in the board's flash memory, so they survive unplugging. */
void store_load(void);              /* stored settings, or factory ones if there are none */
void store_update(uint32_t now_ms); /* call often: saves shortly after something changed */
