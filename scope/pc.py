#!/usr/bin/env python3
"""Talk to the scope firmware over USB (1209:0001). Needs pyserial, Pillow for the picture.
  pc.py info                 version, clock, errors
  pc.py screen OUT.png [KEYS]  the scope screen; keys: < > time, - + volts, _ run/stop, m next item, l layout
  pc.py live                 the same screen in a window, live; needs tkinter. Left/right time, up/down volts, space run/stop,
                             M next item, L layout, S save a picture, Esc close
  pc.py link [MB]            counting pattern: integrity and speed
  pc.py stream OUT SECONDS [KSPS [8]]  CH32 only: samples without a gap into a file, 16 bits each (or 8), at the nearest rate not above KSPS
  pc.py trim                 try all oscillator trim values, keep the best
  pc.py pc14                 speed of pin PC14, only if the pin is free
  pc.py reset                software reset, then the reset flags (flash build only: the RAM build would not come back)
  pc.py all OUT.png          info, link 1 MB, trim, screen, pc14
  pc.py --selftest           no hardware"""
import struct, sys, time

HDR = struct.Struct("<4s6Ii")

def port(wait=0):
    from serial.tools import list_ports
    t = time.time()
    while True:
        p = next((p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x1209, 1)), None)
        if p or time.time() - t > wait: return p or sys.exit("device 1209:0001 not found")
        time.sleep(.2)

def connect(wait=0):
    import serial
    d = port(wait)
    for i in range(20):                                       # just plugged in: the system may still be setting up the rights
        try: s = serial.Serial(d, 115200, timeout=.1); break
        except (serial.SerialException, PermissionError):
            if i == 19: raise
            time.sleep(.2)
    s.reset_input_buffer()
    drain(s); s.timeout = 5; return s

def drain(s):
    """Leftovers of an interrupted transfer; they can start late, so wait for 0.3 s of silence."""
    s.timeout, old, quiet = .1, s.timeout, 0
    while quiet < 3: quiet = 0 if s.read(4096) else quiet + 1
    s.timeout = old

def line(s, c):
    s.write(c.encode() + b"\n"); r = s.readline().decode("ascii", "replace").strip()
    return r or sys.exit(f"no answer to {c!r}")

def block(s, c, kind):
    for _ in range(2):
        s.write(c.encode() + b"\n"); h = s.read(HDR.size)
        if len(h) == HDR.size and h[:4] == b"N32" + kind: break
        drain(s)
    else: sys.exit(f"bad header after {c!r}: {h!r}")
    f = HDR.unpack(h); d = s.read(f[1] * 2)
    if len(d) != f[1] * 2: sys.exit(f"short data after {c!r}: {len(d)} of {f[1] * 2}")
    return f, d

def link(s, mb=1.0):
    total = left = int(mb * 1e6) & ~1; bad = 0; t = time.time()
    while left:
        f, d = block(s, f"p {min(left, 65536)}", b"p"); left -= len(d)
        bad += sum(x != (i * 40503 >> 3 & 0xFFFF) for i, x in enumerate(struct.unpack(f"<{len(d) // 2}H", d)))
    dt = time.time() - t; return f"{total / 1e6:.2f} MB in {dt:.2f} s = {total / dt / 1e3:.0f} KB/s, wrong samples: {bad}"

RATES = sorted((72e6 / (2 * (d + 1)) / c, s, d) for d in range(4) for s, c in enumerate((14, 20, 26, 41, 54, 68, 84, 252)))

def stream(s, seconds, ksps=150, bits=16):
    """(samples per second, error, bytes). The end mark follows the last block, so the length tells where it is."""
    rate, samp, div = [r for r in RATES if r[0] <= ksps * 1000 + 1][-1]; blocks = int(seconds * rate * bits / 8 / 64) + 1
    s.write(f"w {samp} {div} {bits} {blocks}\n".encode()); h = s.read(HDR.size)
    if len(h) != HDR.size or h[:4] != b"N32w": sys.exit(f"no stream: {h!r}")
    f = HDR.unpack(h); got = bytearray()
    while len(got) < blocks * 64 + HDR.size:
        d = s.read(min(65536, blocks * 64 + HDR.size - len(got)))
        got += d
        if not d or len(got) % 64 == HDR.size and got[-HDR.size:][:4] == b"N32e": break
    e = HDR.unpack(got[-HDR.size:]) if got[-HDR.size:][:4] == b"N32e" else None
    if not e or e[1] * 64 != len(got) - HDR.size: sys.exit(f"the stream broke off after {len(got)} bytes")
    return f[6] * 1000 / f[2], e[3], bytes(got[:-HDR.size])

