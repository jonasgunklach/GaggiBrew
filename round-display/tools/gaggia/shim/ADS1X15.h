#pragma once
extern float sim_pressure;
struct ADS1015 {
  ADS1015(int) {}
  void begin() {} void setGain(int) {} void setDataRate(int) {} void setMode(int) {} void readADC(int) {}
  int getValue() { return 166 + lroundf(sim_pressure * 111.11f); }
  int getError() { return 0; }
  bool isConnected() { return true; }
};
