# GaggiBrew

A round touch display (Waveshare ESP32-S3-Touch-AMOLED-1.43) that replaces the Nextion screen of a Gen 2 [Gaggiuino](https://gaggiuino.github.io). The Gaggia's own firmware stays unchanged.

![Screens](round-display/preview.png)

**Status, 2026-12-27:** works against the real Gaggiuino firmware in a simulation. **Not yet connected to a real machine.**

- [round-display/README.md](round-display/README.md): how to use it, how the code is organised, tests
- [round-display/WIRING.md](round-display/WIRING.md): connecting it, step by step
- [display-case](display-case/README.md): 3D-printed magnetic case, how to print and assemble it. Not printed yet
- [CLAUDE.md](CLAUDE.md) and [CLAUDE-LOG.md](CLAUDE-LOG.md): where things stand, for the next Claude session

## Start on another Mac

```bash
git clone https://github.com/jonasgunklach/GaggiBrew.git && cd GaggiBrew && ./setup.sh
```

Then open the folder in Claude Code and say what you want to do next.

## Other people's work

- `round-display/src/board` is based on Waveshare's example code (Apache-2.0, see the licence file there).
- Montserrat font: SIL Open Font License.
- Gaggiuino (CC BY-NC 4.0) is not included. `setup.sh` fetches it, and `tools/firmware-gen2.patch` holds two small build fixes.
