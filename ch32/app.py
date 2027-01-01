#!/usr/bin/env python3
"""Window for the DSO-TC2 with our firmware, over USB: signal, spectrum, pages of the component tester, recording.
  app.py                     needs pyserial, numpy, Pillow, tkinter
  app.py --lang de           en, de or ru; without it the language of the system
  app.py --selftest          no hardware, no window
  app.py --shots DIR         pictures of the three views from computed data
Keys: arrows time and volts, space run/stop, A autoset, C coupling, X probe, T trigger mode, E edge, PageUp/PageDown level, S picture, Esc close.
Files go to ~/tc2. The plot shows 10 x 8 divisions; the device itself shows 7.75 x 6."""
import os, queue, re, sys, threading, time
import numpy as np
from PIL import Image, ImageDraw, ImageFont
import lang, pc
from lang import T, num, unit

BG, GRID, AXIS, INK, DIM, TRACE, TRIG, INFO = "#0b1015", "#1d2830", "#3a4b57", "#e8eef2", "#8a9aa6", "#ffdc00", "#ff8c00", "#5ac8ff"
def font(size, bold=False): return ImageFont.truetype(f"DejaVuSans{'-Bold' if bold else ''}.ttf", size)
def z(n): return max(1, round(n * Z))
DPI = 1.0                                                            # of the screen, 1 = 96 dots per inch: letters never get smaller than that
def size(w, h):
    """the picture, the plot inside it and the letters, all in proportion to the window"""
    global W, H, Z, LEFT, TOP, RIGHT, BOTTOM, F, FB
    W, H = max(480, int(w)), max(300, int(h)); Z = max(min(W / 920, H / 560), .85 * DPI); LEFT, TOP, RIGHT, BOTTOM = z(78), z(52), z(38), z(34); F, FB = font(max(11, z(16))), font(max(12, z(18)), True)
size(920, 560)
MODE = (T("AUTO", "AUTO", "АВТО"), T("NORM", "NORM", "НОРМ"), T("SINGLE", "EINZEL", "ОДИН")); DIV = T("/div", "/div", "/дел"); STOP, REC, NONE = T("Stop", "Stopp", "Стоп"), T("Record", "Aufzeichnen", "Запись"), T("no link", "keine Verbindung", "нет связи")


def base():
    im = Image.new("RGB", (W, H), BG); return im, ImageDraw.Draw(im)

def numbers(i, v):
    """texts for the line above the plot, from the samples themselves (the device counts the frequency). Always the same eight: no value moves when another one comes or goes"""
    f, ok = i["freq"], len(v) > 0; any_ = ok or i["roll"]; volt = lambda x, on=ok: unit(x, "V") if on else "---"
    return [(T("Frequency", "Frequenz", "Частота"), unit(f, "Hz") if f else "---"), (T("Period", "Periode", "Период"), unit(1 / f, "s") if f else "---"), (T("Vpp", "Uss", "Размах"), volt((i["hi"] - i["lo"]) * i["scale"], any_)), (T("Mean", "Mittel", "Среднее"), volt(i["mean"] / 16 * i["scale"], any_)),
            (T("RMS", "Ueff", "Действ."), volt(i["rms"] / 16 * i["scale"])), (T("Min", "Min", "Мин"), volt(v.min() if ok else 0)), (T("Max", "Max", "Макс"), volt(v.max() if ok else 0)), (T("Duty", "Tastgrad", "Заполн."), f"{i['duty']} %" if f else "---")]

