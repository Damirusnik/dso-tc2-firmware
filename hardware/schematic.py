"""Write the KiCad schematic (dso-tc2.kicad_sch + one file per sheet) and its symbol library from board.py.

Lengths are in units of 2.54 mm (the schematic grid) unless a name ends in _mm. Y goes down.
Only what board.py knows is connected. Pins without a wire are pins nobody has traced yet.
"""
import json
import os
import uuid

import board as b

HERE = os.path.dirname(os.path.abspath(__file__))
PRJ, LIB = "dso-tc2", "dso-tc2"
U = 2.54
OF = {q: n for n in b.N for q in n["pins"]}
FREE = "TL084.1 TL084.2 TL084.3 CD4051.4".split()  # probed as unused
uid = lambda *a: str(uuid.uuid5(uuid.NAMESPACE_URL, "dso-tc2/" + "/".join(map(str, a))))
ROOT = uid("root")
q = lambda s: '"' + str(s).replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'
REF = lambda i: i if i[-1].isdigit() else i + "1"  # KiCad wants a number at the end of a reference
mm = lambda v: f"{round(v * U, 4):g}"
FONT = "(effects (font (size 1.27 1.27)))"


def eff(just="", hide=False, size=1.27, bold=False):
    return f'(effects (font (size {size} {size}){" (bold yes)" if bold else ""}){f" (justify {just})" if just else ""}{" (hide yes)" if hide else ""})'


# ---------- symbols ----------
class Sym:
    """name, pins {unit: [(number, name, x, y, angle)]}, body graphics {unit: text}; library Y goes up"""
    def __init__(self, name, ref, pins, gfx, names=True, numbers=True, power=False, h=(1, 1)):
        self.name, self.ref, self.pins, self.gfx, self.names, self.numbers, self.power, self.h = name, ref, pins, gfx, names, numbers, power, h

    def text(self, prefix=""):
        s = f'(symbol {q(prefix + self.name)}' + (" (power)" if self.power else "")
        s += ("" if self.numbers else " (pin_numbers (hide yes))") + f' (pin_names (offset 0.508){"" if self.names else " (hide yes)"})'
        s += " (exclude_from_sim no) (in_bom yes) (on_board yes)\n"
        for i, (k, v) in enumerate((("Reference", self.ref), ("Value", self.name), ("Footprint", ""), ("Datasheet", ""), ("Description", ""))):
            s += f"  (property {q(k)} {q(v)} (at 0 0 0) {eff(hide=i > 1 or self.power and i == 0)})\n"
        for un, g in self.gfx.items():
            s += f"  (symbol {q(f'{self.name}_{un}_1')}\n    {g}\n"
            for n, nm, x, y, a, ln in self.pins.get(un, ()):
                s += (f'    (pin {"power_out" if self.name == "PWR_FLAG" else "power_in" if self.power else "passive"} line (at {mm(x)} {mm(-y)} {a}) (length {mm(ln)}) '
                      f'(name {q(nm or "~")} {FONT}) (number {q(n)} {FONT}))\n')
            s += "  )\n"
        return s + "  (embedded_fonts no)\n)\n"

    def pin(self, n):
        return next((x, y, a) for ps in self.pins.values() for m, _, x, y, a, _l in ps if m == n)


STK = "(stroke (width 0.254) (type default))"
line = lambda *p, fill="none": f'(polyline (pts {" ".join(f"(xy {mm(x)} {mm(-y)})" for x, y in p)}) {STK} (fill (type {fill})))'
rect = lambda x0, y0, x1, y1, fill="none": f"(rectangle (start {mm(x0)} {mm(-y0)}) (end {mm(x1)} {mm(-y1)}) {STK} (fill (type {fill})))"
SYM = {}


def two(name, ref, h, v):
    """Two-lead part, _H = lead 1 on the left, _V = lead 1 at the top. Leads end 1.5 from the middle."""
    SYM[name + "_H"] = Sym(name + "_H", ref, {1: [("1", "", -1.5, 0, 0, .5), ("2", "", 1.5, 0, 180, .5)]}, {1: h}, False, False)
    if v:
        SYM[name + "_V"] = Sym(name + "_V", ref, {1: [("1", "", 0, -1.5, 270, .5), ("2", "", 0, 1.5, 90, .5)]}, {1: v}, False, False)


