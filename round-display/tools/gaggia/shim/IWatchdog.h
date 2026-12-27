#pragma once
void sim_watchdog();
struct Watchdog { bool isReset() { return false; } void clearReset() {} void begin(unsigned) {} void reload() { sim_watchdog(); } };
static Watchdog IWatchdog;
