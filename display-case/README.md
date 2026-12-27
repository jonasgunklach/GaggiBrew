# Round magnetic case

For the Waveshare ESP32-S3-Touch-AMOLED-1.43 **without** the metal case. 54 mm wide, 16.9 mm deep. Sticks to the front of the coffee machine.

![Front](front.png)
![Exploded view](exploded.png)

**Status, 2026-12-27:** no collisions on the computer, using the sizes from [Waveshare's drawing](https://docs.waveshare.com/ESP32-S3-Touch-AMOLED-1.43). Not printed or tried on a real board yet.

## You need

- [ring.stl](ring.stl) and [back.stl](back.stl)
- 4 round magnets, 10 x 3 mm (10 x 2 mm also fit, but hold less)
- 4 cylinder head screws, M2 x 6 mm. **Not longer**, they would hit the bottom.
- super glue or epoxy

## Check first

- Does a fridge magnet stick to the front of your machine? Some stainless steel is not magnetic. If not, glue a thin steel disc to the machine.
- The cables come out where the board's USB-C socket is. Turn the case until the picture is upright and see where that is.

## Print

PETG (PLA can soften on a warm machine), 0.2 mm layers, no supports, both parts as they lie in the file. Use a brim for the ring.

## Assemble

1. Glue the magnets into the back from the inside and let them dry. They must not stick out.
2. Plug the 4-pin cable into the display and put the display into the ring from behind.
3. Lay the wires into the small opening, put on the back and tighten the 4 screws gently.

The large opening fits a USB-C plug body up to about 12.5 x 7.5 mm.

Keep it away from the steam wand and the group: the case is not waterproof, and heat weakens magnets.

## Change it

The sizes are at the top of [make_case.py](make_case.py). Then, from this folder:

```bash
/Applications/Blender.app/Contents/MacOS/Blender -b --factory-startup -P make_case.py
```

It checks for collisions and writes the STL files and pictures again.