two("R", "R", rect(-1, -.4, 1, .4), rect(-.4, -1, .4, 1))
two("C", "C", line((-1, 0), (-.3, 0)) + line((1, 0), (.3, 0)) + line((-.3, -.8), (-.3, .8)) + line((.3, -.8), (.3, .8)),
    line((0, -1), (0, -.3)) + line((0, 1), (0, .3)) + line((-.8, -.3), (.8, -.3)) + line((-.8, .3), (.8, .3)))
two("L", "L", rect(-1, -.4, 1, .4, "outline"), None)
# the pad list has no polarity, so the diode symbol shows none either
two("D", "D", rect(-1, -.5, 1, .5) + line((-.4, -.4), (-.4, .4), (.4, 0), (-.4, -.4)) + line((.4, -.4), (.4, .4)), None)
two("Crystal", "Y", rect(-.3, -.8, .3, .8) + line((-1, 0), (-.6, 0)) + line((1, 0), (.6, 0)) + line((-.6, -.6), (-.6, .6)) + line((.6, -.6), (.6, .6)), None)
SYM["GND"] = Sym("GND", "#PWR", {1: [("1", "", 0, 0, 270, 0)]}, {1: line((0, 0), (0, .5), (-.5, .5), (0, 1), (.5, .5), (0, .5))}, False, False, True)
SYM["PWR_FLAG"] = Sym("PWR_FLAG", "#FLG", {1: [("1", "", 0, 0, 90, 0)]}, {1: line((0, 0), (0, -.5), (-.4, -.8), (0, -1.1), (.4, -.8), (0, -.5))}, False, False, True)
OPA = {1: "3 2 1", 2: "5 6 7", 3: "10 9 8", 4: "12 13 14"}
SYM["TL084"] = Sym("TL084", "U", {**{u: [(p, m, -3, -1, 0, 1), (n, w, -3, 1, 0, 1), (o, "", 3, 0, 180, 1)] for u, (p, n, o), m, w in
                                     ((u, v.split(), "+", "-") for u, v in OPA.items())},
                                  5: [("4", "V+", 0, -3, 270, 1.5), ("11", "V-", 0, 3, 90, 1.5)]},
                   {**{u: line((-2, -2), (-2, 2), (2, 0), (-2, -2), fill="background") for u in OPA}, 5: line((-.8, -1.5), (.8, -1.5)) + line((-.8, 1.5), (.8, 1.5))})


def box(name, ref, left, right, fn, hw=None):
    n = max(len(left), len(right))
    longest = lambda ps: max([len(fn[p]) for p in ps] or [0])
    hw = hw or max(2, round((longest(left) + longest(right)) * .27 + 1))
    SYM[name] = Sym(name, ref, {1: [(p, fn[p], -hw - 1, i, 0, 1) for i, p in enumerate(left) if p] + [(p, fn[p], hw + 1, i, 180, 1) for i, p in enumerate(right) if p]},
                    {1: rect(-hw, -1, hw, n, "background")}, h=(hw + 1, n))
    return name


SIDES = {"SW1": ("1 4", "2 3"), "CD4051": ("13 14 15 12 1 5 2 4", "3 16 7 8 6 11 10 9"), "J_SCOPE": ("", "1 G"), "RS2227": ("7 6 9 8 5", "3 4 2 10 1"),
         "K1": ("1 2 3 4", "8 7 6 5"), "U16": ("1 2 3 4", "8 7 6 5"), "U17": ("1 2 3 4", "8 7 6 5"), "U7": ("1 2 3", "6 5 4"),
         "ZIF": ("T1 T2 T3 T4 T5 T6 T7", "B1 B2 B3 B4 B5 B6 B7"), "CN1": (" ".join(map(str, range(1, 41))), ""), "SWD_CH32": ("", "GND SWCLK SWDIO"), "SWD_MM32": ("", "GND SWDIO SWCLK")}
