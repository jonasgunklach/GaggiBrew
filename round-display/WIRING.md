# Connecting the round display to the Gaggia

No multimeter needed: the official Gaggiuino drawing for your board (Classic Pro, PCB V3.1) shows the pins of the screen connector, and connects another ESP32-S3 display (the same chip as this one) straight to it. So its signals are safe for this display.

## You need

- the round display and the small 4-pin cable that came with it (connector J10, "UART")
- 3 jumper wires, or the free ends of that cable, to reach the plug of the Gaggia's screen cable
- a USB power bank and USB cables

## The wires

| Gaggia screen connector J1 | Original cable | Round display J10 |
|---|---|---|
| GND | black | pin 4, GND |
| TX | blue (or yellow) | pin 1, RXD |
| RX | yellow (or blue) | pin 2, TXD |
| 5V | red | **leave it off** and tape the end |
| | | pin 3, 3V3: **leave it off** |

- Blue and yellow are swapped on some cables. That does no harm: if the display stays on "Not connected", swap these two.
- Only red matters. 5V on RXD, TXD or 3V3 would destroy the display. Check red against the "5V" printed on the original screen and on the Gaggia's board. If the cable has other colours, or you cannot tell, stop and send a photo.
- The colours of the display's own cable mean nothing here. Go by the pin names printed on the display.
- The original screen must be unplugged. It may stay mounted in the machine, but never connect both.
- The wires of the USB stick (ST-Link) can be reused, the stick itself cannot. Note where each wire goes first, then take them off both the stick and the board. They usually have sockets on both ends, and so does the loose end of the original screen cable, so jumper wires with pins may still be needed.

## Step 1: out of the machine's power

1. **Pull the Gaggia's mains plug** and let it cool down. It stays unplugged for all of step 1.
2. Take a photo of the screen cable, then unplug the original screen.
3. Connect the three wires.
4. Power the round display from the power bank through its USB-C socket.
5. Power the Gaggia's control board through its own USB-C socket. Do not touch the board; parts of it carry mains voltage when the plug is in.
6. The display should go from "Not connected" to "Connecting" and then show a temperature near room temperature. Pressure should read about 0 bar.
7. Check that the profiles on the display are the ones you had on the original screen.

"Brew switch on" means the brew switch is on: switch it off.

## Step 2: with mains, water only

Unplug the Gaggia's USB cable first. Keep the display on the power bank, not on a computer. Close the housing and make sure no wire can touch water, the boiler or a mains part. Fill the tank and leave the portafilter empty.

1. Plug in and switch on, brew and steam switches off. Stay with the machine.
2. Watch the temperature climb and settle at the target. **Switch off at the mains if it climbs more than about 10 degrees past it, or if the display and the machine disagree.**
3. Flip the brew switch: water flows, the display shows "Brewing". Flip it back: both stop.
4. Steam switch on, then off.
5. Change the dose by 0.1 g, wait 5 seconds, switch the machine off and on: the change should still be there.

Then make coffee. Leave descaling and backflushing for later.

## Going back

Mains plug out, three wires off, original screen back on. The Gaggia's firmware was not changed. Profile and setting changes you made on the round display stay in the machine.

## Later: one cable instead of a power bank

J1 also has 5V. The display takes 5V only through its USB-C socket, so this needs a USB-C cable or plug with open ends (red 5V, black GND). Do this only after step 2 works.

Sources: [drawing for Classic Pro, V3.1](https://raw.githubusercontent.com/Gaggiuino/gaggiuino.github.io/main/docs/schematics/stm32-lv/GCP_g3_5_PCBv4_LV.png), [guide with the note about blue and yellow](https://github.com/Gaggiuino/gaggiuino.github.io/blob/main/docs/guides-stm32/pcb-guide.md), [display schematic](https://files.waveshare.com/wiki/ESP32-S3-Touch-AMOLED-1.43/ESP32-S3-Touch-AMOLED-1.43-Schematic.pdf).
