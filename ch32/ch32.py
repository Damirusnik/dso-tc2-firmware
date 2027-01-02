#!/usr/bin/env python3
"""Run the trial scope program in the RAM of the original CH32F103C8T6 of the DSO-TC2, over ST-Link or an Arduino Nano (nano-swd/).

The flash is never written and the read protection is not touched. Switching the device off brings the vendor firmware back.
All programs but 2 need the device in oscilloscope mode: they take over the clock, the pins and the display as they are.
Program 2 sets up everything by itself: start it from the menu of the vendor firmware, or after a reset of the CH32.

  ch32.py check        read only: is it the CH32, are the pins and the clock as expected
  ch32.py run N        load build/ramN.bin and start it: 1 scope with ranges and autoset, 2 menu and tester, 4 trigger modes and roll,
                       8 scope and recording, 16 scope for PulseView (SCPI)
  ch32.py state        counters of the running program
  ch32.py --nano PORT run 2    the same through the Nano, all commands above
  ch32.py --selftest   no hardware
"""
import struct, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
RAM, TOP, MAGIC, PARTS = 0x20000000, 0x20005000, 0x43483330, (1, 2, 4, 8, 16)
A, B, C, RCC, DMA, TIM1, ADC = 0x40010800, 0x40010C00, 0x40011000, 0x40021000, 0x40020000, 0x40012C00, 0x40012400
QUIET = [TIM1, ADC + 8] + [DMA + 8 + 20 * i for i in range(7)]      # vendor sampling and transfers, stopped before loading
NAMES = ("magic mhz frames key keys n rate err frame_us draw_us freq vpp code mode pages page_err cmds "
         "resets setups stalls sofs usb_err suspends configured dtr rx tx tx_abort lost").split()
FORGET = 0xE000ED0C, [0x05FA0002]                               # the interrupt the vendor program was in when it stopped: it would block ours
NO_IRQ = [(0xE000E180, [0xFFFFFFFF] * 2), (0xE000E280, [0xFFFFFFFF] * 2)]                    # its interrupts off, and the waiting ones forgotten: their code is in the flash that the protection has closed
DHCSR, LOCKUP = 0xE000EDF0, 1 << 19


def symbols(part):
    out = subprocess.run(["arm-none-eabi-nm", HERE / f"build/ram{part}.elf"], capture_output=True, text=True, check=True).stdout
    return {l.split()[2]: int(l.split()[0], 16) for l in out.splitlines() if len(l.split()) == 3}


