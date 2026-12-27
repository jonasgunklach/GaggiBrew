#pragma once
extern float sim_sensor_c;
void sim_physics();
struct SPIClass { SPIClass(int, int, int) {} };
struct Adafruit_MAX31855 {
  Adafruit_MAX31855(int, SPIClass *) {}
  void begin() {}
  float readCelsius() { sim_physics(); return sim_sensor_c; }
};