S5 = ("2 1 3", "5 4")
SIDES.update(ME6211_1=("1 3 2", "5 4"), ME6211_2=("1 3 2", "5 4"), HX9193_1=("1 3 2", "5 4"), HX9193_2=("1 3 2", "5 4"), TPS60403=("2 5 3", "1 4"))


def symbol(p, vertical=False):
    i, kd, ns = p["id"], p["kind"], [x["n"] for x in p["pins"]]
    if i == "TL084":
        return "TL084"
    if len(ns) == 2 and kd in "RCLDY":
        return {"Y": "Crystal"}.get(kd, kd) + ("_V" if vertical else "_H")
    fn = {x["n"]: (x["f"] if x["f"] != x["n"] else "") for x in p["pins"]}
    words = not all(m.isdigit() for m in ns)  # pads with names instead of numbers
    if words:
        fn = {m: fn[m] if i.startswith("J_") else m for m in ns}
    if i in SIDES:
        l, r = (x.split() for x in SIDES[i])
    else:
        h = (len(ns) + 1) // 2
        l, r = ns[:h], ns[h:][::-1]
    assert sorted(l + r) == sorted(ns), i
    name = {"S": "Button", "Q": "Transistor_SOT23", "B": "Buzzer"}.get(kd, i)
    if kd == "S":
        name += f"_{len(ns)}pad"
    if kd == "Q" and any(fn.values()):
        name += "_BEC"
    if name not in SYM:
        box(name, {"K": "K", "J": "J", "S": "SW"}.get(kd, kd), l, r, fn)
        SYM[name].numbers = not words
    return name