class Chip:
    def __init__(self, t): self.t, self.r = t, t.read32

    def w(self, a, words):
        assert RAM <= a and a + 4 * len(words) <= TOP or a in QUIET and words == [0] or (a, words) in [FORGET] + NO_IRQ, hex(a)
        self.t.write_memory_block32(a, words)

    def check(self, cold=False, load=True):
        r, bad = self.r, []
        if r(0xE0042000) & 0xFFF != 0x410 or r(0xE000ED00) >> 4 & 0xFFF != 0xC23: return ["this is not the CH32"]
        out = lambda v: v & 3 and not v & 12                        # push-pull output
        for g, port, pins in ((A, "A", (15,)), (B, "B", range(16)), (C, "C", (13, 14, 15))):
            m = r(g) | r(g + 4) << 32
            bad += [f"P{port}{i} mode {m >> 4 * i & 15:x}" for i in pins if not out(m >> 4 * i & 15)]
        cfg = r(RCC + 4)
        if cfg >> 2 & 3 != 2 or not cfg >> 16 & 1: bad.append(f"clock settings {cfg:08x}")
        if ~r(RCC + 0x18) & 0x21C or ~r(RCC + 0x14) & 1: bad.append("ADC, DMA or ports without a clock: is it in oscilloscope mode?")
        if cold: bad = []                                           # the program sets up clock and pins by itself
        print(f"core {r(0xE000EDF0):08x}, clock {cfg:08x} = {8 * ((cfg >> 18 & 15) + 2)} MHz, ADC clock / {2 * ((cfg >> 14 & 3) + 1)}, key lines {r(A + 8) >> 4 & 15:04b}")
        if load and all(r(A + 8) & 0xB0 for _ in range(20)): bad.append("a key is down, or the tester chip is still in the tester: its key lines carry SPI then and the menu would scroll by itself. Unplug USB, switch off and on, stay in the start menu")
        return bad

    def state(self):
        for part in PARTS:
            d = dict(zip(NAMES, self.t.read_memory_block32(symbols(part)["S"], len(NAMES))))
            if d["magic"] != MAGIC + part: continue                 # or left over from the program before: compare the code too
            b = (HERE / f"build/ram{part}.bin").read_bytes()[:1024]
            if struct.pack("<256I", *self.t.read_memory_block32(RAM, 256)) == b: return d | {"magic": f"part {part}"}

    def run(self, image):
        t = self.t; t.halt()
        for a in QUIET: self.w(a, [0])
        if any(self.r(a) & 1 for a in QUIET): sys.exit("the vendor transfers do not stop, nothing loaded")
        image += b"\0" * (-len(image) % 4); w = list(struct.unpack(f"<{len(image) // 4}I", image))
        for _ in range(3):
            for o in range(0, len(w), 256): self.w(RAM + 4 * o, w[o:o + 256])
            time.sleep(.02)
            got = t.read_memory_block32(RAM, len(w))
            if all(g == v or self.r(RAM + 4 * i) == v for i, (g, v) in enumerate(zip(got, w))): break            # a word that differs is read once more: long wires garble one now and then
        else: sys.exit("the program in RAM differs from the file, not started")
        for _ in range(3):                                          # an interrupt that the core had already accepted comes before our first instruction, and the core locks up; seen once
            for q in NO_IRQ + [FORGET]: self.w(*q)
            for reg, v in (("primask", 1), ("control", 0), ("xpsr", 0x01000000), ("msp", TOP), ("pc", RAM)): t.write_core_register(reg, v)
            t.resume(); time.sleep(.02)
            if not self.r(DHCSR) & LOCKUP: return
            t.halt()
        sys.exit("the program is in RAM, but the core does not start")


def image(part):
    b = (HERE / f"build/ram{part}.bin").read_bytes(); s = symbols(part)
    assert s["entry"] == RAM and len(b) <= s["_bss"] - RAM and s["_stack"] == TOP and s["_cap_end"] <= TOP - 832       # the stack: up to 664 bytes used, measured
    assert part != 2 or s["_cap_end"] - s["_cap"] >= 4128, "the longest known tester page has 4115 bytes"
    dis = subprocess.run(["arm-none-eabi-objdump", "-d", HERE / f"build/ram{part}.elf"], capture_output=True, text=True, check=True).stdout
    words = [int(l.split()[-1], 16) for l in dis.splitlines() if ".word" in l]; assert len(words) > 20
    assert not [hex(v) for v in words if v >> 20 == 0x080 or v >> 12 == 0x40022], "the program refers to the flash"
    return b


def show(c, seconds=1.0):
    a = c.state()
    if not a: return print(f"our program is not running, core {c.r(0xE000EDF0):08x}")
    time.sleep(seconds); b = c.state()
    if not b: return print("the program has stopped answering")
    print(b); print(f"{(b['frames'] - a['frames']) / seconds:.1f} frames per second, core {c.r(0xE000EDF0):08x}")


def main(what, part=None, nano=None):
    b = part and image(int(part))
    def work(t):
        c = Chip(t); bad = c.check(what == "state" or part == "2", what != "state")
        if bad: sys.exit("refused: " + ", ".join(bad))
        if what == "check": return print("pins and clock are fine;", "our program is running" if c.state() else "vendor firmware")
        if what == "run": c.run(b); time.sleep(.5)
        show(c)
    if nano: sys.path.insert(0, str(HERE / "nano-swd")); from nano import Nano; return work(Nano(nano))
    from pyocd.core.helpers import ConnectHelper
    with ConnectHelper.session_with_chosen_probe(blocking=False, target_override="cortex_m", connect_mode="attach",
                                                 resume_on_disconnect=False, options={"frequency": 1000000}) as s: work(s.target)


