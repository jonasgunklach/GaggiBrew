/* The machine's own firmware (../firmware-gen2, unchanged) with a simulated boiler, pump and switches.
 *   gaggia SHARED_FILE FD             talk over an inherited socket
 *   gaggia SHARED_FILE /dev/cu.xyz    talk to a real display, see ../board.py link
 * firmware.inc is gaggiuino.ino plus the function declarations the Arduino tools would add. */
#include <fcntl.h>
#include <sys/mman.h>
#include <termios.h>
#include <time.h>
#include <unistd.h>
#include "firmware.inc"
#include "sim.h"

static sim_t none;
static sim_t *sim = &none; /* the firmware asks for the time before main() */
static int fd;
float sim_pressure, sim_sensor_c = 32;
volatile int sim_pump;
uint8_t sim_flash[8192];
int sim_flash_writes;
static int pins[PINS];
static double clicks;

static double seconds() {
  static double from;
  timespec t;
  clock_gettime(CLOCK_MONOTONIC, &t);
  double s = t.tv_sec + t.tv_nsec / 1e9;
  if (!from) from = s;
  return (s - from) * sim->speed;
}
unsigned long millis() { return seconds() * 1e3; }
unsigned long micros() { return seconds() * 1e6; }
void delay(unsigned long ms) { usleep(ms * 1000 / sim->speed); }
void pinMode(int, int) {}
int digitalRead(int pin) {
  if (pin == brewPin) return !sim->brew;
  if (pin == steamPin) return !sim->steam;
  return HIGH;
}
void digitalWrite(int pin, int level) { pins[pin] = level; }
static double watchdog_fed;
void sim_watchdog() { watchdog_fed = seconds(); }

/* ---- Boiler, pump, puck ---- */
void sim_physics() {
  static double last;
  double t = seconds(), dt = t - last;
  last = t;
  bool valve = pins[valvePin], heater = pins[relayPin];
  float c = sim->water_c;
  c += dt * ((heater ? 4.0f : 0) - (c - 22) * 0.004f - (valve ? sim_pump * 0.01f : 0));
  sim->water_c = c;
  float goal = valve ? sim_pump * 0.11f : c > 110 ? (c - 100) * 0.05f : 0;
  sim_pressure += (goal - sim_pressure) * std::min(1.0, dt * (goal > sim_pressure ? 0.8 : 2.5));
  sim_sensor_c = sim->broken_sensor ? 0 : c + 7;
  clicks += dt * sim_pump / 100 * 50;
  sim->pump = sim_pump, sim->valve = valve, sim->heater = heater, sim->bar = sim_pressure;
}
long sim_clicks(bool reset) {
  long n = clicks;
  if (reset) clicks -= n;
  return n;
}

/* ---- Serial2 is the screen, the others go nowhere ---- */
HardwareSerial Serial, Serial1, Serial2;
static uint8_t in[256]; /* as big as in the machine: more than that is lost */
static int in_from, in_count;
int HardwareSerial::available() {
  if (this != &Serial2) return 0;
  uint8_t b[256];
  int n = ::read(fd, b, sizeof b);
  for (int i = 0; i < n && in_count < 255; i++) in[(in_from + in_count++) % 256] = b[i];
  return in_count;
}
int HardwareSerial::read() {
  if (!available()) return -1;
  int b = in[in_from];
  in_from = (in_from + 1) % 256;
  in_count--;
  return b;
}
void HardwareSerial::print(const String &s) {
  if (this != &Serial2) return;
  size_t done = 0;
  while (done < s.length()) {
    ssize_t n = write(fd, s.c_str() + done, s.length() - done);
    if (n > 0) done += n;
    else if (n == 0 || (errno != EAGAIN && errno != EINTR)) exit(0);
  }
  usleep(s.length() * 87 / sim->speed); /* the time it takes on the wire */
}

/* ---- Scales and the unused ESP port ---- */
void scalesInit(float, float) {}
void scalesTare() { sim->shot_weight = 0; }
Measurement scalesGetWeight() { return Measurement{.value = sim->shot_weight, .millis = (uint32_t)millis()}; }
bool scalesIsPresent() { return sim->scales; }
void espCommsInit() {}
void espCommsReadData() {}
void espCommsSendSensorData(const SensorState &, uint32_t) {}
void espCommsSendShotData(ShotSnapshot &, uint32_t) {}

static void publish() {
  sim->loops = sim->loops + 1;
  sim->page = (int)lcdCurrentPageId;
  sim->mode = (int)selectedOperationalMode;
  sim->running_profile = runningCfg.activeProfile;
  sim->running_setpoint = ACTIVE_PROFILE(runningCfg).setpoint;
  sim->running_pi_bar = ACTIVE_PROFILE(runningCfg).preinfusionFlowPressureTarget;
  sim->running_steam = runningCfg.steamSetPoint;
  sim->brew_active = brewActive;
  if (sim->flash_writes != sim_flash_writes || sim->loops < 3) {
    eepromValues_t v = eepromGetCurrentValues();
    for (int i = 0; i < 5; i++) {
      sim->stored_setpoint[i] = v.profiles[i].setpoint;
      sim->stored_dose[i] = v.profiles[i].shotDose;
      memcpy(sim->stored_name[i], v.profiles[i].name, 25);
    }
    sim->stored_profile = v.activeProfile, sim->stored_steam = v.steamSetPoint, sim->stored_delta = v.brewDeltaState;
    sim->stored_sleep = v.lcdSleep, sim->stored_pump_zero = v.pumpFlowAtZero;
    sim->stored_led = v.ledR << 16 | v.ledG << 8 | v.ledB;
    memcpy(sim->flash, sim_flash, sizeof sim_flash);
    sim->flash_writes = sim_flash_writes;
  }
}

int main(int argc, char **argv) {
  int f = open(argv[1], O_RDWR | O_CREAT, 0600);
  ftruncate(f, sizeof(sim_t));
  sim = (sim_t *)mmap(NULL, sizeof *sim, PROT_READ | PROT_WRITE, MAP_SHARED, f, 0);
  if (sim->speed <= 0) sim->speed = 1;
  if (sim->water_c < 5) sim->water_c = 25;
  if (argv[2][0] == '/') {
    fd = open(argv[2], O_RDWR | O_NOCTTY);
    termios t;
    tcgetattr(fd, &t);
    cfmakeraw(&t);
    tcsetattr(fd, TCSANOW, &t);
  } else fd = atoi(argv[2]);
  fcntl(fd, F_SETFL, fcntl(fd, F_GETFL) | O_NONBLOCK);
  memcpy(sim_flash, sim->flash, sizeof sim_flash);
  sim_flash_writes = sim->flash_writes;
  sim->loops = 0;
  seconds();
  setup();
  sim->starts = sim->starts + 1;
  for (;;) {
    loop();
    sim_physics();
    publish();
    usleep(1000 / sim->speed);
    if (seconds() - watchdog_fed > 5) {
      fprintf(stderr, "WATCHDOG\n");
      exit(3);
    }
  }
}
