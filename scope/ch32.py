#!/usr/bin/env python3
"""Run the trial scope program in the RAM of the original CH32F103C8T6 of the DSO-TC2, over ST-Link.

The flash is never written and the read protection is not touched. Switching the device off brings the vendor firmware back.
Start the device in oscilloscope mode first: the program takes over the clock, the pins and the display as they are.

  ch32.py check        read only: is it the CH32, are the pins and the clock as expected
  ch32.py run          load build/ch32ram.bin and start it
  ch32.py state        counters of the running program
  ch32.py cap OUT.u16  stop for a moment and save the samples of the last capture
  ch32.py --selftest   no hardware
"""
import struct, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).resolve().parent
RAM, TOP, MAGIC = 0x20000000, 0x20005000, 0x43483332
A, B, C, RCC, DMA, TIM1, ADC = 0x40010800, 0x40010C00, 0x40011000, 0x40021000, 0x40020000, 0x40012C00, 0x40012400
QUIET = [TIM1, ADC + 8] + [DMA + 8 + 20 * i for i in range(7)]      # vendor sampling and transfers, stopped before loading
NAMES = ("magic mhz frames key keys n rate err frame_us draw_us freq vpp code "
         "resets setups stalls sofs usb_err suspends configured dtr rx tx tx_abort").split()


def symbols():
    out = subprocess.run(["arm-none-eabi-nm", HERE / "build/ch32ram.elf"], capture_output=True, text=True, check=True).stdout
    return {l.split()[2]: int(l.split()[0], 16) for l in out.splitlines() if len(l.split()) == 3}


class Chip:
    def __init__(self, t): self.t, self.r = t, t.read32

    def w(self, a, words):
        assert RAM <= a and a + 4 * len(words) <= TOP or a in QUIET and words == [0], hex(a)
        self.t.write_memory_block32(a, words)

    def check(self):
        r, bad = self.r, []
        if r(0xE0042000) & 0xFFF != 0x410 or r(0xE000ED00) >> 4 & 0xFFF != 0xC23: return ["this is not the CH32"]
        out = lambda v: v & 3 and not v & 12                        # push-pull output
        for g, port, pins in ((A, "A", (15,)), (B, "B", range(16)), (C, "C", (13, 14, 15))):
            m = r(g) | r(g + 4) << 32
            bad += [f"P{port}{i} mode {m >> 4 * i & 15:x}" for i in pins if not out(m >> 4 * i & 15)]
        cfg = r(RCC + 4)
        if cfg >> 2 & 3 != 2 or not cfg >> 16 & 1: bad.append(f"clock settings {cfg:08x}")
        if ~r(RCC + 0x18) & 0x21C or ~r(RCC + 0x14) & 1: bad.append("ADC, DMA or ports without a clock: is it in oscilloscope mode?")
        print(f"core {r(0xE000EDF0):08x}, clock {cfg:08x} = {8 * ((cfg >> 18 & 15) + 2)} MHz, ADC clock / {2 * ((cfg >> 14 & 3) + 1)}, key lines {r(A + 8) >> 4 & 15:04b}")
        return bad

    def state(self):
        d = dict(zip(NAMES, self.t.read_memory_block32(symbols()["S"], len(NAMES))))
        return d if d["magic"] == MAGIC else None

    def run(self, image):
        t = self.t; t.halt()
        for a in QUIET: self.w(a, [0])
        if any(self.r(a) & 1 for a in QUIET): sys.exit("the vendor transfers do not stop, nothing loaded")
        image += b"\0" * (-len(image) % 4); w = list(struct.unpack(f"<{len(image) // 4}I", image))
        for _ in range(3):
            for o in range(0, len(w), 256): self.w(RAM + 4 * o, w[o:o + 256])
            time.sleep(.02)
            if list(t.read_memory_block32(RAM, len(w))) == w: break
        else: sys.exit("the program in RAM differs from the file, not started")
        for reg, v in (("primask", 1), ("control", 0), ("xpsr", 0x01000000), ("msp", TOP), ("pc", RAM)): t.write_core_register(reg, v)
        t.resume()