# ---------- sheets ----------
class Sheet:
    def __init__(self, file, title, paper):
        self.file, self.title, self.paper, self.items, self.used, self.ends = file, title, paper, [], set(), {}
        self.id = uid("sheet", file)

    def add(self, s):
        self.items.append(s)

    def place(self, ref, x, y, vertical=False, unit=1, nets=True):
        """Put a part. nets=True: every pin with a known net gets a label right at the pin."""
        p = b.P[ref]
        sy = SYM[symbol(p, vertical)]
        self.used.add(sy.name)
        PLACED.setdefault(ref, f"/{self.id}/{uid('sym', ref)}")
        hw, n = sy.h
        dy = {True: (-1.6, n + .7), False: (-1.1, 1.1)}[sy.name not in ("TL084",) and not sy.name.endswith(("_H", "_V"))]
        rx, ry, vx, vy, j = x, y + dy[0], x, y + dy[1], ""
        if sy.name.endswith("_V"):
            rx, ry, vx, vy, j = x + 1, y - .5, x + 1, y + .5, "left"
        if sy.name == "TL084":
            rx, ry, vx, vy, j = x + .3, y - 2, x + .3, y + 2, "left"
        empty = p["group"] == "empty"
        s = (f'(symbol (lib_id {q(LIB + ":" + sy.name)}) (at {mm(x)} {mm(y)} 0) (unit {unit}) (exclude_from_sim no) (in_bom {"no" if empty else "yes"}) (on_board yes) '
             f'(dnp {"yes" if empty else "no"}) (uuid {q(uid("sym", ref, *([unit] if unit > 1 else [])))})\n'
             f'  (property "Reference" {q(REF(ref))} (at {mm(rx)} {mm(ry)} 0) {eff(j)})\n  (property "Value" {q(p["val"] or p["kind"])} (at {mm(vx)} {mm(vy)} 0) {eff(j, size=1)})\n'
             f'  (property "Footprint" {q(b.FPID[ref])} (at {mm(x)} {mm(y)} 0) {eff(hide=True)})\n  (property "Datasheet" "" (at {mm(x)} {mm(y)} 0) {eff(hide=True)})\n'
             f'  (property "Description" {q(p["note"])} (at {mm(x)} {mm(y)} 0) {eff(hide=True)})\n')
        for m, *_ in [z for ps in sy.pins.values() for z in ps]:
            s += f'  (pin {q(m)} (uuid {q(uid("pin", ref, m, unit))}))\n'
        s += f'  (instances (project {q(PRJ)} (path {q(f"/{ROOT}/{self.id}")} (reference {q(REF(ref))}) (unit {unit})))))\n'
        self.add(s)
        for m, _, px, py, a, _l in sy.pins[unit]:
            i, at = f"{ref}.{m}", (x + px, y + py)
            self.ends[i] = at
            if i in FREE:
                self.add(f"(no_connect (at {mm(at[0])} {mm(at[1])}) (uuid {q(uid('nc', i))}))\n")
            elif nets and i in OF:
                self.label(OF[i]["name"], *at, {0: 180, 180: 0, 270: 90, 90: 270}[a], i)
        return hw, n

    def label(self, name, x, y, ang, key=""):
        self.add(f'(global_label {q(name)} (shape passive) (at {mm(x)} {mm(y)} {ang}) (effects (font (size 1.27 1.27)) (justify {"right" if ang in (180, 270) else "left"})) '
                 f'(uuid {q(uid("label", self.file, name, key, x, y))}))\n')

    def wire(self, *pts):
        for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
            self.add(f"(wire (pts (xy {mm(x0)} {mm(y0)}) (xy {mm(x1)} {mm(y1)})) (stroke (width 0) (type default)) (uuid {q(uid('wire', self.file, x0, y0, x1, y1))}))\n")

    def dot(self, x, y):
        self.add(f"(junction (at {mm(x)} {mm(y)}) (diameter 0) (color 0 0 0 0) (uuid {q(uid('dot', self.file, x, y))}))\n")

    def dash(self, *pts):
        self.add(f'(polyline (pts {" ".join(f"(xy {mm(x)} {mm(y)})" for x, y in pts)}) (stroke (width 0.2) (type dash)) (fill (type none)) (uuid {q(uid("dash", self.file, pts))}))\n')

    def text(self, t, x, y, size=1.5, bold=False):
        self.add(f'(text {q(t)} (exclude_from_sim no) (at {mm(x)} {mm(y)} 0) {eff("left top", size=size, bold=bold)} (uuid {q(uid("text", self.file, x, y))}))\n')

    def gnd(self, x, y, name="GND"):
        self.used.add(name)
        n = uid(name.lower(), self.file, x, y)
        PWR.append(n)
        r = f"{SYM[name].ref}{len(PWR):03d}"
        self.add(f'(symbol (lib_id {q(LIB + ":" + name)}) (at {mm(x)} {mm(y)} 0) (unit 1) (exclude_from_sim no) (in_bom yes) (on_board yes) (dnp no) (uuid {q(n)})\n'
                 f'  (property "Reference" {q(r)} (at {mm(x)} {mm(y)} 0) {eff(hide=True)})\n  (property "Value" {q(name)} (at {mm(x)} {mm(y + (1.6 if name == "GND" else -1.6))} 0) {eff()})\n'
                 f'  (property "Footprint" "" (at {mm(x)} {mm(y)} 0) {eff(hide=True)})\n  (property "Datasheet" "" (at {mm(x)} {mm(y)} 0) {eff(hide=True)})\n'
                 f'  (pin "1" (uuid {q(uid(name.lower() + "pin", self.file, x, y))}))\n  (instances (project {q(PRJ)} (path {q(f"/{ROOT}/{self.id}")} (reference {q(r)}) (unit 1)))))\n')

    def grid(self, refs, x0, y0, x1, lab=8):
        """Parts in rows, each as wide as its labels need."""
        x, y, low = x0, y0, 0
        for ref in refs:
            p = b.P[ref]
            sy = SYM[symbol(p)]
            hw, n = sy.h if sy.names else (1.5, 1)
            wl, wr = (max([len(OF[f"{ref}.{m}"]["name"]) * .5 + 1.5 for m, _, px, *_ in sy.pins[1] if f"{ref}.{m}" in OF and (px < 0) == left] or [1]) for left in (True, False))
            w = max(hw + wl + hw + wr, .45 * max(len(p["val"]), len(ref)) + 1)
            if x + w > x1:
                x, y, low = x0, y + low + 4, 0
            self.place(ref, round(x + (w - 2 * hw - wl - wr) / 2 + wl + hw), y)
            x += round(w + 1.5)
            low = max(low, n)
        return y + low + 4

    def dump(self, page):
        s = f'(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid {q(self.id)}) (paper {q(self.paper)})\n'
        s += f'(title_block (title {q("FNIRSI DSO-TC2: " + self.title)}) (date "2026-12-31") (comment 1 "Reverse engineered from one unit, unofficial. Generated by schematic.py from board.py"))\n'
        s += "(lib_symbols\n" + "".join(SYM[n].text(LIB + ":") for n in sorted(self.used)) + ")\n" + "".join(self.items) + "(embedded_fonts no)\n)\n"
        return s