class Fake:                                                         # memory and registers of a CH32 in oscilloscope mode
    def __init__(self, **k):
        self.m = {0xE0042000: 0x20036410, 0xE000ED00: 0x411FC231, 0xE000EDF0: 0x000B0001, A: 0, A + 4: 0x30000000, B: 0x33333333, B + 4: 0x33333333,
                  C: 0, C + 4: 0x33300000, RCC + 4: 0x0021000A, RCC + 0x18: 0x21C, RCC + 0x14: 1, DMA + 8: 0x25A1, TIM1: 1}
        self.m.update(k.get("m", {})); self.stuck, self.reg, self.on, self.log, self.locks = k.get("stuck"), {}, False, [], k.get("locks", 0)
    def read32(self, a): return 0x00010001 if a == DHCSR and self.on and not self.locks else self.m.get(a, 0)
    def write_memory_block32(self, a, w):
        self.log.append(a)
        for i, v in enumerate(w): self.m[a + 4 * i] = self.m.get(a, 0) if a == self.stuck else v
    def read_memory_block32(self, a, n): return [self.m.get(a + 4 * i, 0) for i in range(n)]
    def halt(self): self.log.append("halt"); self.locks -= self.on; self.on = False
    def resume(self): self.on = True
    def write_core_register(self, r, v): self.reg[r] = v


def selftest():
    for part in PARTS: b = image(part); assert len(b) > 8000
    f = Fake(); c = Chip(f); assert c.check() == [] and c.state() is None
    c.run(b); assert f.on and f.reg["pc"] == RAM and f.reg["msp"] == TOP and f.m[DMA + 8] == 0 and f.log[0] == "halt" and f.log[1:10] == QUIET and FORGET[0] in f.log and f.log.count("halt") == 1 and all(a in f.log for a, _ in NO_IRQ)
    f = Fake(locks=1); Chip(f).run(b); assert f.on and f.log.count("halt") == 2                  # locked up at the first start
    try: Chip(Fake(locks=9)).run(b); raise AssertionError("started")
    except SystemExit as e: assert "does not start" in str(e)
    assert struct.pack("<4I", *f.read_memory_block32(RAM, 4)) == b[:16]
    for m in ({0xE0042000: 0x0CC1}, {0xE000ED00: 0x410FC241}, {B: 0x33343333}, {C + 4: 0x34300000}, {RCC + 4: 0}, {RCC + 0x14: 0}):
        assert Chip(Fake(m=m)).check(), m                           # wrong chip, wrong pins, no clock: refused
        assert bool(Chip(Fake(m=m)).check(True)) == (min(m) > 0xE0000000), m                     # only the wrong chip matters to program 2
    f = Fake(m={A + 8: 0x50}); assert "still in the tester" in Chip(f).check(True)[0]; assert not Chip(f).check(True, False) and not Chip(Fake(m={A + 8: 0x40})).check(True)          # PA6 is not a key line
    for stuck in (DMA + 8, RAM):
        f = Fake(stuck=stuck, m={RAM: 5})
        try: Chip(f).run(b); raise AssertionError("started")
        except SystemExit as e: assert not f.on, e
    for a in (0x40022010, 0x08000000, TOP, 0x40010800, 0x1FFFF800):
        try: c.w(a, [0])
        except AssertionError: continue
        raise SystemExit("write allowed at " + hex(a))
    if (HERE / "nano-swd/build/sim").exists():                      # the same loading bit by bit: the program of the Nano against the model of the chip
        sys.path.insert(0, str(HERE / "nano-swd")); from nano import Nano
        t = Nano(sim=str(HERE / "nano-swd/build/sim"))
        for part in PARTS: b = image(part); t.write32(RAM, 0); Chip(t).run(b); assert struct.pack("<256I", *t.read_memory_block32(RAM, 256)) == b[:1024] and t.read_core_register("pc") == RAM and t.read_core_register("msp") == TOP
    print("ch32.py ok")


if __name__ == "__main__":
    a = sys.argv[1:]; nano = None
    if a[:1] == ["--nano"]: nano, a = a[1], a[2:]
    if a == ["--selftest"]: selftest()
    elif a[:1] == ["--samples"]: s = symbols(int(a[1])); print((s["_cap_end"] - s["_cap"]) // 2)       # for the model
    elif a in (["check"], ["state"]) or a[:1] == ["run"] and a[1:] in ([str(n)] for n in PARTS): main(*a, nano=nano)
    else: sys.exit(__doc__)
