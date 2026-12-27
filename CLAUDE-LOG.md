# Log

Written by Claude from the working sessions of 26 and 27 December 2026. It is a summary, not the raw recording: this repository is public.

## Decisions

| Question | Decision | Why |
|---|---|---|
| Gen 3 screen or new board? | No | Too expensive, and the owner dislikes the official screen |
| How does the display join in? | It pretends to be the Nextion on the screen port (J1) | The Gaggia waits forever at start until a Nextion answers. This way its firmware stays unchanged |
| Whose settings win? | The Gaggia's, on every connection | Its stored profiles are the real ones. Reading writes nothing |
| Nextion | Unplug its cable, it may stay mounted | Two screens would answer on the same wire |
| First power supply | USB-C power bank, no 5V from J1 | A wrong 5V wire destroys the display, and there is no multimeter |

## What happened

1. **Demo.** Round display firmware with made-up data, in a Material 3 Expressive look, with all functions from the Gen 2 user manual: profiles, manual, flush, descale, steam, settings.
2. **Garbled picture.** The first guess was wrong. Real cause: the panel only accepts blocks that start on even and end on odd pixels, and LVGL's own rotation breaks that. `display.c` now turns the picture itself.
3. **Polish.** Fixed-length menu cards, smooth wavy lines, working brightness, burn-in protection, settings kept in flash, log of the last 50 shots.
4. **Connection.** `src/link` (pretend Nextion and settings sync), `src/source.c` (machine or demo).
5. **Simulated Gaggia.** `tools/gaggia` compiles the real firmware for the Mac with a simulated boiler, pump and switches.
6. **Case.** Round 3D-printed case with magnets in `display-case/`, made with a Blender script. Not printed. Unknown whether the Gaggia's front is magnetic. Print and assembly steps: [display-case/README.md](display-case/README.md).

## Bugs the simulation found, now fixed

- Machine restarting during Flush with the brew switch still on: the display answered with the old mode, so the pump would have started again. It now always answers "normal brewing" after a restart.
- Descale progress showed the water level for a moment.
- A damaged byte could have put a wrong temperature into the settings. Impossible values are now refused and asked for again.

## Test results, 27 December 2026

- `preview.sh` and `link_test.sh`: all passed.
- Real serial pins of the display, looped back inside the chip: 43,615 questions, none lost, slowest answer 2.5 ms (the Gaggia waits 400 ms).
- Over USB, which is only used for testing, 2 of about 12,400 answers were lost or cut short. Not explained. The real connection does not use USB.
- Menu scrolling: 36.7 frames per second, 0 misaligned blocks.
- Not tested: the real machine, the real cable, electrical noise from the pump, step-by-step wiring.

## Facts that took effort to find

- J1 on PCB V3.1, top to bottom: GND, TX, RX, 5V (JST-PH, 2 mm). On PCB V3.0 the order is 5V, RX, TX, GND. Source: the official drawing linked in WIRING.md. It wires another ESP32-S3 display straight to J1, so the signal voltage is safe.
- Display connector J10 (SH1.0): 1 RXD (GPIO44), 2 TXD (GPIO43), 3 3V3, 4 GND.
- Screen protocol: 115200 baud, every message ends with FF FF FF. The machine must hear `88 FF FF FF` to start.
- An unanswered question becomes the value 4294967295 inside the machine, possibly as a temperature. Always answer.
- Button events sent while the machine is asking for values get lost. `nextion.c` sends them only right after `systemUpTime=`.
- Descaling sets the target to 9 °C. The profile must be loaded again afterwards (trigger 7).

## Open ideas, only if the owner asks

- Bluetooth scale. It cannot stop a shot through J1: the firmware takes scale data only on J27, and not at all in a "forced predictive" build.
- More profiles, inspired by La Marzocco, Decent and GaggiMate.
- Stronger, drier steam.
- Showing live values on the round display while the Nextion stays in control. Needs a software change and a split in the cable.
- Power from J1 instead of a power bank, after the water test has worked.
- Not confirmed by the owner: whether text on the real panel looks sharp and scrolling feels smooth.
