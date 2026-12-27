# Round Gaggiuino display

For the Waveshare ESP32-S3-Touch-AMOLED-1.43 (not the 1.43C). Not yet tried on the real coffee machine.

- Flash from the parent folder: `.venv/bin/pio run -d round-display -t upload`
- If upload cannot connect: hold BOOT, tap RESET, release BOOT, try again.
- Render the screens and run the tap test without the board: `round-display/tools/preview.sh`
- Screenshots and frame times from the real board: `.venv/bin/python round-display/tools/board.py shot NAME.png` or `bench` (from the parent folder)
- Restore what was on the display before (from the parent folder; the backup is not in the repository): `~/.platformio/penv/bin/esptool write-flash 0 round-display/backup/original-flash.bin`

## Using it

- Profile button: choose a profile. Hold a profile to edit it. Three lines: menu.
- Swipe right, or tap the title, to go back.
- Any number: slide along the edge, or tap or hold minus and plus, then Save.
- Tap the target to change the temperature. Tap water to switch to pressure.
- During a shot: tap the middle for the graph, tap the weight to reset it.
- Demo only: hold an empty part of the main screen for the next scene. In Manual, Flush and Descale the demo flips the brew switch by itself.

## Where things are

- `src/settings.c`: factory profiles, all settings, planned curve. Values use the units of the machine's screen link.
- `src/store.cpp`: keeps settings and profiles in flash. Raise `VERSION` there when `settings_t` changes meaning; a changed size is noticed by itself. Either way the display starts with factory settings.
- `src/shots.c`: the last 50 shots (`SHOT_LOG`), about 160 bytes each. Shots under 5 seconds, flushes and descaling are not logged. `src/store.cpp` keeps them in a file in the 3.4 MB data area; raise `LOG_VERSION` when `shot_t` changes. There is no date, because the display does not know the time.
- `src/ui/list.c`: the whole menu tree. `src/ui/ui.c`: main screens. `dial.c`, `rename.c`: editors. `parts.c`: ring, badge, graph.
- `src/idle.c`: brightness and dimming. `src/board/display.c`: picture rotation, in `turn()`, `flush()` and `read_touch()`.

Status: tap test passes on a computer. Flashed to the board on 2026-12-26; starts without crashing. The first version showed garbled, slanted text: the panel needs blocks that start even and end odd, and LVGL's own rotation (`sw_rotate`) breaks that. `display.c` now turns the picture itself; `bench` reports misaligned blocks, which must stay 0.

## Machine link

The display plugs into the Gaggia's screen port (J1) and pretends to be the original Nextion screen. The Gaggia's own firmware stays unchanged. Wiring and first start: [WIRING.md](WIRING.md).

- `src/link/nextion.c`: the pretend screen. Remembers every value the machine writes, answers every value it asks for, sends page changes and button presses. The machine stops everything for up to 400 ms while it waits for an answer and then uses 4294967295 as the value, so it always gets one, from a task of its own (`port.cpp`).
- `src/link/sync.c`: keeps settings in step. On connecting, the machine's own profiles and settings replace the ones on the display (reading writes nothing). Later changes on the display are stored in the machine one second after the last one, never during a shot or steam.
- `src/source.c`: machine or demo. The demo only runs when asked for and ends when a machine connects.
- Nothing heard for 2.5 s (8 s while storing or descaling): "Not connected", no old values, no log entry for the interrupted shot.
- Manual, Flush and Descale cannot be left while the brew switch is on. If the display restarts during one of them, it waits for the switch to go off. If the machine restarts, both go back to normal brewing.
- After a shot that stops by itself the brew switch is still on, and the machine does not tell. Opening Flush then starts the pump at once, as with the original screen.
- The original screen's scripts are readable in `firmware-gen2/lcd-hmi/nextion-lcd.HMI` with `strings`.
- A Bluetooth scale on the display cannot stop a shot through this port: the firmware only accepts scale data on its other serial port (J27), and not at all in a "forced predictive" build.

Tests:

- `tools/link_test.sh`: this display's code against the machine's real firmware (`../firmware-gen2`) with a simulated boiler, pump and switches, all on this computer.
- `tools/gaggia/board_link.py`: the same firmware against the real display over USB. It replaces the settings on the display.

`src/board` is based on Waveshare's example code (Apache-2.0). Font: Montserrat (SIL Open Font License).

## Burn-in protection

`src/idle.c` decides, `src/ui/ui.c` draws. While awake, the main screen shifts by up to 3 pixels every minute. After 2 minutes without a touch (5 while brewing or steaming) only a small dim text is left, which moves every minute. After "Sleep after" (16 minutes; 0 = never) all pixels are dark. The first touch only wakes the screen; starting a shot or steam, or reaching temperature, wakes it too. To test without waiting, send `I 130` (pretend 130 idle seconds) over USB.
