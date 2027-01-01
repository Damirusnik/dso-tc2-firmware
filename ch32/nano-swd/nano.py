#!/usr/bin/env python3
"""SWD through an Arduino Nano with nano_swd.c: the same few calls that ch32.py uses from pyocd. Never writes flash or its controller.

  make nano            build nano-swd/build/nano.hex, then flash it into the Nano (old bootloader: 57600 baud)
  nano.py [PORT]       who is on the wires, read only          nano.py --sim PROGRAM   no hardware, against the model in target.h
Needs pyserial."""
import struct, subprocess, time
CORE = {f"r{i}": i for i in range(13)} | {"sp": 13, "lr": 14, "pc": 15, "xpsr": 16, "msp": 17, "psp": 18}
class Nano:
    def __init__(self, port="/dev/ttyUSB0", sim=None):
        if sim: p = subprocess.Popen([sim], stdin=subprocess.PIPE, stdout=subprocess.PIPE, bufsize=0); self.tx = p.stdin.write; self.rx = lambda n: self.exact(p.stdout.read, n)
        else:
            import serial; s = serial.Serial(port, 500000, timeout=1); time.sleep(2); s.reset_input_buffer(); self.tx = s.write; self.rx = lambda n: self.exact(s.read, n)
        self.failed, self.block = 0, 64
        self.tx(b"V"); v = self.rx(2); assert v == b"N1", f"no probe program in the Nano: {v}"
        self.again(self.attach)
    def exact(self, f, n):
        b = b""
        while len(b) < n:
            x = f(n - len(b))
            if not x: raise IOError(f"the Nano does not answer ({len(b)} of {n} bytes)")
            b += x
        return b
    def again(self, f):
        """A transfer fails now and then (long wires, 2 to 3 % while another probe works next to them): connect anew and repeat, in smaller pieces."""
        for k in range(30):
            try: return f()
            except IOError:
                self.failed += 1; self.block = max(4, self.block // 2)
                if k == 29: raise
                try: self.attach()
                except IOError: pass
    def ok(self, a, what):
        if a == 1: return
        if a == 4: self.x(0, 0x1E)                                  # clear the sticky error
        raise IOError(f"{what}: " + {2: "the chip stays busy", 4: "fault", 7: "no answer on the wires", 8: "wrong parity"}.get(a, f"strange answer {a}"))
    def x(self, q, v=None):
        self.tx(b"X" + bytes([q]) + (b"" if q & 2 else struct.pack("<I", v))); r = self.rx(5); self.ok(r[0], f"transfer {q}"); return struct.unpack("<I", r[1:])[0]
    def attach(self):
        self.tx(b"S"); r = self.rx(5); self.id = struct.unpack("<I", r[1:])[0]; self.ok(r[0], "SWD start"); self.x(0, 0x1E); self.x(8, 0); self.x(4, 0x50000000)
        for _ in range(50):
            if self.x(6) >> 28 == 15: break
        else: raise IOError("the debug port has no power")
        self.size = None; self.csw(2)
    def csw(self, n):
        if self.size != n: self.x(1, 0x23000050 | n); self.size = n
    def read_memory_block32(self, a, n):
        assert not a & 3; out = []
        def piece(a, k): self.csw(2); self.x(5, a); self.tx(b"R" + bytes([k])); r = self.rx(4 * k + 1); self.ok(r[-1], f"reading {a:08x}"); return struct.unpack(f"<{k}I", r[:-1])
        while n: r = self.again(lambda: piece(a, min(n, self.block, (1024 - (a & 1023)) // 4))); out += r; a += 4 * len(r); n -= len(r)
        return out
    def write_memory_block32(self, a, w):
        assert not a & 3 and not 0x08000000 <= a < 0x08100000 and not 0x1FFF0000 <= a < 0x20000000 and not 0x40022000 <= a < 0x40022400, f"flash is not written: {a:08x}"
        w = list(w)
        def piece(a, v): self.csw(2); self.x(5, a); self.tx(b"W" + bytes([len(v)]) + struct.pack(f"<{len(v)}I", *v)); self.ok(self.rx(1)[0], f"writing {a:08x}"); return len(v)
        while w: k = self.again(lambda: piece(a, w[:min(self.block, (1024 - (a & 1023)) // 4)])); a += 4 * k; w = w[k:]
    def read32(self, a): return self.read_memory_block32(a, 1)[0]
    def write32(self, a, v): self.write_memory_block32(a, [v])
    def read_memory_block8(self, a, n): o = a & 3; w = self.read_memory_block32(a - o, (n + o + 3) // 4); return list(struct.pack(f"<{len(w)}I", *w)[o:o + n])
    def write_memory_block8(self, a, b):
        assert 0x20000000 <= a < 0x20020000
        def piece(a, v): self.csw(0); self.x(5, a); self.x(13, v << 8 * (a & 3)); self.x(14)
        for i, v in enumerate(b): self.again(lambda: piece(a + i, v))
    def ready(self, bit, what):
        for _ in range(200):
            if self.read32(0xE000EDF0) >> bit & 1: return
        raise IOError(what)
    def halt(self): self.write32(0xE000EDF0, 0xA05F0003); self.ready(17, "the core does not stop")
    def resume(self): self.write32(0xE000EDF0, 0xA05F0001)
    def read_core_register(self, r):
        if r in ("primask", "control"): return self.read_core_number(20) >> (0 if r == "primask" else 24) & 255
        return self.read_core_number(CORE[r])
    def read_core_number(self, n): self.write32(0xE000EDF4, n); self.ready(16, "register"); return self.read32(0xE000EDF8)
    def write_core_register(self, r, v):
        n = CORE.get(r, 20)
        if n == 20: old = self.read_core_number(20); s = 0 if r == "primask" else 24; v = old & ~(255 << s) | v << s
        self.write32(0xE000EDF8, v); self.write32(0xE000EDF4, 0x10000 | n); self.ready(16, "register")
if __name__ == "__main__":
    import random, sys
    if sys.argv[1:2] == ["--sim"]:
        t = Nano(sim=sys.argv[2]); assert t.id == 0x1BA01477 and t.read32(0xE000ED00) == 0x411FC231
        w = [random.getrandbits(32) for _ in range(3500)]; t.write_memory_block32(0x20000000 + 40, w); assert t.read_memory_block32(0x20000000 + 40, len(w)) == w
        t.write_memory_block8(0x20000003, b"o 2\0x"); assert bytes(t.read_memory_block8(0x20000003, 5)) == b"o 2\0x" and t.read_memory_block32(0x20000000 + 40, 9) == w[:9]
        t.halt(); t.write_core_register("pc", 0x20000001); t.write_core_register("control", 2); t.write_core_register("primask", 1); assert t.read_core_register("pc") == 0x20000001 and t.read_core_register("control") == 2 and t.read_core_register("primask") == 1
        for a in (0x30000000, 0x50000000):
            try: t.read32(a); raise SystemExit("no fault")
            except IOError as e: assert "fault" in str(e), e
        assert t.read32(0xE000ED00) == 0x411FC231                     # goes on after a fault
        for a in (0x08000000, 0x40022010, 0x1FFFF800):
            try: t.write32(a, 0); raise SystemExit("flash write")
            except AssertionError: pass
        t.resume(); print("nano.py ok against the model")
    else:
        t = Nano(*sys.argv[1:2]); print(f"SWD id {t.id:08x}, CPUID {t.read32(0xE000ED00):08x}, chip {t.read32(0xE0042000):08x}")
