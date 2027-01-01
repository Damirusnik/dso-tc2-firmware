#!/usr/bin/env python3
"""The screen of the device on its own, to think about the interface without the device. The pictures come from the drawing code of the firmware (ui.c).
  mock.py                window: screen three times as large, its keys (hold = long press), a signal to change. A saved ui.c shows at once.
  mock.py --sheet DIR    picture of every state, one sheet for each of the arrangements 1 to 4
  --lang de              en, de or ru, for the texts here and on the screen; without it the language of the system
Needs gcc, make, numpy, Pillow, pyserial, tkinter."""
import os, re, subprocess, sys, time
import numpy as np
from PIL import Image, ImageDraw, ImageFont
HERE = os.path.dirname(os.path.abspath(__file__)); os.chdir(HERE)
import lang, pc
from lang import T, num
WAYS = (T("1  All below, time on top", "1  Alles unten, Zeit oben", "1  Всё внизу, сверху время"), T("2  0 V on top beside the time", "2  0 V oben neben der Zeit", "2  0 В сверху рядом со временем"), T("3  Trigger on top, input below", "3  Trigger oben, Eingang unten", "3  Запуск сверху, вход внизу"),
    T("4  Scales on top, long OK changes the bar", "4  Skalen oben, OK lang wechselt die Zeile", "4  Масштабы сверху, долгое OK меняет строку"))
STATES = ((T("running, automatic level", "läuft, Pegel automatisch", "пуск, автоуровень"), "sel=-1"), (T("time chosen", "Zeit gewählt", "выбрано время"), "sel=time"), (T("volts chosen", "Volt gewählt", "выбраны вольты"), "sel=volt"), (T("zero position chosen", "Nulllage gewählt", "выбран сдвиг нуля"), "sel=pos pos=-120"), (T("level chosen, set by hand", "Pegel gewählt, von Hand", "выбран уровень, задан рукой"), "sel=level level=90 level_auto=0"), (T("edge chosen: falling", "Flanke gewählt: fallend", "выбран фронт: спад"), "sel=edge fall=1"),
    (T("waiting, mode NORM", "wartet, Modus NORM", "ждёт запуска, режим НОРМ"), "sel=mode mode=1 waiting=1 level=250 level_auto=0"), (T("stopped, volts chosen", "gestoppt, Volt gewählt", "остановлено, выбраны вольты"), "run=0 sel=volt"), (T("probe X10, DC", "Tastkopf X10, DC", "щуп X10, DC"), "sel=probe x10=1 ac=0 vd=9 tb=14 pos=-333 level=-333 level_auto=0"), (T("no signal", "kein Signal", "нет сигнала"), "pp=0"), (T("slow sweep", "langsame Ablenkung", "медленная развёртка"), "tb=14 sel=-1"), (T("the longest texts", "die längsten Texte", "самые длинные надписи"), "x10=1 vd=5 tb=7 pos=-888 level=-777 level_auto=0 mode=1 waiting=1 sel=level"))

def make(way):
    r = subprocess.run(["make", f"build/host{way}", f"build/mock{way}"], capture_output=True, text=True); return r.returncode == 0, r.stderr[-600:]

