# GaggiBrew: read this first

History and reasons: [CLAUDE-LOG.md](CLAUDE-LOG.md). Code layout: [round-display/README.md](round-display/README.md).

## Where things stand (2026-12-27)

- The display firmware is finished for a first connection and flashed on the board.
- Tested against the real Gaggiuino firmware with a simulated boiler and pump, on the Mac and over USB. **Never connected to the real Gaggia.**
- **Next step is the owner's:** a photo of the Nextion cable's loose plug, the pin names on the back of the Nextion, the USB stick with its wires, and the display's small 4-pin cable. Work out from it which wire goes where and whether jumper wires must be bought. Then step 1 of [WIRING.md](round-display/WIRING.md).

## Hardware

- Gaggia Classic Evo Pro with the DIY-EFI Gaggiuino Pro Kit V3, Gen 2: PCB V3.1 (STM32 on the board), 2.4" Nextion/TJC screen, ST-Link USB stick for flashing.
- Waveshare ESP32-S3-Touch-AMOLED-1.43 (not the 1.43C).
- No multimeter. No soldering wanted; plug-in and screw terminals are fine. Bambu Lab P2S printer.

## Safety rules

- Mains plug out before anything is opened, wired or flashed. Never a computer on USB while the machine has mains.
- 5V must never reach the display's RXD, TXD or 3V3 pins. Leave the red wire off until the first tests have passed.
- Go by the printed pin names, never by wire colour. Blue and yellow are swapped on some cables.
- Never connect the Nextion and the round display at the same time.
- Leave the boiler's own temperature cut-offs alone.
- Do not flash the Gaggia's firmware without asking. Nothing needs it so far.
- Brew switch off before opening Flush: otherwise the pump can start at once.

## Working on it

- Fresh copy: `./setup.sh`. Build and flash: `.venv/bin/pio run -d round-display -t upload`.
- After changes to the display code, run `round-display/tools/preview.sh`, then `round-display/tools/link_test.sh` (needs the first one's output, about 30 seconds). Look at `round-display/preview.png`.
- On the real board: `round-display/tools/board.py bench` must report 0 misaligned blocks. It leaves the demo on until the display restarts.
- `firmware-gen2/` is the Gaggiuino source at commit bddc57a. Read it, do not change it.
- This repository is public: no raw Claude recordings, email addresses or other private data in it. Update CLAUDE-LOG.md after each piece of work.

## What the owner likes

- Material 3 Expressive look (Wear OS), smooth motion, sharp text. Menu cards keep one fixed length while scrolling.
- Short, plain answers. Say clearly what was tested and what was not.