def rgb(d):
    """palette (16 x RGB565), then 320x240 dots, 4 bits each, left dot in the high half"""
    pal = [bytes(((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)) for c in struct.unpack("<16H", d[:32])]
    return b"".join(pal[b >> 4] + pal[b & 15] for b in d[32:])

def frame(s, keys=""):
    from PIL import Image
    f, d = block(s, f"s {keys}".strip(), b"s")
    if len(d) != 32 + 38400: sys.exit(f"wrong screen size {len(d)}")
    return f, Image.frombytes("RGB", (320, 240), rgb(d)).resize((960, 720), 0)

KEYS = {"Left": "<", "Right": ">", "Up": "+", "Down": "-", "space": "_", "m": "m", "Cyrillic_softsign": "m", "l": "l", "Cyrillic_de": "l"}

class Live:
    """Fetches frames; after a broken link it keeps trying to connect again."""
    def __init__(self, open_): self.open, self.s, self.keys, self.n, self.t = open_, None, "", 0, time.time()
    def press(self, sym): self.keys += KEYS.get(sym, KEYS.get(sym.lower(), ""))
    def step(self):
        """(picture or None, title)"""
        try:
            if not self.s: self.s = self.open(); self.s.timeout = 1; self.n, self.t = 0, time.time()
            k, self.keys = self.keys[:20], self.keys[20:]; f, im = frame(self.s, k); self.n += 1
            return im, f"DSO-TC2 scope: {self.n / max(time.time() - self.t, .01):.0f} кадров/с" + (f", ошибка захвата {f[3]}" if f[3] else "")
        except (OSError, SystemExit) as e:
            try: self.s and self.s.close()
            except OSError: pass
            self.s = None; return None, f"DSO-TC2 scope: нет связи ({e})"

def live():
    import tkinter as tk
    from PIL import ImageTk
    w = tk.Tk(); lab = tk.Label(w, bg="black", width=960, height=720, bd=0); lab.pack(); v = Live(connect); w.last = None
    def key(e):
        if e.keysym == "Escape": w.destroy()
        elif e.keysym.lower() in ("s", "cyrillic_yeru"):
            if w.last: p = time.strftime("tc2-%Y%m%d-%H%M%S.png"); w.last.save(p); print("saved", p, flush=True)
        else: v.press(e.keysym)
    def tick():
        im, title = v.step(); w.title(title)
        if im: w.last = im; lab.img = ImageTk.PhotoImage(im); lab.config(image=lab.img)
        w.after(5 if im else 700, tick)
    w.bind("<Key>", key); w.lift(); w.focus_force(); w.after(10, tick); w.mainloop()

def screen(s, out, keys=""):
    f, im = frame(s, keys); im.save(out)
    return f"{out}: measured and drawn in {f[2] / f[6]:.1f} ms, capture errors {f[3]}"

def reset(s):
    old = line(s, "i")
    if " flash " not in old: sys.exit("not the flash build: after a reset the chip would start whatever is in its flash")
    s.write(b"r\n"); s.flush(); time.sleep(.05); s.close(); time.sleep(1)
    with connect(10) as n: new = line(n, "i")
    f = int(new.split("flags=")[1])
    names = [n for b, n in ((2, "pin"), (3, "power-on"), (4, "software"), (5, "watchdog"), (6, "window watchdog"), (7, "low power")) if f >> b & 1]
    return f"{new}\nreset flags 0x{f:02x}: {', '.join(names) or 'none'}"

def selftest():
    import io, os, tempfile
    from PIL import Image
    class Fake(io.BytesIO):
        timeout = 5
        def write(self, b):
            c = b.decode().split(); self.__init__()
            if c[0] == "p": n = int(c[1]) // 2; k, d = b"p", struct.pack(f"<{n}H", *(i * 40503 >> 3 & 0xFFFF for i in range(n)))
            else: k, d = b"s", struct.pack("<16H", 0xF800, 0x07E0, *[0] * 14) + b"\x01" + bytes(38399)
            super().write(HDR.pack(b"N32" + k, len(d) // 2, 720000, 0, 0, 0, 72000, 0) + d); self.seek(0)
    assert "wrong samples: 0" in link(Fake(), .2)
    with tempfile.TemporaryDirectory() as t:
        p = os.path.join(t, "a.png"); assert "10.0 ms" in screen(Fake(), p); i = Image.open(p)
        assert i.size == (960, 720) and i.getpixel((0, 0)) == (255, 0, 0) and i.getpixel((3, 0)) == (0, 255, 0) and i.getpixel((6, 0)) == (255, 0, 0)
    class Stale(Fake):                                        # the rest of an old frame comes first, once
        old = b"3" * 5000
        def write(self, b): super().write(b); d = self.old + self.getvalue(); self.old = b""; io.BytesIO.__init__(self, d)
    assert frame(Stale())[1].size == (960, 720)
    class Flow(io.BytesIO):                                   # a stream that ends by itself, and one that the device gives up after 3 blocks
        timeout, stop = 5, None
        def write(self, b):
            samp, div, bits, n = map(int, b.split()[1:]); m = self.stop or n; self.__init__(); h = lambda k, n, e: HDR.pack(b"N32" + k, n, 504, e, samp, bits, 72000, 0)
            super().write(h(b"w", n, 0) + bytes(i & 255 for i in range(m * 64)) + h(b"e", m, 1 if self.stop else 0)); self.seek(0)
    r, e, d = stream(Flow(), .01); assert e == 0 and abs(r - 142857) < 1 and len(d) % 64 == 0 and len(d) >= 2857 and d == bytes(i & 255 for i in range(len(d)))
    f = Flow(); f.stop = 3; assert stream(f, 1)[1:] == (1, bytes(i & 255 for i in range(192)))
    class Broken(Fake):
        def write(self, b): raise OSError("unplugged")
    got = []
    class Log(Fake):
        def write(self, b): got.append(b); super().write(b)
    links = [Broken(), Log()]; v = Live(lambda: links.pop(0)); assert v.step()[0] is None                    # link lost, then back
    for k in ("Left", "Up", "space", "L", "Cyrillic_softsign", "F5"): v.press(k)
    assert v.step()[0].size == (960, 720) and got == [b"s <+_lm\n"] and v.step()[0] and got[1] == b"s\n"
    print("ok")

if __name__ == "__main__":
    a = sys.argv[1:]; w = a[0] if a else ""
    if w == "--selftest": selftest()
    elif w == "info": print(line(connect(), "i"))
    elif w == "screen" and len(a) in (2, 3): print(screen(connect(), *a[1:]))
    elif w == "live": live()
    elif w == "link": print(link(connect(), *map(float, a[1:2])))
    elif w == "stream" and len(a) in (3, 4, 5):
        t = time.time(); r, err, d = stream(connect(), float(a[2]), *map(int, a[3:])); open(a[1], "wb").write(d); w8 = a[4:] == ["8"]
        print(f"{len(d) // (1 if w8 else 2)} samples of {8 if w8 else 16} bits, {r:.1f} per second, {len(d) / r / (1 if w8 else 2):.2f} s, " + ("without a gap" if not err else "STOPPED: " + {1: "this rate is too fast for the link", 2: "by a key"}[err]))
    elif w in ("trim", "pc14"): print(line(connect(), w[0] if w == "trim" else "z"))
    elif w == "reset": print(reset(connect()))
    elif w == "all" and len(a) == 2:
        s = connect(); s.timeout = 10
        for n, f in (("info", lambda: line(s, "i")), ("trim", lambda: line(s, "t")), ("link", lambda: link(s)), ("screen", lambda: screen(s, a[1])), ("pc14", lambda: line(s, "z")), ("info", lambda: line(s, "i"))):
            print(f"{n}: {f()}", flush=True)
    else: sys.exit(__doc__)