def image():
    b = (HERE / "build/ch32ram.bin").read_bytes(); s = symbols()
    assert s["entry"] == RAM and len(b) <= s["_bss"] - RAM and s["_stack"] == TOP and s["_cap_end"] <= TOP - 1024
    dis = subprocess.run(["arm-none-eabi-objdump", "-d", HERE / "build/ch32ram.elf"], capture_output=True, text=True, check=True).stdout
    words = [int(l.split()[-1], 16) for l in dis.splitlines() if ".word" in l]; assert len(words) > 20
    assert not [hex(v) for v in words if v >> 20 == 0x080 or v >> 12 == 0x40022], "the program refers to the flash"
    return b


def show(c, seconds=1.0):
    a = c.state()
    if not a: return print(f"our program is not running, core {c.r(0xE000EDF0):08x}")
    time.sleep(seconds); b = c.state()
    if not b: return print("the program has stopped answering")
    print(b); print(f"{(b['frames'] - a['frames']) / seconds:.1f} frames per second, core {c.r(0xE000EDF0):08x}")


def main(what, arg=None):
    b = image()
    from pyocd.core.helpers import ConnectHelper
    with ConnectHelper.session_with_chosen_probe(blocking=False, target_override="cortex_m", connect_mode="attach",
                                                 resume_on_disconnect=False, options={"frequency": 1000000}) as s:
        c = Chip(s.target); bad = c.check()
        if bad: sys.exit("refused: " + ", ".join(bad))
        if what == "check": return print("pins and clock are fine;", "our program is running" if c.state() else "vendor firmware")
        if what == "run": c.run(b); time.sleep(.5)
        if what == "cap":
            d = c.state() or sys.exit("our program is not running")
            s.target.halt(); v = s.target.read_memory_block8(symbols()["_cap"], 2 * d["n"]); s.target.resume()
            Path(arg).write_bytes(bytes(v)); return print(f"{d['n']} samples at {d['rate']} per second")
        show(c)


class Fake:                                                         # memory and registers of a CH32 in oscilloscope mode
    def __init__(self, **k):
        self.m = {0xE0042000: 0x20036410, 0xE000ED00: 0x411FC231, 0xE000EDF0: 0x000B0001, A: 0, A + 4: 0x30000000, B: 0x33333333, B + 4: 0x33333333,
                  C: 0, C + 4: 0x33300000, RCC + 4: 0x0021000A, RCC + 0x18: 0x21C, RCC + 0x14: 1, DMA + 8: 0x25A1, TIM1: 1}
        self.m.update(k.get("m", {})); self.stuck, self.reg, self.on, self.log = k.get("stuck"), {}, False, []
    def read32(self, a): return self.m.get(a, 0)
    def write_memory_block32(self, a, w):
        self.log.append(a)
        for i, v in enumerate(w): self.m[a + 4 * i] = self.m.get(a, 0) if a == self.stuck else v
    def read_memory_block32(self, a, n): return [self.m.get(a + 4 * i, 0) for i in range(n)]
    def halt(self): self.log.append("halt")
    def resume(self): self.on = True
    def write_core_register(self, r, v): self.reg[r] = v


def selftest():
    b = image(); f = Fake(); c = Chip(f); assert c.check() == [] and c.state() is None
    c.run(b); assert f.on and f.reg["pc"] == RAM and f.reg["msp"] == TOP and f.m[DMA + 8] == 0 and f.log[0] == "halt" and f.log[1:10] == QUIET
    assert struct.pack("<4I", *f.read_memory_block32(RAM, 4)) == b[:16]
    for m in ({0xE0042000: 0x0CC1}, {0xE000ED00: 0x410FC241}, {B: 0x33343333}, {C + 4: 0x34300000}, {RCC + 4: 0}, {RCC + 0x14: 0}):
        assert Chip(Fake(m=m)).check(), m                           # wrong chip, wrong pins, no clock: refused
    for stuck in (DMA + 8, RAM):
        f = Fake(stuck=stuck, m={RAM: 5})
        try: Chip(f).run(b); raise AssertionError("started")
        except SystemExit as e: assert not f.on, e
    for a in (0x40022010, 0x08000000, TOP, 0x40010800, 0x1FFFF800):
        try: c.w(a, [0])
        except AssertionError: continue
        raise SystemExit("write allowed at " + hex(a))
    print("ch32.py ok")


if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["--selftest"]: selftest()
    elif a in (["check"], ["run"], ["state"]) or a[:1] == ["cap"] and len(a) == 2: main(*a)
    else: sys.exit(__doc__)
