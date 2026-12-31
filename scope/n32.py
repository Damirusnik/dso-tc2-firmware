#!/usr/bin/env python3
"""Put the scope firmware into an N32G452 over ST-Link (pyOCD). Never touches option bytes or read protection.

  n32.py check               read only: chip, protection, whose firmware is in the flash
  n32.py ram                 load build/ram.bin into SRAM and start it; a power cycle removes it
  n32.py flash               write build/flash.bin into the flash, verify, start
  n32.py restore             write the saved original firmware back
  n32.py state               read the state of the running program (--ram: of the RAM build)
  n32.py --selftest          no hardware
  --backup FILE              copy of the original flash (256 KB). flash and restore refuse to run without it, and flash
                             also refuses if the chip holds anything but that copy or our own firmware.
"""
import argparse, struct, subprocess, sys, time
from pathlib import Path

HERE = Path(__file__).parent; BASE, SIZE, PAGE, RAM = 0x08000000, 0x40000, 0x800, 0x20001000
FL = 0x40022000; KEY, STS, CTRL, ADD = FL + 4, FL + 0xC, FL + 0x10, FL + 0x14           # as in the original firmware of the case
TAG = b"DSO-TC2 scope 0."


class Chip:
    def __init__(self, t): self.t = t

    def again(self, f):
        for _ in range(10):
            try: return f()
            except Exception as e: err = e; time.sleep(.02)
        raise err

    def r(self, a): return self.again(lambda: self.t.read32(a))
    def w(self, a, v): self.t.write32(a, v)

    def read(self, a, n):                                       # every block is read until two copies agree
        out = []
        for o in range(0, n, 1024):
            k = min(1024, n - o) // 4; last = None
            for _ in range(12):
                b = self.again(lambda: self.t.read_memory_block32(a + o, k))
                if b == last: break
                last = b
            else: sys.exit(f"unstable reads at {a + o:#x}, check the wires")
            out += b
        return struct.pack(f"<{len(out)}I", *out)

    def identify(self):
        cpu, ob = self.r(0xE000ED00), self.r(FL + 0x1C)
        if cpu != 0x410FC241: sys.exit(f"CPUID {cpu:08x}: not a Cortex-M4 r0p1, not the N32G452")
        if ob & 2: sys.exit("read protection is on: stopping, unlocking would erase the chip")
        print(f"CPUID {cpu:08x}, FLASH_OB {ob:08x}, reading not protected")

    def wait(self):
        for _ in range(200):
            s = self.r(STS)
            if not s & 1: return s
            time.sleep(.001)
        sys.exit("flash stays busy")

    def unlock(self):
        if self.r(CTRL) & 0x80: self.w(KEY, 0x45670123); self.w(KEY, 0xCDEF89AB)
        if self.r(CTRL) & 0x80: sys.exit("flash does not unlock")

    def page(self, a, data):
        """Erase one page and program it; skipped if it already holds the data. Returns 1 if written."""
        assert a % PAGE == 0 and BASE <= a < BASE + SIZE and len(data) == PAGE
        if self.read(a, PAGE) == data: return 0
        for attempt in range(3):
            self.w(STS, 0x7C); self.w(CTRL, 2); self.w(ADD, a); self.w(CTRL, 0x42); self.wait(); self.w(CTRL, 0)
            if self.read(a, PAGE) != b"\xff" * PAGE: continue
            self.w(STS, 0x7C); self.w(CTRL, 1)
            for o, v in enumerate(struct.unpack(f"<{PAGE // 4}I", data)):
                if v != 0xFFFFFFFF: self.w(a + 4 * o, v)          # 0.1 ms in the chip, one ST-Link write takes longer
            s = self.wait(); self.w(CTRL, 0)
            if self.read(a, PAGE) == data: return 1
            print(f"page {a:#x}: attempt {attempt + 1} failed, status {s:#x}")
        self.w(CTRL, 0x80); sys.exit(f"page {a:#x} cannot be written, the flash is incomplete: run restore")

    def program(self, image):
        image += b"\xff" * (-len(image) % PAGE); self.unlock(); t0 = time.time(); n = 0
        order = list(range(PAGE, len(image), PAGE)) + [0]         # the vectors last: a broken-off write does not start half a program
        for i, o in enumerate(order):
            n += self.page(BASE + o, image[o:o + PAGE])
            if i % 16 == 15: print(f"  {i + 1} of {len(order)} pages", flush=True)
        self.w(CTRL, 0x80); print(f"{n} pages written, {len(order) - n} already right, {time.time() - t0:.0f} s; every page read back and compared")


def ours(flash): return TAG in flash[:0x8000]

def check_image(b, base, top):
    sp, pc = struct.unpack("<2I", b[:8])
    if not (0x20000000 < sp <= 0x20024000 and pc & 1 and base < pc < base + len(b) <= top and TAG in b): sys.exit("not our firmware image, run make")

def backup(path):
    b = Path(path).read_bytes() if path and Path(path).exists() else b""
    if len(b) != SIZE or ours(b): sys.exit("a 256 KB copy of the original flash is needed: --backup FILE")
    return b

def state(c, elf):
    nm = subprocess.run(["arm-none-eabi-nm", elf], capture_output=True, text=True, check=True).stdout
    a = next(int(l.split()[0], 16) for l in nm.splitlines() if l.split()[1:] in (["B", "S"], ["b", "S"]))
    names = ("magic phase pll_ok resets setups stalls sofs usb_err suspends configured trim tuned ppm fn rx tx captures cap_err spare "
             "reattach dtr tx_abort hse boot_flags").split()
    d = dict(zip(names, struct.unpack(f"<{len(names)}I", c.read(a, 4 * len(names)))))
    if d["magic"] != 0x54433201: sys.exit("our program is not running")
    d["ppm"] -= (d["ppm"] >> 31) << 32; d["boot_flags"] = hex(d["boot_flags"]); d["magic"] = hex(d["magic"]); print(d)