def build(fpid):
    """fpid: part id -> footprint name. Returns part id -> path of its symbol for the board."""
    global PLACED, PWR
    PLACED, PWR, b.FPID = {}, [], fpid
    for p in b.P.values():
        symbol(p)
    S = [Sheet("scope-input", "scope input", "A3"), Sheet("scope-mcu", "scope MCU and display", "A3"), Sheet("tester-mcu", "tester MCU", "A3"),
         Sheet("usb-link", "USB switch and display link", "A4"), Sheet("power", "power", "A4"), Sheet("sockets", "test sockets and other jacks", "A4"),
         Sheet("untraced", "parts not traced yet", "A3")]
    a, mcu, tst, usb, pwr, soc, rest = S

    # scope input, drawn with wires
    a.text("Scope signal path (probed 2026-12-30)", 6, 8, 3, True)
    a.text("Dashed: resistance measured between two points, the parts in between were not probed one by one.", 6, 11)
    a.place("J_SCOPE", 10, 30, nets=False)
    x = a.ends["J_SCOPE.1"][0]
    a.gnd(x, 32); a.wire((x, 31), (x, 32))
    a.place("C201", 24, 30, nets=False)
    a.place("SW1", 24, 36, nets=False)
    l, r = a.ends["SW1.1"][0], a.ends["SW1.2"][0]
    a.wire((x, 30), (l, 30), (22.5, 30)); a.wire((l, 30), (l, 36)); a.dot(l, 30); a.wire((25.5, 30), (r, 30), (33, 30)); a.wire((r, 30), (r, 36)); a.dot(r, 30)
    a.label("ACDC_LED", r, 37, 0)
    a.label("SCOPE_AC", 16, 30, 90); a.label("SCOPE_DC", 31, 30, 90)
    a.dash((33, 30), (42, 30)); a.text("508 kΩ\n(R5 or R10)", 35, 26.5); a.dash((33, 30), (33, 39)); a.text("1 MΩ to GND:\n÷50 divider, below", 33.5, 38)
    a.wire((42, 30), (44, 30)); a.label("SCOPE_IN", 43, 30, 90)
    a.place("TL084", 47, 31, unit=2, nets=False)
    a.wire((44, 32), (43, 32), (43, 35), (51, 35), (51, 31)); a.wire((50, 31), (51, 31)); a.dot(51, 31)
    a.place("CD4051", 74, 31, nets=False)
    lx, rx = a.ends["CD4051.13"][0], a.ends["CD4051.3"][0]
    a.wire((51, 31), (lx, 31)); a.label("SCOPE_BUF", 54, 31, 90)
    for i in b.P["CD4051"]["pins"]:
        k = "CD4051." + i["n"]
        if i["n"] not in ("13", "3") and k in OF:
            ex, ey = a.ends[k]
            a.label(OF[k]["name"], ex, ey, 180 if ex == lx else 0, k)
    a.dash((56, 31), (56, 41)); a.text("Range ladder, resistance to GND:\nY0 598 Ω  (1)\nY1 299 Ω  (1/2)\nY2 150 Ω  (1/4)\nY3 120 Ω  (1/5)\nY4 60 Ω  (1/10)\nY5 30 Ω  (1/20)", 52, 41.5)
    d = rx + 6
    a.wire((rx, 31), (d + 6, 31)); a.label("SCOPE_MUX", rx + 5, 31, 90)
    a.place("TL084", d + 9, 32, unit=3, nets=False)
    a.wire((d + 6, 33), (d + 5, 33), (d + 5, 38), (d + 5, 40)); a.wire((d + 5, 38), (d + 7.5, 38)); a.dot(d + 5, 38)
    a.place("R16", d + 9, 38, nets=False); a.wire((d + 10.5, 38), (d + 14, 38), (d + 14, 32)); a.wire((d + 12, 32), (d + 14, 32), (d + 17.5, 32)); a.dot(d + 14, 32)
    a.place("R21", d + 5, 41.5, True, nets=False); a.gnd(d + 5, 43); a.label("SCOPE_FB", d + 5, 36, 180)
    a.label("SCOPE_OUT", d + 16, 32, 90)
    a.place("R7", d + 19, 32, nets=False); a.wire((d + 20.5, 32), (d + 24, 32), (d + 28, 32)); a.wire((d + 24, 32), (d + 24, 33.5)); a.dot(d + 24, 32)
    a.place("C202", d + 24, 35, True, nets=False); a.gnd(d + 24, 36.5); a.label("SCOPE_ADC", d + 28, 32, 0)
    a.text("Gain 6.8", d + 7, 27.5); a.text("Follower", 45.5, 26.5); a.text("to PA0 and PA1\nof the CH32", d + 28, 33.5)
    a.text("Rest of the TL084", 6, 54, 2, True)
    a.place("TL084", 16, 64, unit=5); a.place("TL084", 34, 64, unit=1); a.place("TL084", 54, 64, unit=4)
    a.text("unused", 32, 68); a.text("purpose unknown", 50, 68)
    a.text("Relay, AC/DC switch drive and neighbours (only labelled pins are known)", 68, 54, 2, True)
    a.grid(["K1", "Q201", "Q202", "R203", "R5", "R10", "R13", "R24", "R15"], 70, 62, 152)

    a.text("÷50 divider and its compensation (used from 0.5 V/div up, probed 2026-12-30)", 6, 82, 2, True)
    a.place("C5", 40, 92, True, nets=False); a.wire((40, 90.5), (40, 89)); a.label("SCOPE_DC", 40, 89, 90)
    a.place("CT1", 34.5, 96, nets=False); a.wire((36, 96), (40, 96), (40, 93.5)); a.label("CT1_C5", 38, 96, 270)
    a.place("C9", 22.5, 96, nets=False); a.wire((24, 96), (28, 96), (33, 96)); a.label("CT1_C9", 31, 96, 90)
    a.wire((21, 96), (18, 96), (18, 97)); a.gnd(18, 97)
    a.wire((26, 106), (31, 106)); a.label("DIV50", 31, 106, 0)
    a.dash((28, 96), (28, 106)); a.text("MISSING on our unit:\nopen between C9.2 and K1.8.\nA jumper here fixed it.", 28.7, 100.8)
    a.dash((26, 106), (18, 106), (18, 98)); a.text("19.95 kΩ to GND", 18.5, 106.5)
    a.text("DIV50 = relay pin K1.8.\nAbout 980 kΩ to SCOPE_DC.", 37, 105)
    a.text("In-circuit readings: C5 141 pF, C9 585 pF, C8 602 pF.\nBalance: 980 kΩ x (CT1 in series with C5) = 20 kΩ x C9,\nso CT1 should sit near 13 pF.", 56, 98)
    a.place("C8", 66, 92); a.text("lead 2: 508 kΩ to SCOPE_DC,\nprobably SCOPE_IN", 69, 91)

    mcu.place("CH32", 60, 16); mcu.place("SWD_CH32", 14, 20); mcu.place("CN1", 110, 16)
    mcu.grid(["Y1", "C30", "C31", "L2"], 40, 66, 110)
    mcu.text("Pins of the display connector CN1 are not matched to the LCD nets yet.", 92, 60)
    tst.place("MM32", 80, 16); tst.place("SWD_MM32", 14, 20)
    tst.grid(["Y2", "C43", "IR1", "BZ1", "K2", "K4", "K5", "K6", "K7", "K_A", "K_B"], 8, 64, 155)
    usb.grid(["RS2227", "USB"], 12, 20, 110); usb.grid(["U16", "U17"], 12, 40, 110)
    y = pwr.grid(["HX9193_1", "ME6211_2", "ME6211_1", "TPS60403", "HX9193_2"], 10, 14, 110)
    pwr.text("HX9193_1 feeds the CH32, ME6211_2 the MM32, ME6211_1 the TL084 (+), TPS60403 the TL084 (−). HX9193_2: load unknown.", 10, y - 1)
    y = pwr.grid(["TP5400", "MT3608_1", "MT3608_2", "J_BAT", "BAT"], 10, y + 4, 110)
    pwr.gnd(14, y + 4); pwr.gnd(14, y + 4, "PWR_FLAG")
    soc.grid(["ZIF", "U7", "J_GEN", "J_VOLT"], 12, 18, 110)
    left = [i for i in b.P if i not in PLACED]
    rest.text("These parts sit on the board, but their connections are not known. Labels: a trace seen on the photos ends there.", 8, 6, 2)
    rest.grid(left, 8, 14, 156)
    assert set(PLACED) == set(b.P), set(b.P) - set(PLACED)

    root = f'(kicad_sch (version 20250114) (generator "eeschema") (generator_version "9.0") (uuid {q(ROOT)}) (paper "A4")\n'
    root += '(title_block (title "FNIRSI DSO-TC2") (date "2026-12-31") (comment 1 "Reverse engineered from one unit, unofficial. Generated by schematic.py from board.py"))\n(lib_symbols)\n'
    note = ("FNIRSI DSO-TC2, reverse engineered\n\nConnected here: what was probed with a multimeter, seen on the photos or taken from the nor24o map.\n"
            "An open pin means: not traced yet. It does not mean: not connected.\nThe status of every net is in index.html and in board.py.")
    root += f'(text {q(note)} (exclude_from_sim no) (at 20 20 0) {eff("left top", size=2)} (uuid {q(uid("rootnote"))}))\n'
    for n, sh in enumerate(S):
        sx, sy = 20 + n % 3 * 85, 75 + n // 3 * 40
        root += (f'(sheet (at {sx} {sy}) (size 65 20) (exclude_from_sim no) (in_bom yes) (on_board yes) (dnp no) (stroke (width 0.1524) (type solid)) (fill (color 0 0 0 0)) (uuid {q(sh.id)})\n'
                 f'  (property "Sheetname" {q(sh.title)} (at {sx} {sy - 1} 0) {eff("left bottom")})\n  (property "Sheetfile" {q(sh.file + ".kicad_sch")} (at {sx} {sy + 21} 0) {eff("left top")})\n'
                 f'  (instances (project {q(PRJ)} (path {q("/" + ROOT)} (page "{n + 2}")))))\n')
        with open(os.path.join(HERE, sh.file + ".kicad_sch"), "w", encoding="utf-8") as f:
            f.write(sh.dump(n + 2))
    root += '(sheet_instances (path "/" (page "1")))\n(embedded_fonts no)\n)\n'
    w = lambda f, t: open(os.path.join(HERE, f), "w", encoding="utf-8").write(t)
    w(PRJ + ".kicad_sch", root)
    w(PRJ + ".kicad_sym", '(kicad_symbol_lib (version 20241209) (generator "kicad_symbol_editor") (generator_version "9.0")\n' + "".join(SYM[n].text() for n in sorted(SYM)) + ")\n")
    w("sym-lib-table", f'(sym_lib_table\n  (version 7)\n  (lib (name "{LIB}")(type "KiCad")(uri "${{KIPRJMOD}}/{PRJ}.kicad_sym")(options "")(descr "Symbols of the DSO-TC2 board"))\n)\n')
    f = os.path.join(HERE, PRJ + ".kicad_pro")
    d = json.load(open(f, encoding="utf-8"))
    d["sheets"] = [[ROOT, "Root"]] + [[sh.id, sh.title] for sh in S]
    d.setdefault("erc", {}).setdefault("rule_severities", {}).update(pin_not_connected="warning")
    json.dump(d, open(f, "w", encoding="utf-8"), indent=2)
    return PLACED
