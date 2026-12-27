#pragma once
/* The wires to the machine's screen port: connector J10, pin 1 RXD, 2 TXD, 4 GND. */
void port_start(void);
void port_use_usb(void); /* testing: talk over the USB port instead */
bool port_uses_usb(void);