def run(a, t, reset=lambda: None):
    c = Chip(t); c.identify()
    if a.what == "state": return state(c, HERE / "build" / ("ram.elf" if a.ram else "flash.elf"))
    if a.what == "check":
        f = c.read(BASE, SIZE); orig = Path(a.backup).read_bytes() if a.backup else None
        return print("flash:", "our firmware" if ours(f) else "same as the backup" if f == orig else "erased" if f == b"\xff" * SIZE else "something else")
    if a.what == "ram":
        b = (HERE / "build/ram.bin").read_bytes(); check_image(b, RAM, 0x20020000); b += b"\0" * (-len(b) % 4)
        t.reset_and_halt(); W = list(struct.unpack(f"<{len(b) // 4}I", b))
        for _ in range(10):
            for o in range(0, len(W), 256): c.again(lambda: t.write_memory_block32(RAM + o * 4, W[o:o + 256]))
            if c.read(RAM, len(b)) == b: break
        else: sys.exit("loading failed")
        t.write_core_register("sp", W[0]); t.write_core_register("pc", W[1]); t.write_core_register("xpsr", 0x01000000); t.resume()
        time.sleep(.5); return state(c, HERE / "build/ram.elf")
    orig = backup(a.backup); t.reset_and_halt()
    if a.what == "restore": c.program(orig)
    else:
        f = c.read(BASE, SIZE)
        if f != orig and not ours(f): sys.exit("the flash holds neither the backup nor our firmware: not overwriting it")
        b = (HERE / "build/flash.bin").read_bytes(); check_image(b, BASE, BASE + SIZE); c.program(b)
    reset()


class Fake:
    """Flash controller and SRAM of the chip, as far as this script uses them."""
    def __init__(self, flash): self.f, self.lock, self.keys, self.ctrl, self.add, self.erased, self.x = bytearray(flash), True, [], 0x80, 0, 0, 0
    def reset_and_halt(self): pass
    def read32(self, a): return {0xE000ED00: 0x410FC241, FL + 0x1C: 0x03FFFFFC, STS: 0, CTRL: self.ctrl}[a]
    def read_memory_block32(self, a, n):
        self.x += 1; o = a - BASE; b = list(struct.unpack(f"<{n}I", self.f[o:o + 4 * n]))
        if self.x % 37 == 0: b[5] ^= 1                           # a bad read now and then, as with loose wires
        return b
    def write32(self, a, v):
        if a == KEY: self.keys.append(v); self.ctrl &= ~0x80 if self.keys[-2:] == [0x45670123, 0xCDEF89AB] else ~0
        elif a == STS: pass
        elif a == CTRL:
            if v & 0x80: self.ctrl = 0x80; return
            assert not self.ctrl & 0x80, "locked"; self.ctrl = v
            if v == 0x42: o = self.add - BASE; assert o % PAGE == 0; self.f[o:o + PAGE] = b"\xff" * PAGE; self.erased += 1; self.ctrl = 2
        elif a == ADD: self.add = v
        else:
            o = a - BASE; assert self.ctrl == 1 and 0 <= o < SIZE and o % 4 == 0, hex(a)
            assert self.f[o:o + 4] == b"\xff" * 4, "programming a word that is not erased"; self.f[o:o + 4] = struct.pack("<I", v)

def selftest():
    import io, os, random, tempfile, contextlib
    random.seed(1); orig = random.randbytes(SIZE); fw = (HERE / "build/flash.bin").read_bytes()
    with tempfile.TemporaryDirectory() as d, contextlib.redirect_stdout(io.StringIO()):
        p = os.path.join(d, "o.bin"); open(p, "wb").write(orig); A = lambda w, b=p: argparse.Namespace(what=w, backup=b, ram=False)
        t = Fake(orig); run(A("flash"), t); pages = -(-len(fw) // PAGE)
        assert t.f[:len(fw)] == fw and t.f[pages * PAGE:] == orig[pages * PAGE:] and t.erased == pages and t.ctrl == 0x80
        run(A("flash"), t); assert t.erased == pages                                       # nothing to do the second time
        run(A("restore"), t); assert bytes(t.f) == orig
        for bad in (lambda: run(A("flash", None), Fake(orig)), lambda: run(A("flash"), Fake(random.randbytes(SIZE))), lambda: run(A("restore", "/nonexistent"), Fake(orig))):
            try: bad(); raise AssertionError("not refused")
            except SystemExit: pass
    print("ok:", pages, "pages, the rest of the flash stays, restore gives the original back, 3 wrong uses refused")


if __name__ == "__main__":
    if sys.argv[1:] == ["--selftest"]: selftest(); sys.exit()
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("what", choices=["check", "ram", "flash", "restore", "state"]); ap.add_argument("--backup"); ap.add_argument("--ram", action="store_true")
    a = ap.parse_args()
    from pyocd.core.helpers import ConnectHelper
    with ConnectHelper.session_with_chosen_probe(target_override="cortex_m", connect_mode="attach", resume_on_disconnect=False,
                                                 options={"frequency": 480000, "reset_type": "sw_system"}) as s:
        run(a, s.target, s.target.reset)
