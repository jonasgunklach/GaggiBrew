"""Talk to the display over USB.
  board.py shot NAME.png          screenshot, turned the way you see it
  board.py bench                  frame times while scrolling a menu and turning a dial (in the demo)
Run it with ../.venv/bin/python; close other serial monitors first."""
import glob, math, sys, time
import serial
from PIL import Image

N = 466


class Board:
    def __init__(self):
        self.p = serial.Serial()
        self.p.port = glob.glob("/dev/cu.usbmodem*")[0]
        self.p.timeout = 5
        self.p.dtr, self.p.rts = True, False
        self.p.open()
        time.sleep(0.2)
        self.p.reset_input_buffer()

    def send(self, line):
        self.p.write((line + "\n").encode())

    def answer(self, word):
        while True:
            line = self.p.readline()
            if not line:
                raise SystemExit(f"no {word} from the board")
            if line.startswith(word.encode()):
                return line.decode().split()

    def drag(self, x0, y0, x1, y1, seconds=0.2, settle=0.4):
        steps = max(1, round(seconds / 0.015))
        for i in range(steps + 1):
            self.send(f"T {x0 + (x1 - x0) * i // steps} {y0 + (y1 - y0) * i // steps}")
            time.sleep(0.015)
        self.send("U")
        time.sleep(settle)

    def tap(self, x, y):
        self.drag(x, y, x, y, 0.08, 0.35)

    def stats(self):
        self.send("P")
        return {k: int(v) for k, v in (w.split("=") for w in self.answer("STATS")[1:])}

    def shot(self):
        self.send("S")
        size = int(self.answer("SHOT")[1])
        d = self.p.read(size)
        assert len(d) == size, len(d)
        px = bytearray()
        for k in range(0, size, 2):
            v = d[k] << 8 | d[k + 1]
            px += bytes(((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31))
        return Image.frombytes("RGB", (N, N), bytes(px)).transpose(Image.ROTATE_90)

    def is_menu(self, im):
        """The main screens have the ring at the top edge; menus are black there."""
        return im.getpixel((233, 14)) == im.getpixel((233, 20)) == (0, 0, 0)

    def wait_heating(self):
        """Green or orange profile button: outside a shot, menus work."""
        for _ in range(60):
            r, g, blue = self.shot().getpixel((95, 381))
            if (r > 240 and 150 < g < 200 and blue < 150) or (g > 200 and blue < 170):
                return
            self.tap(233, 60)  # closes "Shot done"
            self.send("N")
            time.sleep(0.3)
        raise SystemExit("never saw the heating screen")

    def open_menu(self):
        self.wait_heating()
        self.tap(359, 381)
        assert self.is_menu(self.shot()), "menu did not open"


def report(name, s):
    n = max(s["frames"], 1)
    print(f"{name:14} {1000 * s['frames'] / s['over_ms']:5.1f} frames/s, {s['busy_ms'] / n:5.1f} ms each, "
          f"worst {s['worst_ms']} ms, {s['pixels'] // n} pixels each, "
          f"{s['misaligned']} of {s['blocks']} blocks misaligned\n{'':14} per frame: turning {s['turn_us'] / n / 1000:.1f} ms, "
          f"sending {s['send_us'] / n / 1000:.1f} ms, drawing held up {s['wait_us'] / n / 1000:.1f} ms")


def bench(b):
    b.send("D 1")
    time.sleep(0.5)
    b.open_menu()
    b.stats()
    for _ in range(3):
        b.drag(233, 320, 233, 140, 0.5, 0)
        b.drag(233, 140, 233, 320, 0.5, 0)
    report("menu scroll", b.stats())
    b.drag(200, 233, 330, 233)  # back to the main screen
    b.wait_heating()
    b.stats()
    time.sleep(3)
    report("home", b.stats())
    b.wait_heating()
    b.tap(162, 297)  # target: opens the dial
    b.stats()
    for _ in range(3):  # along the ring, over the top
        for a in list(range(200, 341, 4)):
            r = math.radians(a)
            b.send(f"T {233 + int(205 * math.cos(r))} {233 + int(205 * math.sin(r))}")
            time.sleep(0.015)
        b.send("U")
        time.sleep(0.05)
    report("dial", b.stats())
    b.drag(120, 200, 330, 200)  # leave without saving


if __name__ == "__main__":
    b = Board()
    if sys.argv[1] == "shot":
        b.shot().save(sys.argv[2])
    else:
        bench(b)
