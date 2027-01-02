#!/usr/bin/env python3
"""Talk to the scope firmware over USB (1209:0001). Needs pyserial, Pillow for pictures, numpy for the window (app.py).
  pc.py info                 version, mode, errors
  pc.py screen OUT.png [KEYS]  picture of the screen; keys: < > time, - + volts, _ run/stop, a autoset, m next item, u n up and down,
                             c coupling, x probe, e edge, r trigger mode, l layout,
                             H J trigger level, P O position, h both back
  pc.py data OUT.csv         one capture: seconds, volts
  pc.py stream OUT.csv|OUT.wav|OUT.bin SECONDS [KSPS [8]]   samples without a gap, 16 bits each (or 8), at the nearest rate not above KSPS
  pc.py gen KHZ DUTY         generator output, 1 to 80 kHz, 0 to 100 %
  pc.py zero                 zero calibration, take the probe off first
  pc.py mode menu|scope|tester    switch; pc.py page OUT.png = last page of the component tester
  pc.py link [MB]            counting pattern: integrity and speed
  pc.py --selftest           no hardware
TC2_PORT=/dev/pts/5 uses that port, for the simulator (build/sim --pty)."""
import os, struct, sys, time

HDR = struct.Struct("<4s6Ii")
INFO = struct.Struct("<7I9i12B2H4B2I")
NAMES = ("mode tb_us mv_div rate freq duty n zero gain level pos lo hi mean rms trig run tb vd sel ac x10 fall tmode waiting level_auto roll mid "
         "bat head khz duty_out held fast seq page").split()
MODES = {"menu": 0, "scope": 1, "tester": 2}


class Lost(Exception): pass


def port(wait=0):
    if os.environ.get("TC2_PORT"): return os.environ["TC2_PORT"]
    from serial.tools import list_ports
    t = time.time()
    while True:
        p = next((p.device for p in list_ports.comports() if (p.vid, p.pid) == (0x1209, 1)), None)
        if p: return p
        if time.time() - t > wait: raise Lost("device 1209:0001 not found")
        time.sleep(.2)

def connect(wait=0):
    import serial
    d = port(wait)
    for i in range(20):                                       # just plugged in: the system may still be setting up the rights
        try: s = serial.Serial(d, 115200, timeout=.1); break
        except (serial.SerialException, PermissionError) as e:
            if i == 19: raise Lost(str(e))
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
    if not r: raise Lost(f"no answer to {c!r}")
    return r

def block(s, c, kind):
    for _ in range(2):
        s.write(c.encode() + b"\n"); h = s.read(HDR.size)
        if len(h) == HDR.size and h[:4] == b"N32" + kind: break
        drain(s)
    else: raise Lost(f"bad header after {c!r}: {h[:16]!r}")
    f = HDR.unpack(h); d = s.read(f[1] * 2)
    if len(d) != f[1] * 2: raise Lost(f"short data after {c!r}: {len(d)} of {f[1] * 2}")
    return f, d

def data(s, keys=""):
    """settings and numbers as a dict, then the samples (bytes, 16 bits each) or the columns of the roll"""
    f, d = block(s, f"d {keys}".strip(), b"d")
    return unpack(d)

def unpack(d):
    i = dict(zip(NAMES, INFO.unpack(d[:INFO.size]))); k = i["n"] * 2
    if len(d) != INFO.size + k: raise Lost("data and length differ")
    i["scale"] = i["mv_div"] / 1000 / i["gain"] * (10 if i["x10"] else 1)                     # volts per code
    return i, d[INFO.size:]

def volts(i, d):
    import numpy as np
    return (np.frombuffer(d, "<u2").astype(float) - i["zero"]) * i["scale"]

def page(s, seen=0):
    """(number of the page, bytes with the 3-byte header); no bytes if nothing newer than `seen`"""
    f, d = block(s, f"t {seen}", b"t"); return f[2], d[:f[5]]