def picture(way, state):
    out = f"build/state{way}.565"; subprocess.run([f"build/host{way}", out, "state", *state.split()], check=True, env=dict(os.environ, TC2_LANG=str(lang.n))); d = np.fromfile(out, "<u2").reshape(240, 320).astype(int)
    return Image.fromarray(np.stack([(d >> 11) * 255 // 31, (d >> 5 & 63) * 255 // 63, (d & 31) * 255 // 31], 2).astype("u1"))

def sheet(way, k=2, across=3):
    f = ImageFont.truetype("DejaVuSans.ttf", 18); w, h = 320 * k + 16, 240 * k + 40; rows = -(-len(STATES) // across); im = Image.new("RGB", (w * across + 16, h * rows + 56), "#dfe5ea"); d = ImageDraw.Draw(im); d.text((16, 14), T("Arrangement ", "Anordnung ", "Расположение ") + WAYS[way - 1], "#101820", ImageFont.truetype("DejaVuSans-Bold.ttf", 22))
    for n, (name, state) in enumerate(STATES): x, y = 16 + n % across * w, 56 + n // across * h; d.text((x, y), name, "#101820", f); im.paste(picture(way, state).resize((320 * k, 240 * k), 0), (x, y + 24))
    return im

class Sim:
    """the firmware in the simulator, on a pseudo terminal"""
    def __init__(self, way):
        self.p = subprocess.Popen([f"build/mock{way}", "--pty"], stdout=subprocess.PIPE, stderr=subprocess.DEVNULL, text=True); os.environ["TC2_PORT"] = self.p.stdout.readline().strip(); self.s = pc.connect(); pc.block(self.s, "o 1", b"o")
    def key(self, k): pc.block(self.s, f"k {k}", b"k")
    def signal(self, kind, hz, pp, off): self.s.write(f"~ {kind} {hz} {pp} {off}\n".encode())
    def language(self, n): self.s.write(f"~ lang {n}\n".encode())
    def screen(self): return pc.frame(self.s)[1]
    def close(self): self.s.close(); self.p.kill(); self.p.wait()

def window():
    import tkinter as tk
    from PIL import ImageTk
    root = tk.Tk(); root.title(T("DSO-TC2: the screen alone", "DSO-TC2: nur der Bildschirm", "DSO-TC2: макет экрана")); root.configure(bg="#c9a400"); way = tk.IntVar(value=4); st = {"sim": None, "stamp": 0, "im": None}; files = [f for f in os.listdir(".") if re.fullmatch(r"(ui|main|sim|tester|scpi)\.[ch]|font\.py", f)]
    lab = tk.Label(root, bd=6, bg="#101010"); lab.grid(row=0, column=0, rowspan=2, padx=12, pady=12); side = tk.Frame(root, bg="#c9a400"); side.grid(row=0, column=1, sticky="n", pady=12, padx=(0, 12)); note = tk.Label(root, bg="#c9a400", anchor="w", justify="left", wraplength=330); note.grid(row=1, column=1, sticky="sw", pady=12)
    def start():
        st["stamp"] = max(os.path.getmtime(f) for f in files); ok, err = make(way.get()); note.config(text="" if ok else T("It does not build:\n", "Fehler beim Bauen:\n", "Не собралось:\n") + err)
        if ok:
            if st["sim"]: st["sim"].close()
            st["sim"] = Sim(way.get()); st["sim"].language(lang.n); change()
    def button(text, k, r, c):
        b = tk.Button(side, text=text, width=9, height=2, bg="#202830", fg="white", activebackground="#185ac8", activeforeground="white", font=("DejaVu Sans", 11, "bold")); b.grid(row=r, column=c, padx=4, pady=4); t = {"n": None}
        def down(_):
            if k < 3: st["sim"].key(k); t["n"] = root.after(500 if t["n"] is None else 90, lambda: down(0))      # UP and DOWN repeat
            else: t["n"] = root.after(700, lambda: (t.update(n="long"), st["sim"].key(k + 8)))
        def up(_):
            n, t["n"] = t["n"], None
            if n != "long" and n is not None: root.after_cancel(n); k > 2 and st["sim"].key(k)
        b.bind("<ButtonPress-1>", down); b.bind("<ButtonRelease-1>", up)
    for a in (("▲", 1, 0, 1), ("MENU", 4, 1, 0), ("OK", 3, 1, 1), ("TEST", 5, 1, 2), ("▼", 2, 2, 1)): button(*a)
    tk.Label(side, text=T("Long press = hold for 0.7 s", "Lang drücken = 0,7 s halten", "Долгое нажатие = держать 0,7 с"), bg="#c9a400").grid(row=3, column=0, columnspan=3); vals = {}
    kind = tk.IntVar(value=1); f = tk.Frame(side, bg="#c9a400"); f.grid(row=4, column=0, columnspan=3, pady=(16, 0))
    for n, t in ((1, T("square", "Rechteck", "меандр")), (2, T("sine", "Sinus", "синус")), (4, T("pulse each s", "Puls je s", "импульс раз в с")), (0, T("none", "nichts", "нет"))): tk.Radiobutton(f, text=t, variable=kind, value=n, bg="#c9a400", highlightthickness=0, command=lambda: change()).pack(side="left")
    def change(*_):
        if st["sim"]: st["sim"].signal(kind.get(), round(10 ** vals["hz"].get(), 1), round(10 ** vals["pp"].get()), vals["off"].get() * 100)
        names["hz"].config(text=f"{T('Frequency', 'Frequenz', 'Частота')} {10 ** vals['hz'].get():.0f} {T('Hz', 'Hz', 'Гц')}"); names["pp"].config(text=f"{T('Vpp', 'Uss', 'Размах')} {num(10 ** vals['pp'].get() / 1000, 2)} {T('V', 'V', 'В')}"); names["off"].config(text=f"{T('Direct voltage', 'Gleichspannung', 'Постоянная')} {num(vals['off'].get() / 10, 1)} {T('V', 'V', 'В')}")
    names = {}
    for r, (n, a, b, step, v) in enumerate((("hz", 0, 5.5, .01, 3), ("pp", 1, 4.6, .01, 3.52), ("off", -100, 100, 1, 0))):
        names[n] = tk.Label(side, bg="#c9a400", anchor="w"); names[n].grid(row=5 + 2 * r, column=0, columnspan=3, sticky="w"); vals[n] = tk.DoubleVar(value=v) if step < 1 else tk.IntVar(value=v)
        tk.Scale(side, from_=a, to=b, resolution=step, variable=vals[n], orient="horizontal", showvalue=False, length=320, bg="#c9a400", highlightthickness=0, command=change).grid(row=6 + 2 * r, column=0, columnspan=3)
    for n, t in enumerate(WAYS): tk.Radiobutton(side, text=t, variable=way, value=n + 1, bg="#c9a400", highlightthickness=0, command=start).grid(row=12 + n, column=0, columnspan=3, sticky="w", pady=(14 if not n else 0, 0))
    def save(): p = os.path.expanduser(f"~/tc2/mock-{time.strftime('%Y%m%d-%H%M%S')}.png"); os.makedirs(os.path.dirname(p), exist_ok=True); st["im"].save(p); note.config(text=p)
    tk.Button(side, text=T("Save the picture", "Bild speichern", "Сохранить картинку"), command=save).grid(row=16, column=0, columnspan=3, pady=14)
    def tick():
        try:
            if max(os.path.getmtime(f) for f in files) > st["stamp"]: start()
            if st["sim"]: st["im"] = st["sim"].screen().resize((960, 720), 0); lab.img = ImageTk.PhotoImage(st["im"]); lab.config(image=lab.img)
        except (OSError, pc.Lost) as e: note.config(text=T("The model stopped: ", "Das Modell steht: ", "Модель остановилась: ") + str(e)); st["sim"] = None
        root.after(60, tick)
    tick(); root.mainloop(); st["sim"] and st["sim"].close()

if __name__ == "__main__":
    a = sys.argv[1:]
    if a[:1] == ["--sheet"] and len(a) == 2:
        for w in range(1, len(WAYS) + 1): ok, err = make(w); ok or sys.exit(err); p = f"{a[1]}/way{w}.png"; sheet(w).save(p); print(p)
    elif not a: window()
    else: sys.exit(__doc__)
