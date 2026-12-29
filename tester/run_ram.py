#!/usr/bin/env python3
"""Load build/tester.bin into the RAM of the DSO-TC2 tester MCU and start it.

Flash is never written. Switching the device off brings the vendor firmware back.

    run_ram.py            load and start (vendor firmware idle in tester mode, or own program)
    run_ram.py --check    only look
    run_ram.py --test N   own program is running: run N tests and print them
"""
import os, re, struct, subprocess, sys, time

from pyocd.core.helpers import ConnectHelper
from pyocd.core.target import Target

BASE, TOP = 0x20010000, 0x20020000
STATUS = BASE + 84 * 4  # behind the vectors, see main.c
code = open(os.path.join(os.path.dirname(os.path.abspath(__file__)), "build", "tester.bin"), "rb").read()
code += bytes(-len(code) % 4)
assert len(code) < 0xE000
check = "--check" in sys.argv
tests = int(sys.argv[2]) if sys.argv[1:2] == ["--test"] else 0


def symbol(name):
    elf = os.path.join(os.path.dirname(os.path.abspath(__file__)), "build", "tester.elf")
    out = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True, check=True).stdout
    return int(re.search(r"^(\w+) \w %s$" % name, out, re.M)[1], 16)


def run_tests(t, n):
    addr = symbol("result")
    for _ in range(n):
        before = t.read32(STATUS + 8)
        t.write32(STATUS + 12, 1)
        t0 = time.time()
        while t.read32(STATUS + 8) == before:
            if time.time() - t0 > 15:
                sys.exit("no answer, VTOR %08X fault %d" % (t.read32(0xE000ED08), t.read32(STATUS + 16)))
            time.sleep(0.05)
        d = bytes(t.read_memory_block8(addr, 8 + 3 * 16 + 30 * 4))
        err, count = struct.unpack_from("<II", d)
        for i in range(min(count, 3)):
            a, b, high, ohm, fwd, rev = struct.unpack_from("<BBHfff", d, 8 + 16 * i)
            print("%d-%d %12.3f ohm  (%.3f / %.3f) %s" % (a + 1, b + 1, ohm, fwd, rev, "470k" if high else "680"))
        if err or not count:
            print("error", err, "count", count)
    raw = struct.unpack_from("<30f", d, 56)
    for i, name in enumerate(("1-2", "1-3", "2-3")):
        print("raw", name, *("%.1f" % x for x in raw[10 * i:10 * i + 10]))

with ConnectHelper.session_with_chosen_probe(
        target_override="cortex_m", connect_mode="attach", blocking=False,
        resume_on_disconnect=False, options={"frequency": 4000000}) as s:
    t = s.target
    feed = lambda: t.write32(0x40003000, 0xAAAA)
    vtor = t.read32(0xE000ED08)
    own = vtor == BASE
    if tests:
        if not own:
            sys.exit("the own program is not running")
        run_tests(t, tests)
        sys.exit()
    if vtor not in (BASE, 0x08006000):
        sys.exit("this is not the vendor firmware of the MM32: VTOR %08X" % vtor)
    pa, pb, pc = (t.read32(0x48000008 + o) for o in (0, 0x400, 0x800))
    idle = (t.read32(0x40020420), pa >> 15 & 1, t.read32(0x40003C18))
    print("buttons up:", (pb >> 13 & 7, pc >> 8 & 3, pa >> 8 & 1) == (7, 3, 1), " DMA/CS/SPI:", idle)
    if idle != (0, 1, 0x60D):
        sys.exit("not idle in tester mode, nothing done")
    print("running now:", "own program" if own else "vendor firmware")
    if check:
        sys.exit()
    for _ in range(20):  # stop outside of an interrupt handler
        feed()
        t.halt()
        psr, msp = t.read_core_register("xpsr"), t.read_core_register("msp")
        if psr & 0x1FF == 0:
            break
        t.resume()
        time.sleep(0.003)
    else:
        sys.exit("always inside an interrupt, nothing done")
    print("halted, vendor stack at %08X" % msp)
    t.write_memory_block32(BASE, [int.from_bytes(code[i:i + 4], "little") for i in range(0, len(code), 4)])
    feed()
    if bytes(t.read_memory_block8(BASE, len(code))) != code:
        t.resume()
        sys.exit("RAM readback differs, vendor program resumed")
    feed()
    for i in range(3):
        t.write32(0xE000E180 + 4 * i, 0xFFFFFFFF)  # interrupts off
        t.write32(0xE000E280 + 4 * i, 0xFFFFFFFF)  # and none pending
    t.write32(0xE000ED08, BASE)
    t.write_core_register("primask", 1)
    t.write_core_register("control", 0)
    t.write_core_register("xpsr", 0x01000000)
    t.write_core_register("msp", TOP)
    t.write_core_register("pc", int.from_bytes(code[4:8], "little") & ~1)
    feed()
    t.resume()
    time.sleep(0.3)
    d = t.read_memory_block32(STATUS, 17)
    if d[4]:
        print("FAULT ipsr %d cfsr %08X hfsr %08X bfar %08X" % tuple(d[5:9]),
              "r0-r3 r12 lr pc psr:", *("%08X" % x for x in d[9:17]))
    for _ in range(3):
        time.sleep(1.2)  # longer than the 2 s watchdog in total
        print("state", t.get_state().name, " magic %X loops %d tests %d cmd %d fault %d"
              % tuple(t.read_memory_block32(STATUS, 5)), " VTOR %08X" % t.read32(0xE000ED08))
