"""The machine's real firmware (simulated boiler) against the real display, over USB.
Run ../link_test.sh once first. It replaces the settings stored on the display.
  ../.venv/bin/python board_link.py        from tools/gaggia"""
import ctypes, mmap, os, pathlib, re, struct, subprocess, sys, time
sys.path.insert(0, str(pathlib.Path(__file__).parents[1]))
from board import Board

here = pathlib.Path(__file__).parent
out = here.parents[1] / ".pio/link"
TYPES = {"int": ctypes.c_int32, "float": ctypes.c_float, "uint32_t": ctypes.c_uint32, "uint8_t": ctypes.c_uint8, "char": ctypes.c_char}
fields = []
body = re.search(r"typedef struct \{(.*?)\} sim_t", (here / "sim.h").read_text(), re.S)[1]
for kind, names in re.findall(r"^\s*(?:volatile )?(\w+) ([^;/]+);", body, re.M):
    for n in names.split(","):
        t = TYPES[kind]
        for size in reversed(re.findall(r"\[(\d+)\]", n)):
            t = t * int(size)
        fields.append((n.strip().split("[")[0], t))
Sim = type("Sim", (ctypes.Structure,), {"_fields_": fields})

b = Board()
b.send("L")
b.answer("LINK")
time.sleep(0.2)

# How long the machine has to wait for an answer (it gives up after 400 ms)
b.p.timeout = 1
waits = []
b.p.reset_input_buffer()
for i in range(300):
    t = time.perf_counter()
    b.p.write(b"get pId\xff\xff\xff")
    data = b""
    while b"\x71" not in data or len(data) - data.index(b"\x71") < 8:
        data += b.p.read(1)
        assert time.perf_counter() - t < 1, f"no answer to {i}: {data}"
    waits.append((time.perf_counter() - t) * 1000)
    time.sleep(0.003)
waits.sort()
print(f"answers: middle {waits[150]:.1f} ms, slowest {waits[-1]:.1f} ms of 400 allowed")
time.sleep(2)  # silence, so that the display announces itself again

shared = out / "shared_board"
shared.write_bytes(bytes(ctypes.sizeof(Sim)))
f = open(shared, "r+b")
sim = Sim.from_buffer(mmap.mmap(f.fileno(), 0))
sim.speed, sim.water_c = 1, 93
fd = b.p.fileno()


def wait(what, ok, seconds):
    t = time.time()
    while not ok():
        if time.time() - t > seconds:
            raise SystemExit(f"FAILED: {what}; page {sim.page} mode {sim.mode} profile {sim.running_profile} loops {sim.loops}")
        time.sleep(0.005)
    print(f"ok  {what}: {time.time() - t:.2f} s")


def machine():
    sim.loops = 0
    return subprocess.Popen([str(out / "gaggia"), str(shared), str(fd)], pass_fds=[fd])


m = machine()
try:
    wait("machine starts", lambda: sim.loops > 5, 10)
    seen = set()

    def all_loaded():
        seen.add(sim.running_profile)
        return seen == {0, 1, 2, 3, 4} and sim.running_profile == 0
    wait("display reads all five profiles", all_loaded, 15)
    time.sleep(2)
    writes = sim.flash_writes
    for i in range(3):  # under 5 seconds each, so none is logged
        sim.brew = 1
        wait("shot page opens", lambda: sim.page == 9 and sim.brew_active, 3)
        time.sleep(2.5)
        sim.brew = 0
        wait("back home", lambda: sim.page == 0, 5)
    m.kill(), m.wait()
    time.sleep(3)
    m = machine()
    wait("machine restarts and connects again", lambda: sim.loops > 5, 10)
    seen.clear()
    wait("profiles read again", all_loaded, 15)
    time.sleep(3)
    assert sim.flash_writes == writes, "something was written"
    print("ok  nothing written to the machine")
finally:
    m.kill()