def link(s, mb=1.0):
    total = left = int(mb * 1e6) & ~1; bad = 0; t = time.time()
    while left:
        f, d = block(s, f"p {min(left, 65536)}", b"p"); left -= len(d)
        bad += sum(x != (i * 40503 >> 3 & 0xFFFF) for i, x in enumerate(struct.unpack(f"<{len(d) // 2}H", d)))
    dt = time.time() - t; return f"{total / 1e6:.2f} MB in {dt:.2f} s = {total / dt / 1e3:.0f} KB/s, wrong samples: {bad}"

RATES = sorted((72e6 / (2 * (d + 1)) / c, s, d) for d in range(4) for s, c in enumerate((14, 20, 26, 41, 54, 68, 84, 252)))
MV = (10, 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000)
ERRORS = {1: "this rate is too fast for the link", 2: "stopped", 4: "the scope is not on"}

def stream(s, seconds, ksps=150, bits=16, progress=None, stop=None):
    """(samples per second, error, bytes, zero code, volts per code). The end mark follows the last block, so the length tells where it is."""
    rate, samp, div = [r for r in RATES if r[0] <= ksps * 1000 + 1][-1]; blocks = int(seconds * rate * bits / 8 / 64) + 1
    s.write(f"w {samp} {div} {bits} {blocks}\n".encode()); h = s.read(HDR.size)
    if len(h) != HDR.size or h[:4] != b"N32w": raise Lost(f"no stream: {h!r}")
    f = HDR.unpack(h); got = bytearray(); asked = False
    if f[3]: raise Lost(ERRORS.get(f[3], f"error {f[3]}"))
    while len(got) < blocks * 64 + HDR.size:
        d = s.read(min(4096, blocks * 64 + HDR.size - len(got)))
        got += d
        if progress and d: progress(len(got) / (blocks * 64))
        if stop and stop() and not asked: s.write(b"\n"); asked = True
        if not d or len(got) % 64 == HDR.size and got[-HDR.size:][:4] == b"N32e": break
    e = HDR.unpack(got[-HDR.size:]) if got[-HDR.size:][:4] == b"N32e" else None
    if not e or e[1] * 64 != len(got) - HDR.size: raise Lost(f"the stream broke off after {len(got)} bytes")
    w = f[7]; scale = MV[min(w >> 16 & 15, 9)] / 1000 / 100 * (10 if w >> 24 & 1 else 1)
    return f[6] * 1000 / f[2], e[3], bytes(got[:-HDR.size]), w & 0xFFFF or 1792, scale

def to_volts(d, bits, zero, scale):
    import numpy as np
    return ((np.frombuffer(d, "<u2").astype(float) if bits == 16 else np.frombuffer(d, "u1") * 16. + 7.5) - zero) * scale

def save(path, rate, v, raw=b"", zero=0, scale=1, bits=16):
    """.csv: seconds and volts. .wav: 16 bits, full scale = the converter, the scale is in the file name's .txt. .bin: as they came."""
    import numpy as np
    if path.endswith(".csv"):
        with open(path, "w") as f:
            f.write("seconds,volts\n"); step = 20000
            for a in range(0, len(v), step): f.write("".join(f"{(a + k) / rate:.9f},{x:.5g}\n" for k, x in enumerate(v[a:a + step])))
    elif path.endswith(".wav"):
        import wave
        full = 2048 * scale; w = wave.open(path, "wb"); w.setnchannels(1); w.setsampwidth(2); w.setframerate(round(rate))
        w.writeframes((np.clip(v / full, -1, .99997) * 32768).astype("<i2").tobytes()); w.close()
        open(path + ".txt", "w").write(f"full scale = {full:g} V, {rate:.3f} samples per second\n")
    else:
        open(path, "wb").write(raw); open(path + ".txt", "w").write(f"{bits} bits per sample, {rate:.3f} samples per second, volts = (code{' * 16 + 7.5' if bits == 8 else ''} - {zero}) * {scale:g}\n")

