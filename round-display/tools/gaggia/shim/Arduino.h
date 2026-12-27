/* Just enough Arduino to run the machine's own firmware on a computer. */
#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
using byte = uint8_t;
#define HIGH 1
#define LOW 0
#define INPUT 0
#define INPUT_PULLUP 2
#define OUTPUT 1
#define OUTPUT_OPEN_DRAIN 3
#define FALLING 2
#define F(x) x
enum { PA0, PA1, PA2, PA3, PA5 = 5, PA6, PA7, PA8, PA9, PA10, PA12 = 12, PA15 = 15, PB0, PB4 = 20, PB8 = 24, PB9, PB12 = 28, PB13, PB15 = 31, PC13, PC14, PC15, PIN_WIRE_SDA, PIN_WIRE_SCL, PINS };
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : (x) > (hi) ? (hi) : (x))
using std::max;
using std::min;
unsigned long millis();
unsigned long micros();
void delay(unsigned long ms);
inline void delayMicroseconds(int) {}
void pinMode(int pin, int mode);
int digitalRead(int pin);
void digitalWrite(int pin, int level);

class String {
  std::string s;
public:
  String(const char *c = "") : s(c) {}
  String(const std::string &c) : s(c) {}
  String(int v) : s(std::to_string(v)) {}
  String operator+(const String &o) const { return s + o.s; }
  String operator+(const char *o) const { return s + o; }
  String operator+(unsigned v) const { return s + std::to_string(v); }
  String operator+(int v) const { return s + std::to_string(v); }
  String &operator+=(char c) { s += c; return *this; }
  bool operator==(const char *o) const { return s == o; }
  bool operator!=(const char *o) const { return s != o; }
  const char *c_str() const { return s.c_str(); }
  size_t length() const { return s.size(); }
  String substring(size_t from) const { return s.substr(from); }
  void remove(size_t from) { s.erase(from); }
};
inline String operator+(const char *a, const String &b) { return String(a) + b; }

class HardwareSerial {
public:
  void begin(unsigned long) {}
  int available();
  int read();
  void print(const String &s);
};
extern HardwareSerial Serial, Serial1, Serial2;
#define TIM3 3
#define TIM9 9
