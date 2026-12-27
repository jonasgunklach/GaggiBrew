#pragma once
extern volatile int sim_pump;
long sim_clicks(bool reset);
struct PSM {
  PSM(int, int, int, int, int, int) {}
  void set(int v) { sim_pump = v; }
  long getCounter() { return sim_clicks(false); }
  void resetCounter() { sim_clicks(true); }
  void stopAfter(int) {} void setDivider(int) {} void initTimer(unsigned, int) {} void shiftDividerCounter() {}
  unsigned cps() { return 50; }
};