def rgb(d):
    """palette (16 x RGB565), then 320x240 dots, 4 bits each, left dot in the high half"""
    pal = [bytes(((c >> 11) * 255 // 31, (c >> 5 & 63) * 255 // 63, (c & 31) * 255 // 31)) for c in struct.unpack("<16H", d[:32])]
    return b"".join(pal[b >> 4] + pal[b & 15] for b in d[32:])

def frame(s, keys=""):
    from PIL import Image
    f, d = block(s, f"s {keys}".strip(), b"s")
    if f[4] == 2: raise Lost("the tester is on: its pages come with `page`")
    if len(d) != 32 + 38400: raise Lost(f"wrong screen size {len(d)}")
    return f, Image.frombytes("RGB", (320, 240), rgb(d))

# ---------- pages of the component tester: the same rules as in tester.c ----------
def objects(b):
    """texts with their dots, and filled boxes; the page ends with up to five bytes that are not an object"""
    p, out = 0, []
    while True:
        q = b.find(0, p); t = b[p:q]
        if q < 0 or not t or len(t) > 60 or q + 10 > len(b): return out
        if t == b"Fill":
            if q + 11 > len(b): return out
            v = struct.unpack_from(">5H", b, q + 1); v = v[:2] + (319 if v[2] == 320 else v[2],) + v[3:]          # the infrared page fills one dot too far
            if not (v[0] <= v[2] < 320 and v[1] <= v[3] < 240): return out
            out.append(("Fill",) + v); p = q + 11; continue
        s, x, y, fg, bg = struct.unpack_from(">BHHHH", b, q + 1); g, i, p2 = [], 0, q + 10
        if not 8 <= s <= 96 or x >= 320 or y >= 240: return out
        while i < len(t): w = s if t[i] >= 0x80 else s // 2; n = (w + 7) // 8 * s; g.append((w, b[p2:p2 + n])); p2 += n; i += 2 if t[i] >= 0x80 else 1
        if p2 > len(b): return out
        out.append((t, s, x, y, fg, bg, g)); p = p2

class Page:
    """picture of the tester; pages of the Function menu are drawn over the one before, so keep one object and feed it every page"""
    def __init__(self): from PIL import Image; self.im, self.shown = Image.new("RGB", (320, 240)), 0
    def draw(self, raw):
        from PIL import Image, ImageDraw
        code, o, d = raw[0], objects(raw[3:]), ImageDraw.Draw(self.im); col = lambda v: ((v >> 11) * 255 // 31, (v >> 5 & 63) * 255 // 63, (v & 31) * 255 // 31)
        blue, green, tab, item = col(0x2B12), col(0x07E0), -1, 0; names = (b"Setting", b"Function", b"Explain", b"About")
        if not o: return False
        for a in o:
            if a[0] == "Fill": continue
            if a[3] == 24 and a[1] == 16 and a[5] == 0 and a[0] in names: tab = names.index(a[0])
            if a[1] == 16 and a[2] == 46 and 64 <= a[3] <= 208 and a[4] == 0x07E0 and (a[3] - 64) % 24 == 0: item = (a[3] - 64) // 24 + 1
        def head(t):
            d.rectangle((0, 0, 319, 239), 0)
            for i, (x1, x2) in enumerate(((4, 77), (79, 159), (161, 236), (238, 315))):
                if i != t: d.rounded_rectangle((x1, 14, x2, 47), 6, blue, corners=(True, True, False, False))
            d.line((0, 48, 319, 48), blue)
        panel = lambda: d.rounded_rectangle((188, 56, 300, 232), 6, col(0x2945))
        pair = raw[-2] if raw[-1] == len(o) else 1; m = {0: 88, 2: 232}.get(pair, 160)          # which two sockets the part sits in
        def wires(half, y, pair=pair):
            if pair > 2: return
            m, a, b = ((88, 16, 160), (160, 16, 304), (232, 160, 304))[pair]
            for r in ((a - 1, y, m - half, y + 2), (m + half - 1, y, b + 1, y + 2), (a - 1, y, a + 1, 205), (b - 1, y, b + 1, 205)): d.rectangle(r, green)
        if 1 <= code < 14 and tab < 0:
            d.rectangle((0, 0, 319, 39), blue); d.rectangle((0, 40, 319, 239), 0)
            if code < 3:
                d.rectangle((84, 156, 283, 231), col(0x7FFF)); d.line((44, 227, 83, 227), blue, 5); d.ellipse((22, 219, 46, 233), col(0x7FFF))
                for r in range(2):
                    for i in range(7): x = (96 if i < 3 else 100) + 24 * i; d.rectangle((x, 163 + 31 * r, x + 20, 192 + 31 * r), None, blue)
            if code == 4 and pair in (5, 7):                                                     # a trimmer with socket 1 or 3 in the middle
                x = 88 if pair == 5 else 232; wires(44, 159, 1); [d.rectangle(r, 0, green, 3) for r in ((116, 145, 203, 175), (x - 44, 209, x + 43, 238))]
                [d.rectangle(r, green) for r in ((x - 55, 222, x - 45, 224), (x + 44, 222, x + 55, 224))]
            elif code == 4:
                for k in (0, 2) if pair == 4 else (pair,): wires(44, 164, k); m = {0: 88, 2: 232}.get(k, 160); d.rectangle((m - 44, 150, m + 43, 180), 0, green, 3)           # 4: a trimmer
            if code == 12 and pair in (0, 1, 2, 9, 10, 11):                                       # a battery: plus on the left, from 9 on the right
                r, k = pair > 8, pair % 9; m = (88, 160, 232)[k]; wires(7, 149, k)
                for a, y, b, e in ((-7, 135, -1, 165), (2, 138, 8, 161), (-21, 140, -13, 141), (-18, 137, -17, 145)): d.rectangle((m - b, y, m - a, e) if r else (m + a, y, m + b, e), green)
            if code == 5: wires(8, 164); d.rectangle((m - 10, 144, m - 7, 186), green); d.rectangle((m + 6, 144, m + 9, 186), green)
            if code == 6:
                wires(40, 148)
                for k in range(4): d.arc((m - 40 + 20 * k, 139, m - 21 + 20 * k, 160), 180, 360, green, 3)
            self.shown = code
        elif tab >= 0:
            if self.shown != 32 + tab or tab == 1: head(tab); tab == 1 and panel()
            if tab == 0: d.rectangle((154, 163, 257, 179), None, col(0x5D9F)); d.rectangle((154, 196, 257, 212), None, col(0x5D9F))
            self.shown = 64 + item if tab == 1 and item else 32 + tab
        elif item and self.shown != 64 + item:
            if self.shown != 33 and self.shown < 64: head(1)
            panel(); self.shown = 64 + item
            if item == 2: d.ellipse((234, 180, 254, 200), None, "white", 2); d.text((244, 190), "V", "white", anchor="mm"); d.line((200, 202, 200, 190, 233, 190), "white"); d.line((255, 190, 288, 190, 288, 202), "white")
            if item == 3: d.rectangle((190, 144, 293, 160), None, col(0x5D9F))
            if item in (5, 6): d.rectangle((198, 64, 232, 112), None, col(0xBC40)); [d.line((205 + 10 * k, 113, 205 + 10 * k, 190), col(0xBC40), 2) for k in range(3)]
        for a in o:
            if a[0] == "Fill": d.rectangle(a[1:5], col(a[5])); continue
            t, s, x, y, fg = a[:5]
            if 3 <= self.shown < 14 and len(t) == 2 and s == 32 and fg == 0x07E0 and t[0] >= 0x80 and y < 180: wires(16, y + 15, 0 if x < 108 else 2 if x > 180 else 1)         # a diode
            if 3 <= self.shown < 14 and len(t) == 2 and s == 32 and fg == 0x07E0 and t[0] >= 0x80 and y > 200:                                                               # the lower of two
                k = 32 if x < 144 else 176; [r[0] <= r[2] and r[3] < 240 and d.rectangle(r, green) for r in ((k, y + 15, x - 1, y + 17), (x + 32, y + 15, k + 111, y + 17))]
            if 3 <= self.shown < 14 and len(t) == 1 and s == 96 and 40 < x < 96 and 4 < y < 140:                                                                             # a transistor
                row = lambda j: f"{int.from_bytes(a[6][0][1][6 * j:6 * j + 6], 'big'):048b}"; up, low = row(0).find("1"), row(95).rfind("1")
                for r in ((32, y + 47, x - 1, y + 49), (x + (up if up >= 0 else 47), y - 3, 143, y - 1), (x + max(low, 0) - 1, y + 96, 143, y + 98)): r[0] <= r[2] and r[3] < 240 and d.rectangle(r, green)
            for w, g in a[6]: self.im.paste(col(a[5]), (x, a[3], x + w, a[3] + a[1])); self.im.paste(col(a[4]), (x, a[3]), Image.frombytes("1", (w, a[1]), g)); x += w
        if self.shown in (7, 8, 11) and raw[-1] == len(o):                                              # what the page leaves out: the arrow of the channel, the diode between the right leads
            k, down = raw[-2], raw[-2] & 0x80
            if self.shown == 7:
                for i in range(10): x = 99 - i if k & 3 == 2 else 90 + i; d.rectangle((x, 138 - i // 2, x, 139 + i // 2), green)
            if k & 0xC0:
                d.rectangle((121, 91, 122, 186), green); d.rectangle((116, 143 if down else 133, 127, 144 if down else 134), green)
                for i in range(8): w = i * 5 // 7; y = 142 - i if down else 135 + i; d.rectangle((121 - w, y, 122 + w, y), green)
        if self.shown == 13 and raw[-1] == len(o):                                                      # infrared: a wave above each code, high bit first, low 5 dots, high 5 or 10
            for y, c in (65, raw[-5:-3]), (161, raw[-3:-1]):
                p = [(58, y)]
                for bit in f"{int.from_bytes(c, 'big'):016b}": x = p[-1][0]; w = 15 if bit == "1" else 10; p += [(x, y + 31), (x + 5, y + 31), (x + 5, y), (x + w, y)]
                d.line(p + [(p[-1][0], y + 31)], green)
        return True

def texts(raw):
    """texts of a page, in reading order; the socket numbers are pictures in that font, they are left out"""
    o = [a for a in objects(raw[3:]) if a[0] != "Fill" and a[0][0] < 0x80 and a[0] not in (b"!", b"$", b" ")]
    return [a[0].decode("latin1").replace("{", "Ω").replace("}", "µ") for a in sorted(o, key=lambda a: (a[3], a[2]))]

def selftest():
    import io, tempfile
    from pathlib import Path
    class Fake(io.BytesIO):
        """answers every command with what `reply` makes of it"""
        timeout = 5
        def __init__(self, reply): super().__init__(); self.reply, self.sent = reply, []
        def write(self, b): self.sent.append(b); d = self.reply(b.decode().split()); rest = self.read(); self.seek(0); self.truncate(); super().write(rest + d); self.seek(0)
    h = lambda k, d, *a: HDR.pack(b"N32" + k, len(d) // 2, *(a or (0, 0, 0, 0)), 72000, 0) + d
    def reply(c):
        if c[0] == "p": n = int(c[1]) // 2; return h(b"p", struct.pack(f"<{n}H", *(i * 40503 >> 3 & 0xFFFF for i in range(n))))
        if c[0] == "s": return h(b"s", struct.pack("<16H", 0xF800, 0x07E0, *[0] * 14) + b"\x01" + bytes(38399))
        if c[0] == "d": return h(b"d", INFO.pack(1, 200, 500, 1000000, 1000, 50, 3, 1792, 100, *[0] * 7, *[0] * 12, 3900, 0, 1, 50, 0, 0, 7, 0) + struct.pack("<3H", 1792, 1892, 1692))
    f = Fake(reply); assert "wrong samples: 0" in link(f, .2)
    im = frame(f)[1]; assert im.getpixel((0, 0)) == (255, 0, 0) and im.getpixel((1, 0)) == (0, 255, 0) and im.getpixel((2, 0)) == (255, 0, 0)
    i, d = data(f); assert i["bat"] == 3900 and i["seq"] == 7 and abs(volts(i, d) - [0, .5, -.5]).max() < 1e-9
    stale = [b"3" * 5000]; g = Fake(lambda c: (stale.pop() if stale else b"") + reply(c)); assert data(g)[0]["seq"] == 7      # the rest of an old answer comes first
    def flow(stop):
        def r(c):
            if not c: return b""
            samp, div, bits, n = map(int, c[1:]); m = stop or n; w = lambda k, n, e: HDR.pack(b"N32" + k, n, 504, e, samp, bits, 72000, 1800 | 5 << 16)
            return w(b"w", n, 0) + bytes(i & 255 for i in range(m * 64)) + w(b"e", m, 1 if stop else 0)
        return Fake(r)
    r, e, d, z, k = stream(flow(0), .01); assert e == 0 and abs(r - 142857) < 1 and len(d) % 64 == 0 and len(d) >= 2857 and d == bytes(i & 255 for i in range(len(d))) and z == 1800 and abs(k - .005) < 1e-12
    assert stream(flow(3), 1)[1:3] == (1, bytes(i & 255 for i in range(192)))
    with tempfile.TemporaryDirectory() as t:
        v = to_volts(d, 16, z, k); p = f"{t}/a.csv"; save(p, r, v); l = open(p).read().split("\n"); assert l[0] == "seconds,volts" and len(l) == len(v) + 2 and abs(float(l[5].split(",")[1]) - v[4]) < 1e-3
        save(f"{t}/a.wav", r, v, scale=k); import wave; w = wave.open(f"{t}/a.wav"); assert w.getnframes() == len(v) and w.getframerate() == 142857
    for bad in (b"", b"\x01\x00\x10" + b"A" * 300, b"\x04\x00\x05abc\x00\x18\x00\x00"): assert not Page().draw(bad) if bad else True
    here = Path.home() / "projects/fnirsi-tc2-la-2026-12-29/parts"                             # recorded pages, if they are there
    for n, want in (("002", "506.5Ω"), ("018", "hFE=321"), ("001", "M-Tester")):
        q = here / f"{n}.bin"
        if q.exists(): b = q.read_bytes(); assert Page().draw(b) and want in texts(b), texts(b)
    print("pc.py ok")

def main(a):
    w = a[0] if a else ""
    if w == "--selftest": return selftest()
    if w == "info": print(line(connect(), "i"))
    elif w == "screen" and len(a) in (2, 3): f, im = frame(connect(), *a[2:]); im.resize((960, 720), 0).save(a[1]); print(f"{a[1]}: drawn in {f[2] / f[6]:.1f} ms")
    elif w == "data" and len(a) == 2: i, d = data(connect()); v = volts(i, d); save(a[1], i["rate"], v); print(f"{len(v)} samples at {i['rate']} per second, {i['freq']} Hz, {v.min():.3f} to {v.max():.3f} V")
    elif w == "stream" and len(a) in (3, 4, 5):
        bits = 8 if a[4:] == ["8"] else 16; r, err, d, z, k = stream(connect(), float(a[2]), *map(int, a[3:4]), bits=bits) if len(a) > 3 else stream(connect(), float(a[2]))
        v = to_volts(d, bits, z, k); save(a[1], r, v, d, z, k, bits); print(f"{len(v)} samples of {bits} bits, {r:.1f} per second, {len(v) / r:.2f} s, " + ("without a gap" if not err else "STOPPED: " + ERRORS.get(err, str(err))))
    elif w == "gen" and len(a) == 3: f, _ = block(connect(), f"g {int(a[1])} {int(a[2])}", b"g"); print(f"{f[4]} kHz, {f[5]} %")
    elif w == "zero": s = connect(); s.timeout = 10; f, d = block(s, "z", b"z"); print("refused: take the signal off" if f[3] else "done", struct.unpack("<10H", d))
    elif w == "mode" and a[1:] and a[1] in MODES: s = connect(); block(s, f"o {MODES[a[1]]}", b"o"); print(line(s, "i"))
    elif w == "page" and len(a) == 2: n, b = page(connect()); p = Page(); p.draw(b) if b else sys.exit("no page yet"); p.im.resize((960, 720), 0).save(a[1]); print(*texts(b), sep="\n")
    elif w == "link": print(link(connect(), *map(float, a[1:2])))
    else: sys.exit(__doc__)

if __name__ == "__main__":
    try: main(sys.argv[1:])
    except Lost as e: sys.exit(f"{e}")