def header(d, items):
    """name above value, every pair in a column of its own; the columns depend only on the width of the window"""
    n = max(1, min(8, int((W - z(8)) // (d.textlength(T("-88.8 mV", "-88,8 mV", "-88,8 мкВ"), FB) + z(8)))))
    for k, (name, val) in enumerate(items[:n]): x = z(8) + k * (W - z(8)) / n; d.text((x, TOP * .27), name, DIM, F, anchor="lm"); d.text((x, TOP * .68), val, INK, FB, anchor="lm")

def note(d, x, q, text):
    """a small label beside the cursor"""
    wide, high = d.textlength(text, F) + z(10), z(24); x, q = min(x + z(8), W - RIGHT - wide), max(q - z(4), TOP + high); d.rectangle((x, q - high, x + wide, q), "#22303a"); d.text((x + z(5), q - high / 2), text, INK, F, anchor="lm")

def scope(i, raw, cursor=None):
    """one capture or the roll as a picture"""
    im, d = base(); pw, ph = W - LEFT - RIGHT, H - TOP - BOTTOM; px, py = pw / 10, ph / 8
    vdiv, tdiv = i["mv_div"] / 1000 * (10 if i["x10"] else 1), i["tb_us"] * 1e-6; mid = i["pos"] * i["scale"]; cy = TOP + ph / 2
    y = lambda v: cy - (v - mid) / vdiv * py
    for k in range(11): x = LEFT + k * px; d.line((x, TOP, x, TOP + ph), AXIS if k == 5 else GRID, z(1))
    for k in range(9):
        q = TOP + k * py; d.line((LEFT, q, LEFT + pw, q), AXIS if k == 4 else GRID, z(1)); d.text((LEFT - z(6), q), unit(mid + (4 - k) * vdiv, "V") if abs(mid + (4 - k) * vdiv) > vdiv / 99 else "0", DIM, F, anchor="rm")
    clip = lambda q: np.clip(q, TOP, TOP + ph)
    if i["roll"]:
        n = i["n"]; lo, hi = np.frombuffer(raw[:n], "u1").astype(float), np.frombuffer(raw[n:2 * n], "u1").astype(float); order = (np.arange(n) + i["head"]) % n if n else []
        if n:                                                        # rows of the device picture, 32 per division, newest column on the right
            lo, hi = lo[order], hi[order]; ok = lo <= hi; x = LEFT + pw - (n - np.arange(n)) * px / 32
            a, b = clip(cy + (lo - i["mid"]) / 32 * py), clip(cy + (hi + 1 - i["mid"]) / 32 * py)
            for k in np.flatnonzero(ok): d.line((x[k], a[k], x[k], b[k]), TRACE, int(px / 32) + 2)
        v = np.array([]); d.text((LEFT + z(6), TOP + ph - z(6)), T("1 division = {}, new on the right", "1 Teilung = {}, neu ist rechts", "1 деление = {}, новое справа").format(unit(tdiv, "s")), DIM, F, anchor="ls")
    else:
        v = pc.volts(i, raw); n = len(v); c = i["trig"] if i["trig"] >= 0 else n // 2
        if n > 1 and i["rate"]:
            s = i["rate"] * tdiv / px; a = max(0, int(c - s * pw / 2) - 1); b = min(n, int(c + s * pw / 2) + 2); t = LEFT + pw / 2 + (np.arange(a, b) - c) / s; w = v[a:b]
            if s > 3:                                                # several samples per dot: lowest and highest of each column
                col = np.clip(t.astype(int), LEFT, LEFT + pw); st = np.flatnonzero(np.diff(col, prepend=-1)); lo, hi = np.minimum.reduceat(w, st), np.maximum.reduceat(w, st)
                lo[1:] = np.minimum(lo[1:], hi[:-1]); hi[1:] = np.maximum(hi[1:], np.minimum.reduceat(w, st)[:-1])
                for x, p, q in zip(col[st], clip(y(hi)), clip(y(lo))): d.line((x, p, x, q + z(1)), TRACE)
            else: d.line(list(zip(np.clip(t, LEFT, LEFT + pw).tolist(), clip(y(w)).tolist())), TRACE, z(2), joint="curve")
        q = y(i["level"] * i["scale"])
        if TOP <= q <= TOP + ph: d.polygon([(LEFT + pw, q), (LEFT + pw + z(11), q - z(7)), (LEFT + pw + z(11), q + z(7))], TRIG)
        if i["trig"] >= 0: x = LEFT + pw / 2; d.polygon([(x - z(7), TOP), (x + z(7), TOP), (x, TOP + z(9))], TRIG)
    texts = [] if i["roll"] else [unit((k - 5) * tdiv, "s") if k != 5 else "0" for k in range(11)]; step = 2 if texts and max(d.textlength(t, F) for t in texts) > px * .95 else 1
    for k, t in enumerate(texts):
        if (k - 5) % step == 0: d.text((LEFT + k * px, H - BOTTOM + z(6)), t, DIM, F, anchor="ma")
    state, colour = (T("STOP", "STOP", "СТОП"), "#ff5050") if not i["run"] else (T("WAITING FOR TRIGGER", "WARTET AUF TRIGGER", "ЖДУ ЗАПУСКА"), TRIG) if i["waiting"] else (T("FEW POINTS: take a faster time/div", "ZU WENIG PUNKTE: Zeit/div kleiner stellen", "МАЛО ТОЧЕК: нужна развёртка быстрее"), TRIG) if i["fast"] else ("", INK); d.text((LEFT + z(8), TOP + z(6)), state, colour, FB)
    header(d, numbers(i, v))
    if cursor and LEFT <= cursor[0] <= LEFT + pw and TOP <= cursor[1] <= TOP + ph:
        x, q = cursor; d.line((x, TOP, x, TOP + ph), AXIS); d.line((LEFT, q, LEFT + pw, q), AXIS)
        note(d, x, q, f"{unit((x - LEFT - pw / 2) / px * tdiv, 's')}  {unit(mid + (cy - q) / py * vdiv, 'V')}")
    return im

def spectrum_of(v, rate):
    """(frequencies, level of each in volts rms) with a Hann window; the level is right for a line between two bins to 1.5 dB"""
    n = len(v); w = np.hanning(n); a = np.abs(np.fft.rfft((v - v.mean()) * w)) / w.sum() * np.sqrt(2); return np.fft.rfftfreq(n, 1 / rate), a

def peaks(f, a, count=5):
    """the largest separate lines; a line must stand out of the noise and of the skirts that the window gives to a larger one"""
    k = np.flatnonzero((a[2:-1] > a[1:-2]) & (a[2:-1] >= a[3:])) + 2; floor = np.median(a) * 8; out, big = [], []
    for j in k[np.argsort(-a[k])][:60]:
        if len(out) == count or a[j] <= floor or a[j] < a[k].max() * 1e-3: break
        if any(abs(j - n) < 3 or a[j] < 3 * lv / (np.pi * abs(j - n) * (abs(j - n) ** 2 - 1)) for n, lv in big): continue
        l, m, r = np.log(a[j - 1:j + 2] + 1e-15); s = float(np.clip(.5 * (l - r) / (l - 2 * m + r), -.5, .5)) if l - 2 * m + r else 0
        big.append((j, a[j])); out.append((f[j] + s * f[1], float(np.exp(m - .25 * (l - r) * s))))
    return sorted(out)

def spectrum(i, raw, cursor=None):
    im, d = base(); pw, ph = W - LEFT - RIGHT, H - TOP - BOTTOM; v = np.array([]) if i["roll"] else pc.volts(i, raw)
    if len(v) < 64: d.text((W / 2, H / 2), T("The spectrum needs 20 ms/div or faster", "Das Spektrum braucht 20 ms/div oder schneller", "Для спектра нужен снимок: развёртка 20 мс/дел или быстрее"), DIM, FB, anchor="mm"); return im
    full = f, a = spectrum_of(v, i["rate"]); db = 20 * np.log10(a + 1e-9); top = float(np.ceil((max(db.max(), 20 * np.log10(i["scale"] * 3)) + 3) / 10) * 10); span = 80
    far = min(f[-1], max(20 * i["freq"], 60 * f[1])) if i["freq"] else f[-1]; n = int(np.searchsorted(f, far)) + 1; f, a, db = f[:n], a[:n], db[:n]
    X = lambda q: LEFT + q / f[-1] * pw; Y = lambda q: TOP + np.clip((top - q) / span, 0, 1) * ph
    step = next(s for s in (1, 2, 5, 10, 20, 50, 100, 200, 500, 1e3, 2e3, 5e3, 1e4, 2e4, 5e4, 1e5, 2e5, 5e5) if f[-1] / s <= min(11, pw / d.textlength(T("8888 kHz", "8888 kHz", "8888 кГц"), F)))
    for k in range(int(f[-1] / step) + 1): x = X(k * step); d.line((x, TOP, x, TOP + ph), GRID, z(1)); d.text((x, H - BOTTOM + z(6)), unit(k * step, "Hz") if k else "0", DIM, F, anchor="ma")
    for k in range(0, span + 1, 10): q = Y(top - k); d.line((LEFT, q, LEFT + pw, q), GRID, z(1)); d.text((LEFT - z(6), q), f"{top - k:.0f}", DIM, F, anchor="rm")
    d.text((z(8), H - BOTTOM + z(6)), T("dBV", "dBV", "дБВ"), DIM, F); col = X(f).astype(int); st = np.flatnonzero(np.diff(col, prepend=-1)); d.line(list(zip(col[st].tolist(), Y(np.maximum.reduceat(db, st)).tolist())), TRACE, z(1))
    p = peaks(*full)
    for q, lv in p:
        if q > f[-1]: continue
        x = X(q); yy = Y(20 * np.log10(lv)); d.polygon([(x - z(5), yy - z(10)), (x + z(5), yy - z(10)), (x, yy - z(2))], INFO)
    header(d, [(unit(q, "Hz"), unit(lv, "V")) for q, lv in p] or [(T("Spectrum", "Spektrum", "Спектр"), T("no lines above the noise", "keine Linien über dem Rauschen", "линий над шумом нет"))])
    if cursor and LEFT <= cursor[0] <= LEFT + pw and TOP <= cursor[1] <= TOP + ph:
        x = cursor[0]; k = int(np.clip((x - LEFT) / pw * (len(f) - 1), 0, len(f) - 1)); d.line((x, TOP, x, TOP + ph), AXIS); note(d, x, cursor[1], f"{unit(f[k], 'Hz')}  {db[k]:.0f} {T('dBV', 'dBV', 'дБВ')}")
    return im

def tester(pg):
    im, d = base(); k = min(W / 320, H / 240); w, h = int(320 * k), int(240 * k); im.paste(pg.im.resize((w, h), 0 if k == int(k) else 1), ((W - w) // 2, (H - h) // 2)); return im


def no_link(im):
    """the last picture, with a remark that it is old"""
    im = im.copy(); d = ImageDraw.Draw(im); y = H / 2; d.rectangle((0, y - z(34), W, y + z(34)), fill="#5a1414")
    d.text((W / 2, y - z(12)), T("NO LINK TO THE DEVICE", "KEINE VERBINDUNG ZUM GERÄT", "НЕТ СВЯЗИ С ПРИБОРОМ"), INK, FB, anchor="mm"); d.text((W / 2, y + z(14)), T("the picture is old; the window connects by itself when the device answers", "das Bild ist alt; das Fenster verbindet sich von selbst, sobald das Gerät antwortet", "картинка старая; окно подключится само, когда прибор ответит"), INK, F, anchor="mm"); return im

def missing(text):
    """(parts of the window that the program in the device has no code for, a line about it). `text` is its answer to i; the trials in RAM are called ram1, ram2, ram4, ram8"""
    p = re.search(r" ram(\d+)", text); p = int(p[1]) if p else 15
    off = [(n, k) for n, k, has in ((T("scope", "Oszilloskop", "осциллографа"), "signal spectrum run t- t+ v- v+ ac x10 edge l+ l- p+ p- home csv", p & 13), (T("tester", "Bauteiltester", "тестера"), "tester", p & 2), (T("autoset", "Autoset", "автонастройки"), "auto", p & 1), (T("trigger modes", "Triggerarten", "режимов запуска"), "mode", p & 4), (T("calibration", "Abgleich", "калибровки"), "zero", p & 1), (T("recording", "Aufzeichnung", "записи"), "rec", p & 8)) if not has]
    return {b for _, k in off for b in k.split()}, T("Trial program {} has no ", "Testprogramm {} hat nicht: ", "Пробная программа {}: в ней нет ").format(p) + ", ".join(n for n, _ in off) if off else ""

def kept(old, i, raw):
    """In NORMAL the device waits for the next event in the memory of the last one: `held`, no samples. The window goes on showing its own copy, with the new state"""
    if not i["held"] or not old or old[0]["roll"] or not old[0]["n"]: return [i, raw]
    return [old[0] | {k: i[k] for k in ("mode", "run", "waiting", "tmode", "fall", "level", "level_auto", "pos", "tb", "tb_us", "vd", "mv_div", "sel", "bat", "khz", "duty_out", "held", "seq")}, old[1]]

class Link(threading.Thread):
    """Talks to the device beside the window. `want` takes calls; results come out of `got` as (kind, ...)."""
    def __init__(self, open_=pc.connect):
        super().__init__(daemon=True); self.open, self.want, self.got, self.keys, self.end, self.stop_rec, self.lock = open_, queue.Queue(), queue.Queue(), "", False, False, threading.Lock()
    def press(self, k):
        with self.lock: self.keys += k
    def call(self, f): self.want.put(f)
    def run(self):
        s, seen, last = None, 0, -1
        while not self.end:
            try:
                if not s: s = self.open(); s.timeout = 2; seen, last = 0, -1; t = pc.line(s, "i"); self.got.put(("link", t))
                if " ram16" in t: raise pc.Lost(T("trial program 16 is in the device, it is for PulseView", "im Gerät läuft Testprogramm 16, es ist für PulseView", "в приборе пробная программа 16, она для PulseView"))
                if not self.want.empty(): self.want.get()(s); continue
                with self.lock: k, self.keys = self.keys[:16], self.keys[16:]
                i, raw = pc.data(s, k)
                if i["mode"] == 2:
                    n, b = pc.page(s, seen)
                    if b: seen = n; self.got.put(("page", b))
                    time.sleep(.1)
                elif i["seq"] == last and not k: time.sleep(.02)          # nothing new: leave the device alone for a moment
                last = i["seq"]
                if self.got.qsize() < 3: self.got.put(("data", i, raw))
            except (OSError, pc.Lost) as e:
                try: s and s.close()
                except OSError: pass
                s = None; self.got.put(("lost", str(e))); time.sleep(1)


def window():
    import tkinter as tk
    from tkinter import ttk
    from PIL import ImageTk
    out = os.path.expanduser("~/tc2"); root = tk.Tk(); root.title("DSO-TC2"); root.configure(bg=BG); link = Link(); st = {"view": "signal", "data": None, "cursor": None, "im": None, "n": 0, "t": time.time(), "rec": False, "want": None, "first": True, "off": set(), "lost": False}; pg = pc.Page()
    style = ttk.Style(root); style.theme_use("clam")
    for n in ("TFrame", "TLabel", "TButton", "TEntry"): style.configure(n, background="#16202a", foreground=INK, bordercolor="#2b3a46", lightcolor="#2b3a46", darkcolor="#2b3a46", fieldbackground="#0b1015", insertcolor=INK, font=("DejaVu Sans", 10))
    style.configure("On.TButton", background="#185ac8", foreground=INK)
    style.map("TButton", foreground=[("disabled", "#4a5a66")], background=[("disabled", "#111a22"), ("active", "#24527a")]); big = max(1.0, min(2.5, root.winfo_fpixels("1i") / 96)); global DPI; DPI = big; style.map("TEntry", fieldbackground=[("disabled", "#111a22")], foreground=[("disabled", "#4a5a66")])
    lab = tk.Canvas(root, bg=BG, bd=0, highlightthickness=0, width=round(920 * big), height=round(600 * big)); lab.grid(row=0, column=0, sticky="nsew"); root.columnconfigure(0, weight=1); root.rowconfigure(0, weight=1); root.minsize(round(760 * big), round(480 * big)); side = ttk.Frame(root, padding=8); side.grid(row=0, column=1, sticky="ns"); status = tk.Label(root, bg="#101820", fg=DIM, anchor="w", padx=8, pady=4, font=("DejaVu Sans", 10)); status.grid(row=1, column=0, columnspan=2, sticky="we")
    def say(t): status.config(text=t)
    row = [0]; B = {}
    def line_(*items):
        f = ttk.Frame(side); f.grid(row=row[0], column=0, sticky="we", pady=2); row[0] += 1
        for k, (name, text, do) in enumerate(items):
            f.columnconfigure(k, weight=1)
            if do is None: w = ttk.Label(f, text=text, anchor="center", width=12)
            else: w = ttk.Button(f, text=text, command=do, width=8, takefocus=False)
            w.grid(row=0, column=k, sticky="we", padx=1); B[name] = w
    key = lambda c: lambda: link.press(c)
    def view(v):
        if st["view"] == "tester" and v != "tester" and (st["data"] and st["data"][0]["mode"] == 2): return say(T("To leave the tester switch the device off and on with its POWER key", "Den Bauteiltester verlässt man am Gerät: mit POWER aus- und einschalten", "Из тестера выходят на приборе: выключите и включите его кнопкой POWER"))
        change = (v == "tester") != (st["view"] == "tester"); st["view"] = v
        if change: st["want"] = m = 2 if v == "tester" else 1; link.call(lambda s: pc.block(s, f"o {m}", b"o"))
        redraw()
    line_(("signal", T("Signal", "Signal", "Сигнал"), lambda: view("signal")), ("spectrum", T("Spectrum", "Spektrum", "Спектр"), lambda: view("spectrum")), ("tester", T("Tester", "Tester", "Тестер"), lambda: view("tester")))
    line_(("run", T("Run", "Start", "Пуск"), key("_")), ("auto", T("Autoset", "Autoset", "Авто"), key("a")))
    line_(("t-", "◀", key("<")), ("time", "", None), ("t+", "▶", key(">")))
    line_(("v-", "◀", key("+")), ("volt", "", None), ("v+", "▶", key("-")))
    line_(("ac", "AC", key("c")), ("x10", "X1", key("x")))
    line_(("mode", MODE[0], key("r")), ("edge", T("Rising", "Steigend", "Фронт"), key("e")))
    line_(("l+", T("Trig ▲", "Trig ▲", "Ур. ▲"), key("H")), ("l-", T("Trig ▼", "Trig ▼", "Ур. ▼"), key("J")), ("p+", T("Pos ▲", "Pos ▲", "Луч ▲"), key("P")), ("p-", T("Pos ▼", "Pos ▼", "Луч ▼"), key("O")))
    line_(("home", T("Trigger and position: reset", "Trigger, Position: Mitte", "Уровень и луч: сброс"), key("h")))
    def field(name, text, value, steps):
        """a number between two large buttons; `steps` = the values they go through, any other one can be typed. The wheel works too"""
        f = ttk.Frame(side); f.grid(row=row[0], column=0, sticky="we", pady=2); row[0] += 1; f.columnconfigure(0, weight=1); v = tk.StringVar(value=value)
        def go(up):
            try: x = float(v.get().replace(",", "."))
            except ValueError: x = steps[0]
            k = [q for q in steps if (q > x + 1e-6 if up > 0 else q < x - 1e-6)]; v.set(str((k[0] if up > 0 else k[-1]) if k else steps[-1 if up > 0 else 0]))
        ttk.Label(f, text=text).grid(row=0, column=0, sticky="w"); e = ttk.Entry(f, textvariable=v, width=6, justify="center", font=("DejaVu Sans", 12)); e.grid(row=0, column=2, sticky="ns")
        for c, t, up in ((1, "−", -1), (3, "+", 1)): B[name + t] = w = tk.Button(f, text=t, command=lambda up=up: go(up), width=2, font=("DejaVu Sans", 14, "bold"), bg="#24384a", fg=INK, activebackground="#24527a", activeforeground=INK, disabledforeground="#4a5a66", bd=0, highlightthickness=0, repeatdelay=400, repeatinterval=90, takefocus=False); w.grid(row=0, column=c, padx=2)
        for w in (f, e): w.bind("<Button-4>", lambda _: go(1)); w.bind("<Button-5>", lambda _: go(-1)); w.bind("<MouseWheel>", lambda q: go(1 if q.delta > 0 else -1))
        e.bind("<Return>", lambda _: root.focus_set()); B[name] = e; return v
    def title(t): ttk.Label(side, text=t, font=("DejaVu Sans", 11, "bold")).grid(row=row[0], column=0, sticky="w", pady=(14, 2)); row[0] += 1
    title(T("Generator (5 V square)", "Generator (Rechteck 5 V)", "Генератор (меандр 5 В)")); khz = field("khz", T("Frequency, kHz", "Frequenz, kHz", "Частота, кГц"), "1", list(range(1, 81))); duty = field("duty", T("Duty, %", "Tastgrad, %", "Заполнение, %"), "50", list(range(0, 101, 5)))
    gen = {"device": None, "t": 0, "job": None}                         # what the device has; last change by the user; the change that waits to be sent
    def gen_send():
        gen["job"] = None
        try: a, b = int(khz.get()), int(duty.get())
        except ValueError: return say(T("Generator: whole numbers only", "Generator: nur ganze Zahlen", "Генератор: нужны целые числа"))
        if not (1 <= a <= 80 and 0 <= b <= 100): return say(T("Generator: 1 to 80 kHz, 0 to 100 %", "Generator: 1 bis 80 kHz, 0 bis 100 %", "Генератор: от 1 до 80 кГц, от 0 до 100 %"))
        if (a, b) != gen["device"]: link.call(lambda s: link.got.put(("gen", *pc.block(s, f"g {a} {b}", b"g")[0][4:6])))
    def gen_changed(*_):                                                # every change goes to the device by itself, a moment after the last key or click
        gen["t"] = time.time()
        if gen["job"]: root.after_cancel(gen["job"])
        gen["job"] = root.after(250, gen_send)
    def gen_shown(a, b):                                                # the numbers follow the device, but not while the user changes them
        if (a, b) == gen["device"] or not a or gen["job"] or time.time() - gen["t"] < 1: return
        gen["device"] = a, b; khz.set(str(a)); duty.set(str(b)); root.after_cancel(gen["job"]); gen["job"] = None; gen["t"] = 0
    for v in (khz, duty): v.trace_add("write", gen_changed)
    title(T("Recording without gaps", "Aufzeichnung ohne Lücken", "Запись без пропусков")); sec = field("sec", T("Length, s", "Dauer, s", "Длительность, с"), "10", [1, 2, 5, 10, 20, 30, 60, 120, 300, 600, 1800, 3600]); rate = field("rate", T("Rate, kS/s", "Rate, kS/s", "Отсчётов, тыс./с"), "142", sorted({int(r[0] / 1000) for r in pc.RATES if 36e3 < r[0] < 540e3}))
    def name(ext): os.makedirs(out, exist_ok=True); return f"{out}/{time.strftime('%Y%m%d-%H%M%S')}.{ext}"
    def record():
        if st["rec"]: link.stop_rec = True; return
        try: a, b = float(sec.get().replace(",", ".")), int(rate.get())
        except ValueError: return say(T("Recording: numbers only", "Aufzeichnung: nur Zahlen", "Запись: нужны числа"))
        if not (0 < a <= 3600 and 36 <= b <= 540): return say(T("Recording: up to 3600 s, 36 to 540 kS/s", "Aufzeichnung: bis 3600 s, 36 bis 540 kS/s", "Запись: до 3600 с, от 36 до 540 тысяч отсчётов в секунду"))
        bits = 16 if b <= 220 else 8; b += 1; st["rec"] = True; link.stop_rec = False; B2.config(text=STOP); path = name("wav")
        def work(s):
            try:
                r, err, d, z, k = pc.stream(s, a, b, bits, lambda p: link.got.qsize() < 20 and link.got.put(("say", T("Recording", "Aufzeichnung", "Запись") + f": {p * 100:.0f} %")), lambda: link.stop_rec)
                v = pc.to_volts(d, bits, z, k); pc.save(path, r, v, scale=k); len(v) < 2e6 and pc.save(path[:-3] + "csv", r, v)
                link.got.put(("rec", f"{path}: {num(len(v) / r, 2)} {T('s', 's', 'с')}, {num(r / 1000, 1)} {T('kS/s', 'kS/s', 'тыс. отсчётов/с')}, {bits} {T('bits', 'Bit', 'бит')}" + ("" if err in (0, 2) else T(", STOPPED: ", ", ABGEBROCHEN: ", ", ОСТАНОВЛЕНО: ") + f"{pc.ERRORS.get(err, err)}")))
            except pc.Lost as e: link.got.put(("rec", T("Recording failed: ", "Aufzeichnung fehlgeschlagen: ", "Запись не вышла: ") + str(e))); raise
        link.call(work)
    line_(("rec", REC, record)); B2 = B["rec"]
    def picture():
        if st["im"]: p = name("png"); st["im"].save(p); say(p)
    def table():
        if st["data"] and not st["data"][0]["roll"] and st["data"][0]["n"]: i, raw = st["data"]; p = name("csv"); pc.save(p, i["rate"], pc.volts(i, raw)); say(p)
        else: say(T("No capture of a signal", "Kein Signal erfasst", "Снимка сигнала нет"))
    def zero():
        def work(s): s.timeout = 10; f, d = pc.block(s, "z", b"z"); s.timeout = 2; link.got.put(("say", T("Calibration failed: take the probe off the signal", "Abgleich fehlgeschlagen: Tastkopf vom Signal nehmen", "Калибровка не вышла: снимите щуп с сигнала") if f[3] else T("Zero calibration: done", "Nullabgleich: fertig", "Калибровка нуля: готово")))
        say(T("Zero calibration...", "Nullabgleich...", "Калибровка нуля...")); link.call(work)
    line_(("png", T("Picture", "Bild", "Картинка"), picture), ("csv", T("Table", "Tabelle", "Таблица"), table)); line_(("zero", T("Calibrate zero (probe off)", "Nullabgleich (Tastkopf ab)", "Калибровка нуля (щуп снят)"), zero))
    def show(im): st["im"] = im; lab.img = ImageTk.PhotoImage(im); lab.delete("all"); lab.create_image(0, 0, anchor="nw", image=lab.img)
    def redraw():
        v, dat = st["view"], st["data"]
        try: im = tester(pg) if v == "tester" else None if not dat else (scope if v == "signal" else spectrum)(*dat, st["cursor"])
        except (ValueError, ZeroDivisionError, pc.Lost) as e: return say(T("Drawing: ", "Zeichnen: ", "Рисование: ") + str(e))
        if im: show(no_link(im) if st["lost"] else im)
    def tick():
        new = False
        try:
            while True:
                k, *a = link.got.get_nowait()
                if k == "data":
                    i = a[0]; gen_shown(i["khz"], i["duty_out"]); new = True; st["data"] = kept(st["data"], *a); st["n"] += 1; B["run"].config(text=STOP if i["run"] else T("Run", "Start", "Пуск"), style="TButton" if i["run"] else "On.TButton"); B["time"].config(text=unit(i["tb_us"] * 1e-6, "s") + DIV); B["volt"].config(text=unit(i["mv_div"] / 1000 * (10 if i["x10"] else 1), "V") + DIV)
                    B["ac"].config(text="AC" if i["ac"] else "DC"); B["x10"].config(text="X10" if i["x10"] else "X1"); B["mode"].config(text=MODE[i["tmode"] % 3]); B["edge"].config(text=T("Falling", "Fallend", "Спад") if i["fall"] else T("Rising", "Steigend", "Фронт"))
                    if i["mode"] == st["want"]: st["want"] = None
                    if st["want"] is None:
                        if i["mode"] == 0 and st["first"]: st["first"] = False; st["want"] = m = 2 if st["view"] == "tester" else 1; link.call(lambda s, m=m: pc.block(s, f"o {m}", b"o"))      # it starts with its menu; opened later, the menu stays
                        elif i["mode"] and (i["mode"] == 2) != (st["view"] == "tester"): st["view"] = "tester" if i["mode"] == 2 else "signal"                            # changed on the device
                    dt = time.time() - st["t"]
                    if dt > 2: root.title(f"DSO-TC2: {st['n'] / dt:.0f} " + T("captures/s", "Bilder/s", "снимков/с") + (T(", battery ", ", Akku ", ", аккумулятор ") + unit(i["bat"] / 1000, "V") if i["bat"] else "") + (T(", waiting for the trigger", ", wartet auf Trigger", ", ждёт запуска") if i["waiting"] else "")); st["n"], st["t"] = 0, time.time()
                elif k == "gen": gen["device"] = a[0], a[1]; say(T("Generator: {} kHz, {} %", "Generator: {} kHz, {} %", "Генератор: {} кГц, {} %").format(*a))
                elif k == "link":
                    gen["device"] = None; st["lost"] = False
                    st["first"] = True; st["off"], t = missing(a[0]); say(t or a[0].split(" resets")[0])
                    for n, w in B.items(): w.config(state="disabled" if n.rstrip("−+") in st["off"] or n in st["off"] or "rec" in st["off"] and n.rstrip("−+") in ("sec", "rate") else "normal")
                elif k == "page": pg.draw(a[0]); new = True; say("  ".join(pc.texts(a[0]))[:150])
                elif k == "lost": root.title("DSO-TC2: " + NONE); say(f"{NONE}: {a[0]}"); st["rec"] = False; st["lost"] = new = True; B2.config(text=REC)
                elif k == "rec": st["rec"] = False; B2.config(text=REC); say(a[0])
                else: say(a[0])
        except queue.Empty: pass
        for v in ("signal", "spectrum", "tester"): B[v].config(style="On.TButton" if st["view"] == v else "TButton")
        if new: redraw()
        root.after(15, tick)
    def press(e):
        if str(e.widget).endswith("entry") and e.keysym not in ("Escape",): return
        k = e.keysym.lower(); m = {"left": "<", "right": ">", "up": "+", "down": "-", "space": "_", "a": "a", "cyrillic_ef": "a", "c": "c", "cyrillic_es": "c", "x": "x", "cyrillic_che": "x", "t": "r", "cyrillic_ie": "r", "e": "e", "cyrillic_u": "e", "prior": "H", "next": "J"}
        if k == "escape": root.destroy()
        elif k in ("s", "cyrillic_yeru"): picture()
        elif k in m and not (m[k] == "a" and "auto" in st["off"] or m[k] == "r" and "mode" in st["off"]): link.press(m[k])
    def move(e): st["cursor"] = (e.x, e.y); st["data"] and st["view"] != "tester" and redraw()
    def leave(e): st["cursor"] = None
    lab.bind("<Motion>", move); lab.bind("<Leave>", leave); root.bind("<Key>", press); lab.bind("<Button-1>", lambda e: root.focus_set())
    def hint(): im, d = base(); d.text((W / 2, H / 2), T("Connect the device with a USB cable", "Gerät mit USB-Kabel anschließen", "Подключите прибор кабелем USB"), DIM, FB, anchor="mm"); show(im); st["im"] = None
    def sized(e):
        if (e.width, e.height) != (W, H): size(e.width, e.height); redraw() if st["data"] else hint()
    lab.bind("<Configure>", sized); size(round(920 * big), round(600 * big)); hint()
    link.start(); tick(); root.mainloop(); link.end = True


def fake(kind="sine", tb=200, mv=500, n=7420, **k):
    """settings and samples as the device would send them"""
    import struct
    rate = min(2571428, int(n / (tb * 16e-6))); t = np.arange(n) / rate; f = 2.6 / (tb * 1e-5); v = np.sin(2 * np.pi * f * t) * 1.2 + .25 * np.sin(6 * np.pi * f * t) if kind == "sine" else np.where((f * t) % 1 < .3, 1.5, -.5)
    c = np.clip(1795 + v * 1000 * 100 / mv + np.random.default_rng(1).normal(0, 2, n), 0, 4095).astype("<u2"); up = np.flatnonzero((c[:-1] < 1795) & (c[1:] >= 1795)); trig = int(up[abs(up - n // 2).argmin()]) if len(up) else -1
    i = dict.fromkeys(pc.NAMES, 0) | dict(mode=1, tb_us=tb, mv_div=mv, rate=rate, freq=round(f), duty=50, n=n, zero=1795, gain=100, trig=trig, lo=int(min(c, default=1795)) - 1795, hi=int(max(c, default=1795)) - 1795, run=1, mid=116, level=0) | k; i["scale"] = mv / 1e5 * (10 if i["x10"] else 1)
    return i, c.tobytes()

def rolled(n=248):
    i = fake()[0] | dict(roll=1, n=n, head=100, tb_us=500000, freq=0); y = 116 + 60 * np.sin(np.arange(n) / 20); y = np.roll(y, 100).astype("u1"); lo, hi = y.copy(), y + 2; lo[100], hi[100] = 255, 0; return i, lo.tobytes() + hi.tobytes()

def selftest():
    for l, want in enumerate((("1.23 kV", "12.3 mV", "0 V", "-3.30 V", "1.00 kHz", "50.0 kHz", "5.00 µs", "0 V"), ("1,23 kV", "12,3 mV", "0 V", "-3,30 V", "1,00 kHz", "50,0 kHz", "5,00 µs", "0 V"), ("1,23 кВ", "12,3 мВ", "0 В", "-3,30 В", "1,00 кГц", "50,0 кГц", "5,00 мкс", "0 В"))):
        was, lang.n = lang.n, l; got = [unit(v, u) for v, u in ((1234.5, "V"), (.0123, "V"), (0, "V"), (-3.3, "V"), (999.7, "Hz"), (50000, "Hz"), (5e-6, "s"), (1e-12, "V"))]; lang.n = was; assert got == list(want), got
    r = 1e5; t = np.arange(8192) / r; f, a = spectrum_of(1.5 + 2 * np.sin(2 * np.pi * 7013 * t) + .1 * np.sin(2 * np.pi * 21039 * t), r); p = peaks(f, a); assert len(p) == 2 and abs(p[0][0] - 7013) < 3 and abs(p[1][0] - 21039) < 3 and abs(p[0][1] - 2 / 2 ** .5) < .06 and abs(p[1][1] - .1 / 2 ** .5) < .004, p
    yellow = lambda im: np.argwhere((np.asarray(im) == (255, 220, 0)).all(2))
    i, raw = fake("square", mv=500); q = yellow(scope(i, raw)); ph = (H - TOP - BOTTOM) / 8; top = TOP + ph * 4 - 3 * ph                 # 1.5 V at 0.5 V per division
    assert abs(q[:, 0].min() - top) < 5 and abs(q[:, 1].min() - LEFT) < 3 and abs(q[:, 1].max() - (W - RIGHT)) < 3, (q.min(0), q.max(0), top)
    for a in (fake(tb=5), fake(tb=20000), fake(n=2), fake(n=0), fake(mv=10), fake(x10=1, pos=300), rolled()):
        for c in (None, (300, 200), (0, 0)): scope(*a, c); spectrum(*a, c)
    for w, h in ((480, 300), (1840, 1200), (2600, 900), (920, 560)):   # any window: inside the picture, nothing outside the plot, the waiting state is written
        size(w, h); im = scope(*fake(waiting=1)); q = yellow(im); assert im.size == (W, H) == (w, h) and q[:, 0].min() >= TOP and q[:, 0].max() <= H - BOTTOM and q[:, 1].min() >= LEFT - 2 and q[:, 1].max() <= W - RIGHT + 2
        assert np.argwhere((np.asarray(im)[TOP:TOP + z(30), LEFT:LEFT + z(160)] == (255, 140, 0)).all(2)).size > 20; spectrum(*fake(), (w // 2, h // 2)); scope(*rolled()); assert tester(pc.Page()).size == (w, h)
    im = scope(*fake()); q = np.asarray(no_link(im)) != np.asarray(im); assert q[H // 2 - z(30):H // 2 + z(30)].any(2).mean() > .9 and not q[:H // 2 - z(36)].any()
    assert missing("DSO-TC2 0.2 ch32 flash mhz=72") == (set(), ""); off, t = missing("DSO-TC2 0.2 ch32 ram4 nmax=456"); assert "rec" in off and "auto" in off and "mode" not in off and "signal" not in off and T("recording", "Aufzeichnung", "записи") in t; assert "rec" not in missing("DSO-TC2 0.2 ch32 ram8 nmax=900")[0]
    a, raw = fake(); empty = dict(a, n=0, held=1, waiting=1, trig=-1, lo=0, level=7); b, r = kept([a, raw], empty, b""); assert r == raw and (b["n"], b["lo"], b["trig"], b["waiting"], b["level"]) == (a["n"], a["lo"], a["trig"], 1, 7)      # the last event stays
    assert kept([a, raw], dict(empty, held=0), b"")[1] == b"" and kept(None, empty, b"")[1] == b"" and kept([a, raw], a, b"new")[1] == b"new"
    top = lambda **k: np.asarray(scope(*fake(**k)))[:TOP]; p, q = top(freq=950, duty=9), top(freq=1000, duty=50); n = W - z(8); x = np.flatnonzero((p != q).any((0, 2))) - z(8); assert len(x) and set((x // (n / 8)).astype(int)) == {0, 1, 7}, x      # 950 Hz -> 1,00 kHz moves nothing else
    class Port:                                                       # link lost, found again, the keys arrive
        timeout, log, dead = 2, [], [1]
        def write(self, b):
            if self.dead: self.dead.pop(); raise OSError("unplugged")
            self.log.append(b); i, raw = fake(n=8); h = pc.INFO.pack(*[int(i[n]) for n in pc.NAMES]) + raw; self.buf = b"text\r\n" if b == b"i\n" else pc.HDR.pack(b"N32d", len(h) // 2, 0, 0, 0, 0, 0, 0) + h
        def read(self, n): d, self.buf = self.buf[:n], self.buf[n:]; return d
        def readline(self): return self.buf
        def close(self): pass
    l = Link(Port); l.press("<+"); l.start(); got = [l.got.get(timeout=5)[0] for _ in range(3)]; l.end = True; assert got == ["lost", "link", "data"] and b"d <+\n" in Port.log, (got, Port.log)
    print("app.py ok")

if __name__ == "__main__":
    a = sys.argv[1:]
    if a == ["--selftest"]: selftest()
    elif a[:1] == ["--shots"] and len(a) == 2: scope(*fake(), (600, 300)).save(a[1] + "/signal.png"); scope(*fake("square", tb=20, mv=1000)).save(a[1] + "/square.png"); spectrum(*fake()).save(a[1] + "/spectrum.png"); scope(*rolled()).save(a[1] + "/roll.png")
    elif not a: window()
    else: sys.exit(__doc__)
