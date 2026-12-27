#include "port.h"
#include <Arduino.h>
#include "nextion.h"

#define PIN_RX 44
#define PIN_TX 43
static HardwareSerial wires(1);
static SemaphoreHandle_t mutex;
static volatile bool usb;

static void send(const uint8_t *data, size_t n) {
  if (usb) {
    Serial.write(data, n);
    Serial.flush();
  } else wires.write(data, n);
}
static void lock(bool on) {
  if (on) xSemaphoreTake(mutex, portMAX_DELAY);
  else xSemaphoreGive(mutex);
}

/* A task of its own, above the drawing: the machine stops everything while it waits for an answer. */
static void run(void *unused) {
  uint8_t buf[256];
  for (;;) {
    Stream &in = usb ? (Stream &)Serial : (Stream &)wires;
    int n = in.available();
    if (n > 0) nx_receive(buf, in.readBytes(buf, min<int>(n, sizeof buf)), millis());
    nx_poll(millis());
    if (n <= 0) vTaskDelay(1);
  }
}

void port_start(void) {
  mutex = xSemaphoreCreateMutex();
  nx_init(send, lock);
  wires.setRxBufferSize(2048); /* a whole set of settings fits, even while flash is being written */
  wires.begin(115200, SERIAL_8N1, PIN_RX, PIN_TX);
  xTaskCreatePinnedToCore(run, "link", 4096, NULL, 6, NULL, 0);
}
void port_use_usb(void) { usb = true; }
bool port_uses_usb(void) { return usb; }
