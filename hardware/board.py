"""DSO-TC2 board data: parts, pins, nets, traces, measurements.

Single source for index.html and the KiCad files (see build.py).
Coordinates are pixels of the merged front photo (connectors up), 54.0 px = 1 mm.
Back-side parts use the same coordinates (as if seen through the board).

Net/pin status: ok = measured on our unit, photo = trace seen in photos,
doc = nor24o map or standard pinout, guess = our inference, None = unknown.
"""
PX_MM = 54.0
P = {}  # id -> part


def part(id, kind, x, y, pins, val="", note="", side="F", own=False, box=None, group=""):
    assert id not in P, id
    P[id] = dict(id=id, kind=kind, x=x, y=y, val=val, note=note, side=side, own=own, box=box,
                 group=group, pins=[dict(n=str(n), x=round(px, 1), y=round(py, 1), w=w, h=h, f=f)
                                    for n, px, py, w, h, f in pins])


def two(id, x, y, o, val="", note="", own=False, size="0603", side="F", dnp=False, d=None):
    """Two-pad part. Pin 1 = left/top, pin 2 = right/bottom (our convention)."""
    d = d or {"0603": 47, "0805": 55, "1206": 95}[size]
    a, b = {"0603": (44, 50), "0805": (46, 72), "1206": (55, 95)}[size]
    k = "R" if id[0] == "R" else "C" if id[0] == "C" else id[0]
    if o == "v":
        pins = [(1, x, y - d, b, a, "top lead"), (2, x, y + d, b, a, "bottom lead")]
        box = (b + 14, 2 * d + a + 14)
    else:
        pins = [(1, x - d, y, a, b, "left lead"), (2, x + d, y, a, b, "right lead")]
        box = (2 * d + a + 14, b + 14)
    if dnp:
        note = (note + " " if note else "") + "Empty footprint, no part fitted."
    if side == "B":  # "left/right" would be mirrored for the viewer
        pins = [p[:5] + ("",) for p in pins]
    part(id, k, x, y, pins, val, note, side, own, box, "empty" if dnp else "")


def sot(id, cx, cy, pts, val="", note="", own=False, box=(170, 90), names=None, kind="Q", w=42, h=56, side="F"):
    names = names or {}
    part(id, kind, cx, cy, [(n, x, y, w, h, names.get(n, "")) for n, x, y in pts], val, note, side, own, box)


# ---------- microcontrollers ----------
F103_64 = """VBAT PC13 PC14 PC15 OSC_IN OSC_OUT NRST PC0 PC1 PC2 PC3 VSSA VDDA PA0 PA1 PA2 PA3 VSS VDD PA4 PA5
PA6 PA7 PC4 PC5 PB0 PB1 PB2 PB10 PB11 VSS VDD PB12 PB13 PB14 PB15 PC6 PC7 PC8 PC9 PA8 PA9 PA10 PA11 PA12
PA13 VSS VDD PA14 PA15 PC10 PC11 PC12 PD2 PB3 PB4 PB5 PB6 PB7 BOOT0 PB8 PB9 VSS VDD""".split()
F103_48 = """VBAT PC13 PC14 PC15 OSC_IN OSC_OUT NRST VSSA VDDA PA0 PA1 PA2 PA3 PA4 PA5 PA6 PA7 PB0 PB1 PB2 PB10
PB11 VSS VDD PB12 PB13 PB14 PB15 PA8 PA9 PA10 PA11 PA12 PA13 VSS VDD PA14 PA15 PB3 PB4 PB5 PB6 PB7 BOOT0
PB8 PB9 VSS VDD""".split()
pins = []
for i in range(16):
    pins.append((1 + i, 2089 + 27.1 * i, 3340, 15, 76, F103_64[i]))
    pins.append((17 + i, 2617, 3213 - 27.2 * i, 76, 15, F103_64[16 + i]))
    pins.append((33 + i, 2496 - 27.1 * i, 2688, 15, 76, F103_64[32 + i]))
    pins.append((49 + i, 1978, 2811 + 27.1 * i, 76, 15, F103_64[48 + i]))
part("MM32", "U", 2297, 3010, sorted(pins), "MM32F103RET6", "Component tester, buttons, power, scope range control. "
     "Pin 1 dot is at the bottom left.", box=(540, 530))
pins = []
for i in range(12):
    pins.append((1 + i, 2030, 1732 + 26.9 * i, 70, 15, F103_48[i]))
    pins.append((13 + i, 2122 + 27 * i, 2122, 15, 70, F103_48[12 + i]))
    pins.append((25 + i, 2520, 2021 - 26.8 * i, 70, 15, F103_48[24 + i]))
    pins.append((37 + i, 2419 - 27 * i, 1635, 15, 70, F103_48[36 + i]))
part("CH32", "U", 2272, 1870, sorted(pins), "CH32F103C8T6", "Oscilloscope and display. Pin 1 dot is at the top left.",
     box=(370, 360))

# ---------- other ICs ----------
TL = "OUT1 IN1- IN1+ V+ IN2+ IN2- OUT2 OUT3 IN3- IN3+ V- IN4+ IN4- OUT4".split()
part("TL084", "U", 1050, 1707, [(i + 1, 895, 1503 + 68.2 * i, 60, 34, TL[i]) for i in range(7)] +
     [(14 - i, 1195, 1503 + 68.2 * i, 60, 34, TL[13 - i]) for i in range(7)], "TL084C",
     "Scope input amplifiers. Amp 2 (pins 5-7) is the follower before the range ladder, amp 3 (8-10) is the last stage, gain 6.8. Amp 1 (1-3) is unused. Amp 4 (12-14) does not seem to be in the signal path, its job is unknown. Probed 2026-12-30.", box=(170, 440))
CD = "Y4 Y6 COM Y7 Y5 INH VEE VSS C B A Y3 Y0 Y1 Y2 VDD".split()
part("CD4051", "U", 1045, 2262, [(8 - i, 1205, 2024 + 68.2 * i, 60, 34, CD[7 - i]) for i in range(8)] +
     [(9 + i, 890, 2024 + 68.2 * i, 60, 34, CD[8 + i]) for i in range(8)], "CD4051B",
     "8-input multiplexer, selects the range: address C = PD2, B = PB3, A = PB4 (probed 2026-12-30). Pin 1 dot is at the bottom right.", box=(175, 510))
RS = "V+ S D+ D- GND HSD1- HSD1+ HSD2- HSD2+ OE".split()
part("RS2227", "U", 2380, 2410, [(i + 1, 2321 + 27 * i, 2555, 15, 56, RS[i]) for i in range(5)] +
     [(10 - i, 2321 + 27 * i, 2268, 15, 56, RS[9 - i]) for i in range(5)], "RS2227XN",
     "USB switch between MM32 and CH32. Pin 1 dot is at the bottom left. 6 and 8 are D−, 7 and 9 are D+, "
     "confirmed by probing 2026-12-30.", box=(160, 160))
part("U16", "U", 833, 3525, [(i + 1, 779 + 36 * i, 3622, 22, 40, f"MM32 side, {i+1} from left") for i in range(4)] +
     [(8 - i, 779 + 36 * i, 3428, 22, 40, f"CH32 side, {i+1} from left") for i in range(4)], "RS0102",
     "Level shifter: bottom row is the MM32 side, top row is the CH32 side. The wires in the photo belong to a logic analyzer.", box=(145, 90))
part("U17", "U", 1531, 3525, [(i + 1, 1478 + 35 * i, 3622, 22, 40, f"MM32 side, {i+1} from left") for i in range(4)] +
     [(8 - i, 1478 + 35 * i, 3428, 22, 40, f"CH32 side, {i+1} from left") for i in range(4)], "RS0102",
     "Level shifter: bottom row is the MM32 side, top row is the CH32 side. The wires in the photo belong to a logic analyzer.", box=(145, 90))
sot("U7", 3027, 3940, [(1, 2974, 4028), (2, 3027, 4028), (3, 3080, 4028), (4, 3080, 3850), (5, 3027, 3850), (6, 2974, 3850)],
    "PSRV05-4", "ESD protection of the test sockets: pin 1 = socket 2, pin 3 = socket 3, pin 6 = socket 1 (probed 2026-12-30). Pin 4 does not go to the sockets.", kind="U",
    names={1: "IO1", 2: "GND", 3: "IO2", 4: "IO3", 5: "VCC", 6: "IO4"})
part("TP5400", "U", 1580, 4482, [(i + 1, 1476 + 68 * i, 4640, 36, 62, "") for i in range(4)] +
     [(8 - i, 1480 + 68 * i, 4325, 36, 62, "") for i in range(4)], "TP5400",
     "Battery charger and 5 V boost. Pinout not checked.", box=(260, 190))
S5 = {1: "VIN", 2: "GND", 3: "EN", 4: "NC", 5: "VOUT"}
sot("ME6211_1", 2020, 4180, [(1, 1970, 4275), (2, 2020, 4275), (3, 2070, 4275), (4, 2070, 4095), (5, 1975, 4095)],
    "ME6211C50?", "5 V regulator of the TL084 only (4.99 V, probed). Marking from the nor24o map, typical pinout.", kind="U", names=S5, own=True)
sot("ME6211_2", 2218, 4180, [(1, 2170, 4275), (2, 2218, 4275), (3, 2270, 4275), (4, 2268, 4095), (5, 2170, 4095)],
    "ME6211C50?", "5 V regulator of the MM32 (5.015 V, probed). Marking from the nor24o map, typical pinout.", kind="U", names=S5, own=True)
sot("TPS60403", 490, 2430, [(1, 410, 2385), (2, 410, 2440), (3, 410, 2498), (4, 572, 2495), (5, 572, 2388)], "TPS60403?",
    "Makes the negative supply of the TL084 (2.5 Ω to TL084 pin 11, −4.77 V). Typical pinout.", kind="U", own=True, box=(100, 170), w=56, h=38,
    names={1: "OUT (negative)", 2: "IN", 3: "C-", 4: "GND", 5: "C+"})
sot("HX9193_1", 490, 2718, [(1, 410, 2660), (2, 410, 2715), (3, 410, 2770), (4, 572, 2768), (5, 572, 2665)], "HX9193-33?",
    "3.3 V regulator of the CH32 (3.304 V, probed). Pin 1 dot not visible, typical pinout.", kind="U", own=True, box=(100, 170), w=56, h=38, names=S5)
sot("HX9193_2", 3812, 4540, [(1, 3720, 4490), (2, 3720, 4545), (3, 3720, 4598), (4, 3895, 4598), (5, 3895, 4495)], "?",
    "5-pin IC at the right edge, maybe a second HX9193-33. It does not supply the CH32 (280 kΩ), its load is unknown.", kind="U", own=True, box=(100, 165), w=56, h=36, names=S5)
MT = {1: "SW", 2: "GND", 3: "FB", 4: "EN", 5: "IN", 6: "NC"}
sot("MT3608_1", 2543, 4745, [(1, 2592, 4655), (2, 2540, 4655), (3, 2490, 4655), (4, 2490, 4832), (5, 2540, 4832), (6, 2592, 4832)],
    "MT3608", "Boost converter. 91 kΩ and 10 kΩ next to it would set about 6 V (reference 0.6 V), so the other one probably makes the 28 V. Not probed.", kind="U", names=MT, own=True)
sot("MT3608_2", 3183, 4722, [(1, 3235, 4642), (2, 3183, 4642), (3, 3133, 4642), (4, 3133, 4805), (5, 3183, 4805), (6, 3235, 4805)],
    "MT3608", "Boost converter. Probably makes 28 V for the Zener test, see the other one. Not probed.", kind="U", names=MT, own=True)
part("K1", "K", 560, 1430, [(8, 790, 1273, 50, 50, ""), (7, 790, 1392, 50, 50, ""), (6, 790, 1508, 50, 50, ""),
     (5, 790, 1682, 50, 50, "coil?"), (1, 375, 1273, 50, 50, ""), (2, 375, 1392, 50, 50, ""), (3, 375, 1508, 50, 50, ""),
     (4, 375, 1682, 50, 50, "coil?")], "HFD4/5-S", "Input attenuator relay, marked J1 on the board. The left row is almost hidden under "
     "the body. At rest the follower input sits on the direct path (pins 6 and 7), energized probably on pin 8, the ÷50 tap. Pin numbering is ours.", box=(350, 560), own=True)
part("SW1", "U", 1268, 830, [(1, 1110, 770, 70, 50, ""), (2, 1110, 902, 70, 50, ""), (3, 1435, 902, 70, 50, ""),
     (4, 1435, 782, 70, 50, "")], "AC/DC switch", "Four pins, marking unreadable, probably an opto-relay. The two left pins sit across the big "
     "input capacitor C201 (probed). Pin numbering is ours.", box=(210, 190), own=True)
part("CN1", "J", 3200, 1890, [(i + 1, 3065, 1367 + 27 * i, 70, 15, "") for i in range(40)], "display FPC",
     "40 contacts, 0.5 mm pitch. Contact 1 dot is at the top.", box=(300, 1380))

# ---------- crystals, connectors, pads ----------
part("Y1", "Y", 1660, 1740, [(1, 1660, 1515, 50, 50, "crystal"), (2, 1660, 1961, 50, 38, "crystal")], "8 MHz", "CH32 crystal.", box=(230, 420), own=True)
part("Y2", "Y", 2218, 3550, [(1, 2005, 3550, 60, 60, "crystal"), (2, 2440, 3550, 60, 60, "crystal")], "8 MHz", "MM32 crystal.", box=(390, 230), own=True)
part("SWD_CH32", "J", 2650, 1435, [("GND", 2650, 1250, 80, 80, "ground"), ("SWCLK", 2645, 1437, 80, 80, ""), ("SWDIO", 2645, 1628, 80, 80, "")],
     "CH32 debug", "This GND is a handy point for the black probe.", box=(110, 480))
part("SWD_MM32", "J", 1770, 2445, [("GND", 1775, 2290, 80, 80, "ground"), ("SWDIO", 1765, 2440, 80, 80, ""), ("SWCLK", 1765, 2610, 80, 80, "")],
     "MM32 debug", "This GND is a handy point for the black probe.", box=(110, 420))
part("BAT", "J", 405, 4020, [("1", 405, 3947, 110, 110, "upper"), ("2", 405, 4097, 110, 110, "lower")], "battery pads",
     "Marked BAT+ and BAT-, check which is which with a multimeter.", box=(150, 300), side="T")
part("J_BAT", "J", 640, 4460, [("1", 576, 4745, 50, 150, "left"), ("2", 709, 4745, 50, 150, "right")], "battery connector", "", box=(560, 500), own=True)
ZX = (3395, 3250, 3113, 2978, 2838, 2703, 2560)
part("ZIF", "J", 2978, 3927, [(f"T{i+1}", x, 3718, 80, 80, f"socket {g}") for i, (x, g) in enumerate(zip(ZX, "1231232"))] +
     [(f"B{i+1}", x, 4135, 80, 80, "") for i, x in enumerate(ZX)], "test sockets",
     "The top row is labelled on the back: 1 2 3 1 2 3 2 (left to right, socket side). The labels of the bottom row are hidden.",
     side="T", box=(960, 560), own=True)
for id, cx, t in (("J_SCOPE", 1290, "scope input"), ("J_GEN", 2095, "generator?"), ("J_VOLT", 2885, "voltmeter?")):
    c = {1290: 1330, 2095: 2118, 2885: 2903}[cx]
    part(id, "J", cx, 420, [("1", c, 462, 60, 60, "center"), ("G", c + 140, 610, 80, 80, "ground")], t,
         "The center contact is the middle one of five solder joints on the back." + ("" if id == "J_SCOPE" else " Purpose from the nor24o map."), side="T", box=(330, 330), own=True)
part("IR1", "U", 455, 2110, [(1, 325, 2110, 80, 80, ""), (2, 455, 2110, 80, 80, ""), (3, 590, 2110, 90, 90, "output?")], "IR receiver",
     "Sits on the back, leads visible from both sides. Marked OGQ1 on the board.", side="T", box=(360, 110), own=True)
part("CT1", "C", 529, 956, [(1, 395, 970, 80, 80, ""), (2, 735, 970, 80, 80, "")], "trimmer", "Trimmer capacitor on the back. Meant to compensate the ÷50 divider: C5 → CT1 → C9. On our unit the node CT1.1 / C9.2 is not connected to the divider tap K1.8, so turning it did nothing. With a jumper C9.2 – K1.8 it works (tested 2026-12-31).",
     side="B", box=(330, 330))
part("LED1", "D", 446, 1315, [(1, 405, 1212, 40, 50, ""), (2, 487, 1212, 40, 50, ""), (3, 487, 1425, 40, 50, ""), (4, 405, 1425, 40, 50, "")],
     "LED", "", side="B", box=(170, 200))
part("USB", "J", 2090, 5230, [("SH1", 1860, 5195, 60, 130, "shell, ground"), ("SH2", 2345, 5195, 60, 130, "shell, ground")], "USB-C",
     "Sits on the back. The row of small contacts is not in the map.", side="T", box=(560, 560), own=True)
for id, x, y, dy in (("K7", 1231, 3850, 262), ("K6", 790, 4235, 257), ("K5", 1225, 4632, 262), ("K4", 1659, 4230, 262), ("K_A", 2708, 4759, 256), ("K_B", 3289, 4760, 256)):
    part(id, "S", x, y, [(1, x - 119, y - dy, 60, 120, ""), (2, x + 119, y - dy, 60, 120, ""), (3, x - 119, y + dy, 60, 120, ""), (4, x + 119, y + dy, 60, 120, "")],
         "button", "Which front panel button this is has not been noted.", side="B", box=(310, 310), own=id.startswith("K_"))
part("K2", "S", 3670, 2925, [(1, 3455, 2930, 80, 90, ""), (2, 3875, 2935, 60, 90, "")], "TEST button", "Button on the front side. That it is TEST is a guess.", box=(330, 230))
part("BZ1", "B", 3690, 3790, [(1, 3480, 3600, 80, 80, ""), (2, 3890, 4050, 80, 80, "")], "buzzer", "", box=(470, 480), own=True)

# ---------- resistors: codes read from photos ----------
for a in """R5 635 855 v 510k|R10 815 855 v 510k|R204 815 1067 v 470k?|R205 915 1067 v ?|R206 1265 1075 v ?|R207 1107 1300 v ?
R208 1350 1300 v ?|R15 1315 1828 h 499|R24 1315 1503 h 470|R13 1315 1584 h 1.5k|R21 1315 1668 h 120|R16 1315 1748 h 680|R7 1315 1908 h 100
R201 1325 2045 v 1M|R29 1325 2180 v code_300?|R27 1325 2330 v code_300?|R23 1325 2487 v code_300?|R202 1412 2410 v code_300?
R209 355 1845 v ?|R203 435 1845 v 1k|R210 805 1885 v ?|R211 490 2220 h 680?|R212 490 2300 h 680?|R213 755 2170 v code_300?
R214 755 2325 v code_300?|R215 755 2480 v code_300?|R216 620 2570 h 0?|R217 615 2845 h ?|R218 400 2960 h 10k|R219 400 3045 h 100k
R220 680 2960 h 10k|R221 680 3045 h 100k|R222 960 2960 h 10k|R223 960 3045 h 100k|R224 1165 2955 h 10k|R225 1360 2955 h 10k
R226 540 3205 v ?|R227 820 3200 v ?|R228 1160 3270 h 10k|R229 1355 3270 h 10k|R230 1555 3180 h 100k|R231 1555 3270 h 10k
R50 1735 3100 h 10k|R232 1680 3550 v 10k|R43 2230 1380 v 10k|R41 2605 2435 v 10k|R39 2690 2435 v ?|R40 2855 2630 h ?
R76 2855 2795 h 470k|R75 2855 2875 h 680|R74 2855 2957 h 470k|R73 2855 3037 h 680|R72 2855 3115 h 470k|R71 2855 3195 h 680
R105 3240 3025 h 1M|R233 3845 3095 h ?|R234 3845 3180 h ?|R64 2535 3525 v 10k|R68 2810 3525 v ?|R67 2900 3525 v 100k?
R70 2225 3715 h 1M|R37 1135 4165 v ?|R235 2008 4500 v 1k|R236 2388 4420 v 3k|R237 2312 4630 v 10k|R238 2397 4630 v 91k
R239 1905 4785 v 1k|R242 2397 4785 v 10k|R46 2640 5230 v 33k?|R48 2930 5225 v ?|R45 3020 5225 v ?
R243 3295 5230 v ?|R49 3478 5230 v ?|R244 3170 4555 h ?|R245 3325 4555 h ?|R44 3590 4490 h ?|R246 3795 4685 h ?|R4 2100 745 v ?
R6 2692 765 v ?|R2 2872 765 v ?|R3 2960 765 v ?""".replace("\n", "|").split("|"):
    r, x, y, o, v = a.split()
    two(r, int(x), int(y), o, {"?": "unreadable"}.get(v, v.replace("_", " ")), own=int(r[1:]) > 200,
        note="Code 300, probably 30 Ω: the range ladder has such steps (test 17). The resistor itself was not measured." if "300" in v else "")
two("R38", 1235, 4165, "v", dnp=True)
# read through a magnifier on 2027-01-01; the traces to the USB connector are not followed
two("R35", 1800, 4500, "v", "0.3", "Code R300: 0.3 Ω, a current shunt by its value.", size="0805")
for r, x in (("R240", 1990), ("R248", 2315)):
    two(r, x, 4785, "v", "5.1k", "Code 512. Two of them next to the USB-C connector: probably CC1 and CC2 to ground. Not probed.", own=True)
for r, x in (("R247", 2075), ("R241", 2160)):
    two(r, x, 4785, "v", "22", "Code 220. Two of them next to the USB-C connector: probably in series with D+ and D−. Not probed.", own=True)
# ---------- capacitors ----------
for a in """C9 420 855 v|C8 527 855 v 0805|C5 727 855 v|C201 955 840 v 1206|C7 1040 1080 v 0805|C13 1150 1080 v 0805|C203 1187 1300 v|C204 1270 1300 v
C10 1445 1310 v 0805|C12 1565 1310 v 0805|C11 1315 1418 h|C202 1415 2035 v|C205 262 1845 v|C206 615 2255 v|C207 645 2440 v|C208 455 2570 h
C209 735 2730 v|C210 455 2845 h|C38 1735 3190 h|C43 1735 3280 h|C211 830 3750 h|C23 1820 1600 v|C24 1820 1855 v|C31 1690 2190 h|C30 2145 1380 v|C29 2500 1380 v
C44 2095 2435 v|C28 2525 2435 v|C22 2855 2550 h|C63 2855 2712 h|C64 2855 3272 h|C65 3230 3125 h 0805|C26 3660 3100 h|C50 2625 3525 v|C51 2710 3525 v
C56 2040 3715 h|C61 2400 3715 h|C55 2020 3940 h|C52 2220 3940 h|C212 2443 4190 v|C16 1340 4165 v|C19 1130 4465 v|C21 1230 4460 v 0805|C20 1335 4460 v 0805
C18 1335 4615 h|C213 1965 4352 h|C14 1908 4500 v 0805|C214 2220 4610 v 0805|C215 2200 4430 h 1206
C49 2440 4945 h 0805|C41 2440 5050 h 0805|C218 2430 5225 v 0805|C219 2545 5230 v|C220 3390 5230 v|C221 3170 4465 h|C45 3555 4840 v 0805|C48 3655 4820 v
C54 3800 4390 h|C59 3795 4770 h|C53 3795 4860 h|C1 2782 765 v|C3 3055 765 v""".replace("\n", "|").split("|"):
    r, x, y, o, *s = a.split()
    n = {"C8": "The label on the board reads as C8 or CS. 602 pF in circuit. Lead 1 is C201.2; lead 2 reads 508 kΩ to it, like the follower input, so it probably bridges the 510 kΩ resistor.",
         "C5": "141 pF in circuit. Upper arm of the ÷50 compensation, in series with CT1.",
         "C9": "585 pF in circuit. Lower arm of the ÷50 compensation. Lead 2 should be tied to the divider tap K1.8, on our unit it is not.",
         "C201": "AC coupling capacitor of the scope input, SW1 shorts it in DC mode.",
         "C202": "Capacitor at the ADC input: lead 1 to PA0/PA1 and R7, lead 2 to GND (probed 2026-12-30). Forms a low-pass filter with R7. Capacitance unknown. Removing it did not change the bandwidth (tested 2026-12-30)."}.get(r, "")
    two(r, int(x), int(y), o, "", n, own=int(r[1:]) > 200, size=(s or ["0603"])[0])
for i, (r, x, y) in enumerate((("C102", 897, 1787), ("C101", 897, 1897), ("C103", 1088, 1787), ("C104", 1088, 1897))):
    two(r, x, y, "h", side="B")
for r, x, y, o in (("C62", 2020, 4028, "h"), ("C58", 2220, 4028, "h"), ("C222", 2358, 4190, "v"), ("C223", 725, 1885, "v"), ("C224", 655, 2730, "v"),
                   ("C225", 1810, 4352, "h"), ("C226", 2115, 4625, "v"), ("C227", 2240, 4785, "v")):
    two(r, x, y, o, dnp=True, own=int(r[1:]) > 200, d=37)
# ---------- diodes, inductors, tantalums ----------
part("D1", "D", 2497, 460, [(1, 2497, 320, 100, 50, ""), (2, 2497, 640, 100, 60, "")], "", "", box=(180, 330))
part("D2", "D", 3172, 750, [(1, 3172, 650, 70, 60, ""), (2, 3172, 872, 70, 60, "")], "", "", box=(115, 310))
part("D13", "D", 3240, 2930, [(1, 3135, 2930, 60, 80, ""), (2, 3345, 2930, 60, 80, "")], "", "", box=(310, 115))
part("D12", "D", 3000, 3470, [(1, 3000, 3375, 80, 60, ""), (2, 3000, 3580, 80, 60, "")], "", "", box=(115, 300))
part("D4", "D", 3760, 3500, [(1, 3672, 3510, 60, 70, ""), (2, 3885, 3500, 60, 80, "")], "", "", box=(310, 115))
part("D7", "D", 1400, 5000, [(1, 1245, 5000, 60, 110, ""), (2, 1575, 5000, 60, 110, "")], "", "", box=(390, 150))
part("D8", "D", 1400, 5195, [(1, 1245, 5195, 60, 110, ""), (2, 1570, 5200, 60, 110, "")], "", "", box=(390, 150))
part("D5", "D", 2110, 4977, [(1, 1950, 4980, 60, 110, ""), (2, 2270, 4982, 60, 110, "")], "", "", box=(380, 160))
part("D201", "D", 2640, 4470, [(1, 2455, 4480, 60, 120, ""), (2, 2815, 4480, 60, 120, "")], "SS54?", "Schottky diode, marking partly visible.", own=True, box=(420, 200))
part("D202", "D", 3400, 4850, [(1, 3400, 4680, 110, 60, ""), (2, 3400, 5010, 110, 60, "")], "", "", own=True, box=(170, 390))
part("D203", "D", 3750, 4190, [(1, 3560, 4190, 60, 120, ""), (2, 3920, 4190, 50, 120, "")], "", "", own=True, box=(420, 210))
part("LD1", "D", 2640, 4312, [(1, 2572, 4312, 50, 60, ""), (2, 2692, 4312, 50, 60, "")], "", "Red LED, seen lit on 2027-01-01. Probably shows charging.", own=True, box=(200, 85))
part("L2", "L", 1690, 2072, [(1, 1590, 2072, 50, 90, "left lead"), (2, 1795, 2072, 50, 90, "right lead")], "inductor", "", box=(290, 120))
part("L201", "L", 935, 5050, [(1, 705, 5050, 60, 120, ""), (2, 1180, 5060, 60, 120, "")], "100 (10 µH)", "", own=True, box=(480, 430))
part("L202", "L", 2855, 4810, [(1, 2860, 4575, 120, 60, ""), (2, 2860, 5060, 120, 60, "")], "", "", own=True, box=(430, 430))
part("L203", "L", 3200, 4935, [(1, 3120, 4935, 40, 160, ""), (2, 3282, 4935, 40, 160, "")], "100 (10 µH)", "", own=True, box=(200, 190))
part("CP1", "C", 1640, 4165, [(1, 1440, 4170, 60, 130, ""), (2, 1845, 4170, 60, 130, "")], "476C (47 µF 16 V)", "Tantalum, stripe on the right.", own=True, box=(480, 200))
part("CP2", "C", 1400, 4790, [(1, 1265, 4790, 60, 140, ""), (2, 1545, 4790, 60, 140, "")], "tantalum", "Stripe on the right.", own=True, box=(350, 180))
part("CP3", "C", 1725, 5150, [(1, 1725, 5030, 130, 60, ""), (2, 1725, 5290, 130, 60, "")], "476A (47 µF 10 V)", "Tantalum, stripe at the bottom.", own=True, box=(180, 370))
# ---------- transistors ----------
Yn = "Marked Y1, looks like an SS8050. Purpose unknown, typical pinout."
B = {1: "base?", 2: "emitter?", 3: "collector?"}
sot("Q201", 985, 1290, [(1, 1035, 1218), (2, 925, 1218), (3, 975, 1368)], "?", "SOT-23 next to the relay and the TL084. A trace runs from pin 3 to K1.7, which is the follower input, so it may be a clamp (dual diode) and not a transistor. Not probed.", True)
sot("Q202", 595, 1840, [(1, 545, 1932), (2, 650, 1932), (3, 600, 1780)], "Y1", "Drives the relay coil. Typical pinout.", True, names=B)
for i, (cx, cy, pts) in enumerate((((390, 3200), 0, ((450, 3125), (350, 3125), (398, 3272))), ((670, 3200), 0, ((730, 3125), (625, 3125), (680, 3280))),
        ((950, 3200), 0, ((1015, 3125), (915, 3125), (960, 3280))), ((1160, 3100), 0, ((1112, 3180), (1212, 3185), (1160, 3035))),
        ((1355, 3100), 0, ((1310, 3190), (1408, 3190), (1362, 3035))), ((1545, 3020), 0, ((1500, 3092), (1600, 3092), (1550, 2950))))):
    sot(f"Q{203+i}", cx[0], cx[1], [(k + 1, *p) for k, p in enumerate(pts)], "Y1", Yn, True, names=B)
sot("Q4", 2835, 2410, [(1, 2905, 2465), (2, 2905, 2362), (3, 2772, 2420)], "?", "The label looks like Q4.", box=(90, 170), w=56, h=40)
sot("Q8", 3240, 2760, [(1, 3305, 2815), (2, 3305, 2712), (3, 3165, 2765)], "?", "", box=(90, 170), w=56, h=40)
sot("Q9", 3235, 3275, [(1, 3160, 3230), (2, 3160, 3335), (3, 3312, 3280)], "?", "", box=(90, 170), w=56, h=40)
sot("Q209", 3835, 3340, [(1, 3900, 3265), (2, 3795, 3265), (3, 3845, 3412)], "?", "", True)
sot("Q3", 1755, 4820, [(1, 1802, 4745), (2, 1700, 4745), (3, 1755, 4895)], "?", "Label partly visible.")
sot("Q210", 2790, 5225, [(1, 2838, 5145), (2, 2732, 5145), (3, 2790, 5298)], "?", "", True)
sot("Q211", 3165, 5235, [(1, 3215, 5160), (2, 3110, 5160), (3, 3165, 5300)], "?", "", True)
sot("Q212", 3595, 4640, [(1, 3545, 4712), (2, 3650, 4712), (3, 3592, 4562)], "?", "", True)

# ---------- nets ----------
# (name, status, "PART.pin ...", note, traces [(layer, [(x, y), ...], status or None)])
N = []


def net(name, st, pins, note="", tr=()):
    for q in pins.split():
        i, n = q.split(".")
        assert i in P and any(p["n"] == n for p in P[i]["pins"]), q
    N.append(dict(name=name, st=st, pins=pins.split(), note=note, tr=[dict(l=l, p=p) for l, p in tr]))


# (x, y) of old front-landscape routes -> portrait: X = y, Y = 5650 - x
_ = lambda *q: [(b, 5650 - a) for a, b in q]
def fan(px, vx, by, ty):
    return [("F", _((px, 1950), (px, 1835), (vx, by), (vx, ty), (3110, ty - (3110 - vx) * .85)))]


net("GND", "doc", "C9.1 SWD_CH32.GND SWD_MM32.GND CH32.8 CH32.23 CH32.35 CH32.47 MM32.12 MM32.18 MM32.31 MM32.47 MM32.63 RS2227.5 "
    "J_SCOPE.G J_GEN.G J_VOLT.G USB.SH1 USB.SH2 CD4051.8 CD4051.2 C202.2 RS2227.10 R21.2 "
    "ME6211_1.2 ME6211_2.2 HX9193_1.2 TPS60403.4 U7.2", "Common ground. The GND pad next to SWD is the handiest place for the black probe.")
net("SCOPE_ADC", "ok", "CH32.10 CH32.11 R7.2 C202.1", "Scope ADC input. PA0 and PA1 are tied together: both pins, R7 and C202 are one node (probed 2026-12-30). About 0.806 V per volt of input at 0.1 V/div, zero at 1.445 V. The stock firmware reads PA1.",
    [("F", [(1995, 2006), (1460, 2011)]), ("F", [(1995, 1979), (1950, 1979), (1930, 1991), (1460, 1991)])])
net("SCOPE_FB", "ok", "TL084.9 R16.1 R21.1", "Feedback of the last stage: R16 (677 Ω) to the output, R21 (117.5 Ω) to GND. Gain 6.8. Probed 2026-12-30.")
net("SCOPE_MUX", "ok", "CD4051.3 TL084.10", "Multiplexer output → input of the last stage. Probed 2026-12-30.")
net("SCOPE_BUF", "ok", "TL084.7 TL084.6 CD4051.13", "Follower output (gain 1): feeds multiplexer input Y0 and the range ladder, 598 Ω to GND. Probed 2026-12-30.")
net("SCOPE_OUT", "ok", "TL084.8 R7.1 R16.2", "Output of amp 3 → R7 (100 Ω). Probed 2026-12-30.", [("F", [(1215, 1912), (1268, 1908)])])
net("SCOPE_AC", "ok", "J_SCOPE.1 C201.1 SW1.1", "Center of the scope connector, one end of the input capacitor and of the AC/DC switch. Probed 2026-12-30.", [("F", [(1080, 770), (980, 755)])])
net("SCOPE_DC", "ok", "C201.2 SW1.2 C5.1 C8.1", "Other end of the input capacitor and of the AC/DC switch. 508 kΩ to the follower input, about 980 kΩ to the ÷50 tap. Probed 2026-12-30.", [("F", [(1080, 902), (980, 925)])])
for nm, pin, to, a, t in (("SCOPE_ATT", 58, " R203.1", (2594, 2985, 1450, 1077), "PB6: attenuator, about 50 times. Drives the relay through R203 (1 kΩ) and a transistor."),
                      ("SCOPE_ACDC", 57, "", (2620, 3007, 1457, 1085), "PB5: AC/DC switch. 468 Ω to pin 3 of SW1, so through a 470 Ω resistor: looks like the LED of an opto-relay."),
                      ("GAIN_1", 56, " CD4051.11", (2648, 3025, 1466, 1093), "PB4 → A, lowest address bit of the CD4051."),
                      ("GAIN_0", 55, " CD4051.10", (2675, 3045, 1476, 1101), "PB3 → B, middle address bit of the CD4051."),
                      ("GAIN_2", 54, " CD4051.9", (2705, 3064, 1490, 1110), "PD2 → C, highest address bit of the CD4051.")):
    net(nm, "ok", f"MM32.{pin}{to}", t + " Function checked by writing the pin, connection probed 2026-12-30.", fan(*a))
net("USB_MM32_P", "ok", "MM32.45 RS2227.7", "PA12 (D+) → RS2227, channel 1. Probed 2026-12-30.", [("F", _((2995, 2171), (3200, 2171), (3280, 2240), (3280, 2300)))])
net("USB_MM32_N", "ok", "MM32.44 RS2227.6", "PA11 (D−) → RS2227, channel 1. Probed 2026-12-30.", [("F", _((2995, 2198), (3180, 2198), (3248, 2260), (3248, 2300)))])
net("USB_CH32_P", "ok", "CH32.33 RS2227.9", "PA12 (D+) → RS2227, channel 2. Probed 2026-12-30.", [("B", _((3290, 2337), (3381, 2332), (3406, 2312), (3609, 2317)))])
net("USB_CH32_N", "ok", "CH32.32 RS2227.8", "PA11 (D−) → RS2227, channel 2. Probed 2026-12-30.", [("B", _((3310, 2368), (3390, 2365), (3412, 2345), (3630, 2348)))])
net("USB_CON_P", "photo", "RS2227.3", "Common pair of the RS2227, runs on the back under the sockets to the USB connector.", [("B", _((3175, 2375), (3110, 2375), (2990, 2368), (2930, 2430), (2180, 2430)))])
net("USB_CON_N", "photo", "RS2227.4", "Common pair of the RS2227, runs on the back under the sockets to the USB connector.", [("B", _((3152, 2402), (3110, 2392), (2996, 2392), (2935, 2452), (2180, 2452)))])
net("USB_SEL", "ok", "RS2227.2 MM32.2", "Selects the MCU connected to USB: PC13 of the MM32, probed 2026-12-30. PC13 = 1 in normal use, which is channel 2 in the datasheet, the CH32.",
    [("B", _((2398, 2104), (2408, 2272), (2438, 2302), (2808, 2302), (2833, 2337), (3148, 2337)))])
net("IR_IN", "photo", "MM32.62 IR1.3", "PB9: IR receiver output.", [("F", _((2492, 1950), (2492, 1745), (2520, 1725), (2665, 1725), (2958, 1440), (2966, 1400), (2973, 818))),
    ("B", _((2947, 826), (3182, 613), (3466, 608)))])
for nm, a, u, i, j, c, t in (("LINK_CS", 50, "U17", 2, 7, 14, "Display select (SPI CS)"), ("LINK_SCK", 51, "U17", 3, 6, 15, "Display clock (SPI SCK)"),
                             ("LINK_MOSI", 53, "U16", 2, 7, 17, "Display data (SPI)"), ("LINK_BACK", 52, "U16", 3, 6, 16, "Return line")):
    net(nm + "_MM", "ok", f"MM32.{a} {u}.{i}", t + ", MM32 side. Probed.")
    net(nm + "_CH", "ok", f"CH32.{c} {u}.{j}", t + ", CH32 side, up to 3.2 V. Probed.")
net("SWCLK_MM32", "ok", "MM32.49 SWD_MM32.SWCLK", "MM32 debug.")
net("SWDIO_MM32", "ok", "MM32.46 SWD_MM32.SWDIO", "MM32 debug.")
net("SWCLK_CH32", "ok", "CH32.37 SWD_CH32.SWCLK", "CH32 debug.")
net("SWDIO_CH32", "ok", "CH32.34 SWD_CH32.SWDIO", "CH32 debug.")
net("UART_A", "doc", "MM32.42", "PA9: UART 9600 to the CH32. No direct connection (110 kΩ to 1 MΩ), what is in between is unknown.")
net("UART_B", "doc", "MM32.43", "PA10: UART 9600 to the CH32. No direct connection (110 kΩ to 1 MΩ), what is in between is unknown.")
net("UART_C", "doc", "CH32.30", "PA9: UART 9600 to the MM32.")
net("UART_D", "doc", "CH32.31", "PA10: UART 9600 to the MM32.")
net("XTAL_CH_IN", "photo", "CH32.5", "CH32 crystal.", [("F", [(1995, 1841), (1880, 1843)])])
net("XTAL_CH_OUT", "photo", "CH32.6", "CH32 crystal.", [("F", [(1995, 1869), (1865, 1869)])])
net("XTAL_MM_IN", "photo", "MM32.5", "MM32 crystal.")
net("XTAL_MM_OUT", "photo", "MM32.6", "MM32 crystal.")
net("VDDA_CH32", "photo", "CH32.9", "Analog supply of the CH32: through a via and a back side trace to inductor L2 and capacitor C31, the ADC supply filter. 0.1 Ω to 3.3 V. Which lead of L2 and C31 was not probed.", [("F", [(1995, 1950), (1810, 1950), (1787, 1969)]), ("B", [(1787, 1969), (1785, 2167)])])
net("VDD_AMP", "ok", "TL084.4 ME6211_1.5", "Positive supply of the TL084: 4.99 V from its own regulator. Probed 2026-12-30.")
net("VDD_MM32", "ok", "MM32.64 C43.2 ME6211_2.5", "MM32 supply: 5.015 V, measured at C43.")
net("VDD_CH32", "ok", "CH32.48 CH32.1 CH32.24 CH32.36 C30.2 HX9193_1.5", "CH32 supply: 3.304 V, measured at C30.")
net("VEE_PUMP", "ok", "TPS60403.1", "Negative supply made by the TPS60403. 2.5 Ω to TL084 pin 11, so there is probably a filter in between. Probed 2026-12-30.")
net("VEE_AMP", "ok", "TL084.11", "Negative supply of the TL084: −4.769 V. Measured 2026-12-30.")
net("VEE_MUX", "ok", "CD4051.7", "Negative supply of the CD4051: −4.851 V. Its path from the TPS60403 was not probed.")
net("VDD_MUX", "ok", "CD4051.16", "Positive supply of the CD4051: 4.992 V. Its path from the regulators was not probed.")
net("SCOPE_IN", "ok", "TL084.5 K1.6 K1.7 Q201.3", "Follower input, relay pins 6 and 7. Q201.3 is from the photo, the rest is probed. Relay at rest: 508 kΩ to C201.2 (through R5 or R10, both 510k), 1.506 MΩ to GND, the 1 MΩ from C201.2 to GND is the ÷50 divider. Probed 2026-12-30.", [("F", [(790, 1392), (820, 1385), (975, 1385), (975, 1368)])])
net("DIV50", "ok", "K1.8", "Tap of the ÷50 divider: about 980 kΩ to C201.2, 19.95 kΩ to GND. Used from 0.5 V/div up. Should also connect to C9.2 / CT1.1; on our unit it does not. Probed 2026-12-30.")
net("CT1_C9", "ok", "CT1.1 C9.2", "Middle of the ÷50 compensation. Floating on our unit: no resistive path to the divider tap K1.8. A jumper C9.2 – K1.8 raised the 2 V/div bandwidth from about 250 to 350 kHz (2026-12-31).")
net("CT1_C5", "ok", "CT1.2 C5.2", "Upper arm of the ÷50 compensation, C5 in series with CT1. Probed 2026-12-30.")
for y, pin, part, ohm in ((1, 14, "1/2", 299), (2, 15, "1/4", 150), (3, 12, "1/5", 120), (4, 1, "1/10", 60), (5, 5, "1/20", 30)):
    net(f"RANGE_Y{y}", "ok", f"CD4051.{pin}", f"Range ladder, {part} of the follower output: {ohm} Ω to GND. Probed 2026-12-30. The ladder resistors were not identified one by one.")
net("AMP4_INP", "ok", "TL084.12", "Amp 4 input: 1.498 kΩ to GND, probably R13 (1.5k). Probed 2026-12-30.")
net("AMP4_FB", "ok", "TL084.13", "Amp 4 feedback: 435 Ω to the output, 567 Ω to GND, measured in circuit. Probed 2026-12-30.")
net("AMP4_OUT", "ok", "TL084.14", "Amp 4 output: 562 Ω to GND. It goes neither to the follower nor to the CD4051, its job is unknown. Probed 2026-12-30.")
net("ACDC_LED", "ok", "SW1.3", "Control pin of the AC/DC switch: 468 Ω to PB5 of the MM32. Probed 2026-12-30.")
net("PULLUP_PA2", "ok", "CH32.12", "PA2: only a 10 kΩ pull-up to 3.3 V found. Probed 2026-12-30.")
net("PULLUP_PA3", "ok", "CH32.13", "PA3: only a 10 kΩ pull-up to 3.3 V found. Probed 2026-12-30.")
net("BOOT0_CH32", "ok", "CH32.44", "BOOT0: 10 kΩ to GND. Probed 2026-12-30.")
net("PA1_UNKNOWN", "ok", "MM32.15", "PA1: 17.9 kΩ to GND and 18 kΩ to 5 V, looks like the middle of a divider. Purpose unknown. Probed 2026-12-30.")
net("PC0_UNKNOWN", "ok", "MM32.8", "PC0: 125 kΩ to GND. Where it goes is unknown. Probed 2026-12-30.")
net("VBAT_SENSE", "doc", "MM32.16", "PA2: battery voltage, 2:1 divider.")
for g, s, lo, hi, rl, rh in ((1, 17, 23, 26, "", ""), (2, 20, 27, 28, "", ""), (3, 21, 29, 30, "", "")):
    net(f"TEST{g}_SENSE", "ok", f"MM32.{s}", f"Voltage measurement of socket {g}. Function checked with our own code.")
    net(f"TEST{g}_RL", "ok", f"MM32.{lo}", f"Socket {g} through 680 Ω. Function checked with our own code.")
    net(f"TEST{g}_RH", "ok", f"MM32.{hi}", f"Socket {g} through 470 kΩ. Function checked with our own code.")
for nm, pin, st, t in (("VOLT_SENSE", 22, "doc", "PA6: voltmeter, 127k/27k divider."), ("ZENER_SENSE", 14, "doc", "PA0: Zener measurement."),
        ("ZENER_EN", 24, "doc", "PC4: turns on 28 V for the Zener test. Do not enable it without a separate check."), ("PWR_HOLD", 59, "ok", "PB7: power hold, 1 = on."),
        ("GEN_OUT", 61, "doc", "PB8: generator output."), ("BUZZER", 37, "doc", "PC6: buzzer."), ("BACKLIGHT", 38, "doc", "PC7: backlight."),
        ("KEY_POWER", 34, "ok", "PB13: POWER button, pressed = 0."), ("KEY_OK", 35, "ok", "PB14: OK button."), ("KEY_MENU", 36, "ok", "PB15: MENU button."),
        ("KEY_UP", 39, "ok", "PC8: UP button."), ("KEY_DOWN", 40, "ok", "PC9: DOWN button."), ("KEY_TEST", 41, "ok", "PA8: TEST button."),
        ("PC1_UNKNOWN", 9, None, "PC1: output, 0 in tester mode, 120 kΩ to GND. Where it goes is unknown.")):
    net(nm, st, f"MM32.{pin}", t)
for nm, pin, t in (("LCD_DCX", 2, "PC13"), ("LCD_WRX", 3, "PC14"), ("LCD_RDX", 4, "PC15"), ("LCD_RST", 29, "PA8"), ("LCD_CS", 38, "PA15")):
    net(nm, "doc", f"CH32.{pin}", f"{t}: display control. The pin mode read from our unit matches the nor24o map.")
for d, pin in enumerate((18, 19, 20, 39, 40, 41, 42, 43, 45, 46, 21, 22, 25, 26, 27, 28)):
    net(f"LCD_D{d}", "doc", f"CH32.{pin}", f"PB{d}: display data bus. The pin mode read from our unit matches the nor24o map.")

# ---------- more traces followed on the photos (30.12.2026), "x,y" points, * = via at that point ----------
V = []  # vias (x, y, net)


def route(name, layer, pts, note="", w=0.15, st="photo"):
    q = [(float(a), float(b)) for a, b in (p.rstrip("*").split(",") for p in pts.split())]
    hit = [n for n in N if n["name"] == name]
    if not hit:
        N.append(dict(name=name, st=st, pins=[], note=note, tr=[]))
        hit = N[-1:]
    hit[0]["tr"].append(dict(l=layer, p=q, w=w))
    for p, c in zip(pts.split(), q):
        if p.endswith("*") and not any(abs(v[0] - c[0]) < 12 and abs(v[1] - c[1]) < 12 for v in V):
            V.append((c[0], c[1], name))


# named: the end at the chip is visible
route("SWCLK_MM32", "F", "1978,2811 1880,2811 1775,2710 1765,2610")
for nm, y, v, c in (("LINK_CS_MM", 2838, (1826, 2838), 1820), ("LINK_SCK_MM", 2865, (1861, 2868), 1850),
                    ("LINK_BACK_MM", 2892, (1891, 2893), 1880), ("LINK_MOSI_MM", 2919, (1919, 2921), 1912)):
    route(nm, "F", f"1978,{y} {v[0]},{v[1]}*")
    route(nm, "B", f"{v[0]},{v[1]}* {c},{v[1] + 25} {c},3500")
for v in ((2337, 2360, "USB_CH32_P"), (2317, 2041, "USB_CH32_P"), (2368, 2340, "USB_CH32_N"), (2348, 2020, "USB_CH32_N"), (2375, 2475, "USB_CON_P"),
          (2402, 2498, "USB_CON_N"), (2348, 2497, "USB_SEL"), (2104, 3252, "USB_SEL"), (822, 2690, "IR_IN"), (1787, 1969, "VDDA_CH32"), (1785, 2167, "VDDA_CH32")):
    V.append(v)
UN = "Trace followed on the photo, what its ends connect to is not determined."
k = 0


def tr(layer, pts, note=UN, w=0.15):
    global k
    k += 1
    route(f"TRACE_{layer}{k:02d}", layer, pts, note, w)


LCD = "One of the traces between the CH32 and the display connector, contact number not determined."
# display bus: seven rows from CH32 down-right to the connector side
for i, (a, yl, yr, e) in enumerate((("2390,1598* 2372,1625 2372,1685", 1712, 1891, "2969,1891*"), ("2307,1598* 2330,1625 2330,1720", 1734, 1921, "2941,1921*"),
        ("2312,1750*", 1757, 1947, "2971,1947*"), ("2279,1780*", 1780, 1976, "2945,1976*"), ("2255,1803*", 1804, 2002, "2972,2002*"),
        ("2222,1805* 2240,1828", 1830, 2028, "2952,2028*"), ("2183,1805* 2225,1853", 1855, 2056, "2924,2056*"))):
    tr("B", f"{a} {2400 if i == 0 else 2345 if i == 1 else a and 2330},{yl} 2420,{yl} {2420 + yr - yl},{yr} {e}", LCD)
for q in ("2821,1838* 2968,1836*", "2793,1867* 2941,1864*", "2768,2079* 2941,2079*", "2731,2113* 2981,2111*", "2543,2112* 2570,2137 2945,2136*",
          "2417,1955* 2405,1970 2405,2025 2542,2162 2929,2162*", "2407,1991* 2391,2005 2391,2048 2536,2193 2905,2193*", "2376,1955* 2376,2070 2527,2221 2885,2221*",
          "2838,1622* 2862,1640 3000,1785 3000,2325 2927,2400 2927,2485 3035,2592 3105,2592*", "3010,1530* 3066,1590 3066,2300 2990,2378* 3660,2378",
          "2875,1618* 2947,1688*", "2245,1569 2840,1569*", "2390,1598* 2440,1604 2880,1604 2918,1592*"):
    if q.startswith("2390"):
        continue  # its left end is unclear, see the photo
    tr("B", q, LCD if "2942" in q or "2968" in q or "29" in q[-10:] else UN)
# three lines going around CH32
for q in ("1917,1828* 1917,1700 2108,1491 2925,1491 2990,1565 2990,1672*", "1945,1803* 1945,1702 2116,1513 2918,1513 2966,1572 2966,1648*",
          "1972,1771* 1972,1708 2126,1536 2905,1536 2943,1580 2943,1620*"):
    tr("B", q)
for q in ("2152,1581* 2148,1751*", "2131,1907* 2131,1803 2224,1712 2224,1590 2245,1569", "2508,1707* 2622,1707 2660,1745 2660,1864*",
          "2264,1955* 2262,1975 2262,2935 2083,3118*", "2434,2157* 2438,2175 2438,2385 2465,2414*", "2766,2390* 2768,2572*",
          "2112,828* 2153,885 2153,1474*", "722,3005* 722,3765 772,3815 1090,3815", "825,3690* 828,3712 903,3789 1090,3789", "855,3668* 862,3695 928,3763 1090,3763",
          "3345,2707* 2795,2703 2666,2825 2666,3075 2700,3108 2815,3108 2856,3070 2856,2885 2882,2855*", "2747,2641* 3695,2643 3812,2755 3825,3172*",
          "2877,3005* 2877,3165 2958,3245 2958,3490", "2925,3285* 2932,3330 2900,3362 2780,3358*", "2722,3143* 2868,3155*", "3165,3230* 3162,3390*",
          "2285,2560* 2285,2470 2312,2443 2505,2443 2584,2522 2584,2757* 2530,2811 2530,3150 2518,3177*", "1268,1162* 790,1162", "1132,2118* 1135,2300"):
    tr("B", q)
tr("B", "2115,1738* 2050,1732 1990,1792 1990,2175 1912,2253 1603,2253", "Joins the long vertical trace on the left.")
tr("B", "1603,2167* 1603,2690 1497,2800 1484,2811 910,2811", "Outermost trace of the wide bundle from the MCUs to the left board edge.")
B7 = "One trace of the wide bundle from the MCUs to the left edge. The bundle is drawn approximately, the order inside it is right."
# nine columns left of MM32, then the diagonal; six turn left, three go down
for i, (x, top) in enumerate(((1973, "2021,2112* 2023,2185 1973,2235"), (1993, "2045,2076* 2048,2187 1993,2242"), (2013, "2370,1893 2252,1893 2122,2023 2122,2150 2013,2259"), (2033, "2370,1912 2258,1912 2142,2028 2142,2158 2033,2267"), (2055, "2058,2283*"), (2085, "2087,2251*"),
                              (2112, "2118,2217*"), (2130, "2130,2235"), (2150, "2146,2190*"))):
    if i < 6:
        y = 2830 + 19 * i
        tr("B", f"{top} {x},2400 {x - (y - 2400)},{y} 910,{y}", B7)
    else:
        X = 1530 + 21 * (i - 6)
        tr("B", f"{top} {x},2400 {X},{2400 + x - X} {X},3230", B7)
tr("B", "2224,2625* 1925,2625 1597,2953 1597,3230", B7)
tr("B", "1900,2785* 1815,2785 1618,2982 1618,3230", B7)
L7 = "One of the vertical traces at the left edge. Drawn approximately, ends not determined."
for x in (433, 453, 474, 495, 516):
    tr("B", f"{x},2960 {x},3625 {x + 65},3690 {x + 65},4400", L7)
for i in range(5):
    y = 3385 + 23 * i
    tr("B", f"{2268 + 11 * i},{y}* {1990 + 10 * i},{y} {1935 + 20 * i},{y + 55 - 10 * i} {1935 + 20 * i},3600", "Bundle from the bottom side of the MM32 to the buttons, probably PC0–PC3 and neighbours.")
for x in (2335, 2357, 2378):
    tr("B", f"{x},3408* {x},{2905 - (x - 2335) * 2}*", "One of the traces under the MM32, ends not determined.")
# front side
for q, w in (("1395,1331 2065,1331 2105,1370", .2), ("370,3682* 760,3682", .2), ("385,3764* 556,3933 1600,3933", .6), ("865,3785 1545,3785", .3), ("925,3525 1425,3525", .3),
             ("1190,3338 1440,3338", .2), ("2925,4335* 2925,4415*", .3), ("3365,4190 3365,4500", .3), ("3502,4060 3502,4440", .3), ("2510,3640 2510,3890 2632,4012 2632,4075", .3)):
    tr("F", q, w=w)
net("ZIF_B6_U7", "ok", "ZIF.T6 ZIF.T3 U7.3", "Socket 3 → protection U7. Probed 2026-12-30.", [("F", [(2703, 3718), (2703, 3875), (2755, 3928), (2935, 3928)])])
net("ZIF_B1_U7", "ok", "ZIF.T1 U7.6", "Socket 1 → protection U7. Probed 2026-12-30.")
net("ZIF_B2", "ok", "ZIF.T2 U7.1", "Socket 2 → protection U7. Probed 2026-12-30.", [("F", [(3250, 3718), (3250, 3995), (3180, 4062), (2900, 4066)])])
net("ZIF_N1", "photo", "ZIF.B1", "To the rightmost socket of the bottom row.", [("F", [(3325, 3850), (3325, 4045), (3395, 4115)])])

# a via that lands on a front pad is probably connected to it
taken = {q for n in N for q in n["pins"]}
for x, y, n in V:
    for p in P.values():
        if p["side"] == "F" and len(p["pins"]) < 9:
            for q in p["pins"]:
                e, i = next(m for m in N if m["name"] == n), f'{p["id"]}.{q["n"]}'
                if n.startswith("TRACE") and i not in taken and abs(q["x"] - x) < q["w"] / 2 + 12 and abs(q["y"] - y) < q["h"] / 2 + 12:
                    e["note"] = e["note"].replace(UN, "Trace followed on the photo.") + f' Its via lands on {p["id"]}, lead {q["n"]}: probably connected.'
                    e["pins"].append(i)
                    taken.add(i)

# traces were drawn up to the edge of a pad or a via: lead their ends into the middle
for n in N:
    pads = [(q, P[i]["side"]) for i, k in (a.split(".") for a in n["pins"]) for q in P[i]["pins"] if q["n"] == k]
    vias = [v for v in V if v[2] == n["name"]]
    for t in n["tr"]:
        for at in (0, -1):
            x, y = t["p"][at]
            near = [(abs(x - q["x"]) + abs(y - q["y"]), q["x"], q["y"]) for q, sd in pads if sd in ("T", t["l"])
                    and abs(x - q["x"]) < q["w"] / 2 + 30 and abs(y - q["y"]) < q["h"] / 2 + 30]
            near += [(d, v[0], v[1]) for v in vias for d in [abs(x - v[0]) + abs(y - v[1])] if d < 40]
            if near and min(near)[0] > 1:
                t["p"].insert(0 if at == 0 else len(t["p"]), min(near)[1:])

# ---------- measurements ----------
OFF = "Device off. Disconnect the battery, USB and ST-Link. Multimeter in resistance mode."
ON = "Device on, running from the battery, black probe on GND. Do not touch two pins at once with the probe."
G = "SWD_CH32.GND"
T = [
    dict(id="4a", t="Filter before the ADC (done, capacitance not determined)", mode="off",
         why="Done 2026-12-30: The 890 Ω come from the amplifier side through R7. C202 cannot be measured in circuit this way.",
         pairs=[("TL084.8", G, "measured: 795 Ω"), (G, "C202.1", "measured: 893 Ω"), ("CH32.12", "R7.2", "measured: 12.7 kΩ"),
                ("C202.1", "C202.2", "measured: 3 pF or overload, reading not usable")]),
    dict(id="8", t="What switches USB (done)", mode="off", why="Done 2026-12-30: PC13 of the MM32 switches it, the switch itself is always enabled.",
         pairs=[("RS2227.2", "MM32.2", "measured: 0"), ("RS2227.2", "MM32.1", "measured: 1 MΩ"), ("RS2227.10", G, "measured: 0")]),
    dict(id="4", t="Last section before the ADC (done)", mode="off",
         why="Done 2026-12-30: PA0 and PA1 are tied together, the signal comes from TL084.8 through R7, C202 goes to GND.",
         pairs=[("CH32.10", "CH32.11", "measured: 0"),
                ("TL084.8", "R7.1", "measured: 0"),
                ("R7.1", "R7.2", "measured: 100 Ω"),
                ("CH32.11", "R7.2", "measured: 0"),
                ("CH32.11", "C202.1", "measured: 0"),
                ("CH32.11", "C202.2", "measured: 890 Ω (89.4 kΩ the first time)"),
                ("CH32.10", "R7.2", "measured: 0"),
                ("CH32.10", "C202.1", "measured: 0"),
                ("CH32.10", "C202.2", "measured: 890 Ω (89.6 kΩ the first time)"),
                ("C202.1", G, "measured: 892 Ω, twice"),
                ("C202.2", G, "measured: 0")]),
    dict(id="18", t="What is free: amplifier, CD4051, CH32 (done)", mode="off",
         why="Done 2026-12-30. Amp 1 and input Y7 are free, Y6 is on GND. Pins 12 and 13 of the CH32 read 12 kΩ, explained by test 23.", res="open|30 MΩ|6 MΩ|6 MΩ|11.97 kΩ|11.99 kΩ|0|6 MΩ",
         pairs=[("TL084.3", G, ""), ("TL084.1", "TL084.3", ""), ("TL084.1", "CH32.12", ""), ("TL084.1", "CH32.13", ""),
                ("CH32.12", G, ""), ("CH32.13", G, ""), ("CD4051.2", G, "input Y6"), ("CD4051.4", G, "input Y7")]),
    dict(id="19", t="What is free: MM32 pins (done)", mode="off",
         why="Done 2026-12-30. Most likely free: 3, 4, 25, 33, 10, 11. In use: 15, 8 and 9.", res="50 MΩ|12 MΩ|17.9 kΩ|6 MΩ|6 MΩ|125 kΩ|120 kΩ|3 MΩ|3 MΩ",
         pairs=[("MM32.3", G, ""), ("MM32.4", G, ""), ("MM32.15", G, ""), ("MM32.25", G, ""), ("MM32.33", G, ""),
                ("MM32.8", G, ""), ("MM32.9", G, ""), ("MM32.10", G, ""), ("MM32.11", G, "")]),
    dict(id="23", t="What the pins do: pull-ups and links (done)", mode="off",
         why="Done 2026-12-30. Pins 12 and 13 of the CH32 have 10 kΩ pull-ups to 3.3 V and no link to the MM32. Pin 15 of the MM32 looks like the middle of a divider from 5 V.", res="10 kΩ|10 kΩ|120 kΩ|120 kΩ|118 kΩ|109 kΩ|18 kΩ|20 kΩ",
         pairs=[("CH32.12", "C30.2", "expected 10 kΩ"), ("CH32.13", "C30.2", "expected 10 kΩ"), ("CH32.12", "MM32.8", ""), ("CH32.12", "MM32.9", ""),
                ("CH32.13", "MM32.8", ""), ("CH32.13", "MM32.9", ""), ("MM32.15", "C43.2", ""), ("MM32.15", "C30.2", "")]),
    dict(id="20", t="CH32 footprint: supply and boot pins (done)", mode="off", why="Done 2026-12-30. All supply pins share one 3.3 V rail, BOOT0 is tied to GND through 10 kΩ. A pin-compatible MCU such as the N32G452 can go here.", res="0|0|0|0.1 Ω|10 kΩ|320 kΩ",
         pairs=[("CH32.1", "C30.2", "expected 0"), ("CH32.24", "C30.2", "expected 0"), ("CH32.36", "C30.2", "expected 0"), ("CH32.9", "C30.2", ""),
                ("CH32.44", G, ""), ("CH32.7", "C30.2", "")]),
    dict(id="21", t="Which regulator feeds what (done)", mode="off", why="Done 2026-12-30. HX9193_1: 3.3 V for the CH32. ME6211_2: 5 V for the MM32. ME6211_1: 5 V for the amplifier. TPS60403: negative supply of the amplifier.", res="0.2 Ω|280 kΩ|1 MΩ|0.1 Ω|0.1 Ω|1.1 MΩ|2.5 Ω",
         pairs=[("HX9193_1.5", "C30.2", ""), ("HX9193_2.5", "C30.2", ""), ("ME6211_1.5", "C43.2", ""), ("ME6211_2.5", "C43.2", ""),
                ("ME6211_1.5", "TL084.4", ""), ("ME6211_2.5", "TL084.4", ""), ("TPS60403.1", "TL084.11", "")]),
    dict(id="25", t="Scope connector: center contact (done)", mode="off", why="Done 2026-12-30. The center goes straight to C201.1 and the AC/DC switch.",
         res="open|0.1 Ω|12 MΩ|23 MΩ",
         pairs=[("J_SCOPE.1", G, ""), ("J_SCOPE.1", "C201.1", ""), ("J_SCOPE.1", "C201.2", ""), ("J_SCOPE.1", "TL084.5", "")]),
    dict(id="26", t="Where the signal is amplified: battery at the input", mode="on",
         why="Scope mode, DC, 0.1 V/div, 1.5 V battery on the probe set to 1X. Should show where an extra gain of 1.19 comes from and whether amp 4 is in the signal path.",
         pairs=[("TL084.7", G, "battery plus to the probe"), ("TL084.7", G, "battery minus to the probe"), ("CD4051.3", G, "battery plus to the probe"), ("CD4051.3", G, "battery minus to the probe"),
                ("TL084.14", G, "battery plus to the probe"), ("TL084.14", G, "battery minus to the probe")]),
    dict(id="24", t="Scope input up to the follower (done)", mode="off", why="Done 2026-12-30. The follower input (pin 5) comes from C201.2 through 510 kΩ. Pin 12 goes to GND through 1.5 kΩ.",
         res="598 Ω|1.506 MΩ|562 Ω|1.507 MΩ|open|508 kΩ|1.498 kΩ",
         pairs=[("TL084.6", G, ""), ("TL084.5", G, ""), ("TL084.14", G, ""), ("TL084.14", "TL084.5", ""),
                ("TL084.5", "C201.1", ""), ("TL084.5", "C201.2", ""), ("TL084.12", G, "")]),
    dict(id="27", t="Where CT1 is connected, part 1 (done)", mode="off", why="Done 2026-12-30. Everything reads open: CT1 has a capacitor on both sides, see test 28.",
         res="|".join(["overload"] * 12),
         pairs=[(f"CT1.{n}", x, "") for n in (1, 2) for x in ("C201.2", "TL084.5", G, "K1.8", "K1.7", "K1.6")]),
    dict(id="28", t="Where CT1 is connected, part 2 (done)", mode="off", why="Done 2026-12-30. CT1 sits between the lower leads of C9 and C5.",
         res="overload|0|overload|overload|overload|overload|overload|0|overload|overload",
         pairs=[("CT1.1", x, "") for x in ("C9.1", "C9.2", "C8.1", "C8.2")] + [("CT1.2", x, "") for x in ("R5.1", "R5.2", "C5.1", "C5.2", "R10.1", "R10.2")]),
    dict(id="29", t="Relay contacts and the ÷50 divider (done)", mode="off", why="Done 2026-12-30, relay at rest. Pins 6 and 7 are the follower input. Pin 8 is the tap of the ÷50 divider: about 980 kΩ to C201.2, 20 kΩ to GND.",
         res="1 MΩ|28 MΩ (not explained, about 1.5 MΩ expected)|19.95 kΩ|505 kΩ|0.1 Ω|1.5 MΩ|noted as 5105 kΩ, probably 505–510 kΩ|0.1 Ω|1.5 MΩ",
         pairs=[(f"K1.{n}", x, "") for n in (8, 7, 6) for x in ("C201.2", "TL084.5", G)]),
    dict(id="30", t="Where C9, C5 and C8 go (done)", mode="off", why="Done 2026-12-30. C9 goes to GND, C5 and C8 to C201.2. The last three pairs are in-circuit capacitance readings.",
         res="19.94 kΩ|0.1 Ω|1 MΩ|1.5 MΩ|0|503 kΩ|979 kΩ|1 MΩ|979 kΩ|999 kΩ|0.1 Ω|1.488 MΩ|1.5 MΩ|508 kΩ|0.585 nF|0.141 nF|0.602 nF",
         pairs=[("C9.1", x, "") for x in ("K1.8", G, "C201.2", "TL084.5")] + [("C5.1", x, "") for x in ("C201.2", "TL084.5", "K1.8", G)]
         + [(f"C8.{n}", x, "") for n in (1, 2) for x in ("K1.8", G, "C201.2")] + [(f"{c}.1", f"{c}.2", "") for c in ("C9", "C5", "C8")]),
    dict(id="31", t="Is CT1 tied to the divider through the relay (done)", mode="off", why="Done 2026-12-30. No. The node C9.2 / CT1.1 has no resistive path to anything we probed. A jumper from C9.2 to K1.8 fixed the ÷50 ranges on 2026-12-31.",
         res="0|" + "|".join(["overload"] * 10),
         pairs=[("C9.2", x, "") for x in ("CT1.1", "K1.8", "K1.1", "K1.2", "K1.3")] + [(a, f"K1.{n}", "") for a in ("K1.8", "TL084.5") for n in (1, 2, 3)]),
    dict(id="12", t="Supply of the TL084 (done)", mode="on", why="Done 2026-12-30. Split supply: +4.99 and −4.77 V, 9.76 V in total.", res="4.990 V|−4.769 V",
         pairs=[("TL084.4", G, ""), ("TL084.11", G, "")]),
    dict(id="13", t="Supply of the CD4051 (done)", mode="on", why="Done 2026-12-30. Split supply, like the TL084.", res="4.992 V|−4.851 V",
         pairs=[("CD4051.16", G, ""), ("CD4051.7", G, "")]),
    dict(id="11", t="Supply of the MCUs (done)", mode="on", why="Done 2026-12-30. MM32 runs at 5 V, CH32 at 3.3 V.", res="5.015 V|3.304 V",
         pairs=[("C43.2", G, ""), ("C30.2", G, "")]),
    dict(id="14", t="Level at the ADC input (done)", mode="on", why="Done 2026-12-30 on one range, which one was not noted. Continued in 14a.", res="1.445 V",
         pairs=[("R7.2", G, "")]),
    dict(id="14a", t="Level at the ADC input: ranges and a battery (done)", mode="on", why="Done 2026-12-30. The zero level does not depend on the range. A 1.493 V battery moves the level by 1.20 V either way: about 81 mV per division. No clipping.", res="1.446 V (10 mV/div, input open)|1.444 V (0.2 V/div, input open)|1.444 V (5 V/div, input open)|2.647 V (0.1 V/div, battery plus to the probe)|0.241 V (0.1 V/div, battery minus to the probe)",
         pairs=[("R7.2", G, "")] * 5),
    dict(id="14b", t="Overload of the ADC input (done)", mode="on", why="Done 2026-12-30. Upwards the signal stops at 3.07 V. Downwards it reaches −0.64 V: an MCU without 5 V tolerant ADC pins needs a clamp to GND here.", res="3.070 V (50 mV/div, battery plus; would be 3.85 V)|−0.644 V (50 mV/div, battery minus; would be −0.96 V)",
         pairs=[("R7.2", G, "")] * 2),
    dict(id="5", t="Range select: MM32 → CD4051 (done)", mode="off", why="Done 2026-12-30. PD2 → C (9), PB3 → B (10), PB4 → A (11).", res="0 Ω|1.5 MΩ|1 MΩ|1 MΩ|0 Ω|1 MΩ|2 MΩ|2 MΩ|0 Ω",
         pairs=[(f"MM32.{a}", f"CD4051.{b}", "") for a in (54, 55, 56) for b in (9, 10, 11)]),
    dict(id="6", t="Relay and AC/DC switch (done)", mode="off", why="Done 2026-12-30. PB6 drives the relay, PB5 the AC/DC switch through 470 Ω.", res="0|1 kΩ|468 Ω|275 kΩ|0|0",
         pairs=[("MM32.58", "R203.1", "expected 0"), ("MM32.58", "R203.2", "expected about 1 kΩ"), ("MM32.57", "SW1.3", ""), ("MM32.57", "SW1.4", ""),
                ("SW1.1", "C201.1", "expected 0"), ("SW1.2", "C201.2", "expected 0")]),
    dict(id="7", t="USB path (done)", mode="off", why="Done 2026-12-30. USB reaches both MCUs.", res="500 kΩ|0|0|400 kΩ|1.2 MΩ|0|0|3.5 MΩ",
         pairs=[("MM32.45", "RS2227.6", ""), ("MM32.45", "RS2227.7", ""), ("MM32.44", "RS2227.6", ""), ("MM32.44", "RS2227.7", ""),
                ("CH32.33", "RS2227.8", ""), ("CH32.33", "RS2227.9", ""), ("CH32.32", "RS2227.8", ""), ("CH32.32", "RS2227.9", "")]),
    dict(id="9", t="UART between the MCUs (done)", mode="off", why="Done 2026-12-30. No direct connection, there is something in between.", res="110 kΩ|200 kΩ|1 MΩ|200 kΩ",
         pairs=[("MM32.42", "CH32.31", ""), ("MM32.42", "CH32.30", ""), ("MM32.43", "CH32.30", ""), ("MM32.43", "CH32.31", "")]),
    dict(id="10", t="Protection of the test sockets (done)", mode="off", why="Done 2026-12-30. U7 protects sockets 1, 2 and 3.", res="500 kΩ|0|4 MΩ|1 MΩ|4.8 MΩ|0|1 MΩ|1 MΩ|1 MΩ|0|4 MΩ|5 MΩ",
         pairs=[("U7.1", "ZIF.T1", ""), ("U7.1", "ZIF.T2", ""), ("U7.1", "ZIF.T3", ""), ("U7.3", "ZIF.T1", ""), ("U7.3", "ZIF.T2", ""), ("U7.3", "ZIF.T3", ""),
                ("U7.4", "ZIF.T1", ""), ("U7.4", "ZIF.T2", ""), ("U7.4", "ZIF.T3", ""), ("U7.6", "ZIF.T1", ""), ("U7.6", "ZIF.T2", ""), ("U7.6", "ZIF.T3", "")]),
    dict(id="11a", t="Where to measure the supplies safely (done)", mode="off", why="Done 2026-12-30. MM32 supply at C43.2, CH32 supply at C30.2.", res="0|400 kΩ|0|2 kΩ",
         pairs=[("MM32.64", "C43.2", "expected 0"), ("MM32.64", "C43.1", ""), ("CH32.48", "C30.2", ""), ("CH32.48", "C30.1", "")]),
    dict(id="15", t="Last amplifier stage (done)", mode="off", why="Done 2026-12-30. Gain 1 + 677/117.5 = 6.8, the same on all ranges.", res="677 Ω|0|0|677 Ω|0|117.5 Ω|117.5 Ω|0",
         pairs=[("TL084.8", "R16.1", ""), ("TL084.8", "R16.2", ""), ("TL084.9", "R16.1", ""), ("TL084.9", "R16.2", ""),
                ("TL084.9", "R21.1", ""), ("TL084.9", "R21.2", ""), ("R21.1", G, ""), ("R21.2", G, "")]),
    dict(id="16", t="Where the CD4051 output goes (done)", mode="off", why="Done 2026-12-30. To the input of the last stage, TL084.10.", res="20 MΩ|20 MΩ|20 MΩ|5 MΩ|5 MΩ|5 MΩ|5 MΩ|0|4 MΩ|4 MΩ|4 MΩ",
         pairs=[("CD4051.3", f"TL084.{n}", "") for n in (1, 2, 3, 5, 6, 7, 9, 10, 12, 13, 14)]),
    dict(id="17", t="Stages before the CD4051 (done)", mode="off", why="Done 2026-12-30. The follower (7, 6) feeds the range ladder and the CD4051. Ladder steps: 1, 1/2, 1/4, 1/5, 1/10, 1/20.", res="28 MΩ|10 MΩ|0|599 Ω|435 Ω|567 Ω|20 MΩ|0|1.16 kΩ|598 Ω|299 Ω|150 Ω|120 Ω|60 Ω|30 Ω",
         pairs=[("TL084.1", "TL084.2", ""), ("TL084.2", G, ""), ("TL084.7", "TL084.6", ""), ("TL084.6", G, ""),
                ("TL084.14", "TL084.13", ""), ("TL084.13", G, ""),
                ("CD4051.13", "TL084.1", ""), ("CD4051.13", "TL084.7", ""), ("CD4051.13", "TL084.14", ""),
                ("CD4051.13", G, "input Y0, 10 mV"), ("CD4051.14", G, "input Y1, 20 mV"), ("CD4051.15", G, "input Y2, 2 V"),
                ("CD4051.12", G, "input Y3, 50 mV"), ("CD4051.1", G, "input Y4, 0.1 V"), ("CD4051.5", G, "input Y5, 0.2 V")]),
]
T.sort(key=lambda t: ("(done" in t["t"], int(t["id"].rstrip("ab")), t["id"]))  # finished ones go last
DONE = "measured: "
for t in T:
    if "res" in t:
        v = t.pop("res").split("|")
        assert len(v) == len(t["pairs"]), t["id"]
        t["pairs"] = [(a, b, e if e.startswith("input ") else "", x) for (a, b, e), x in zip(t["pairs"], v)]
    else:  # a finished pair carries its value as a fourth item, an open one has three
        t["pairs"] = [(a, b, "", e[len(DONE):]) if e.startswith(DONE) else (a, b, e) for a, b, e in t["pairs"]]
    assert ("(done" in t["t"]) == all(len(p) == 4 for p in t["pairs"]), t["id"]
    t["how"] = OFF if t["mode"] == "off" else ON
    for a, b, *_ in t["pairs"]:
        for q in (a, b):
            i, n = q.split(".")
            assert any(p["n"] == n for p in P[i]["pins"]), q

# board outline (front coordinates, traced from the photo)
OUTLINE = [(500, 436), (1100, 436), (1155, 262), (3085, 255), (3130, 412), (3780, 410), (3880, 470), (3935, 600), (3935, 4940), (3800, 4935), (3735, 5000),
           (3740, 5090), (3860, 5160), (3870, 5220), (3700, 5340), (2590, 5340), (2505, 5455), (1690, 5450), (1625, 5325), (560, 5300), (400, 5220), (370, 5150),
           (410, 5110), (490, 5070), (515, 5000), (470, 4910), (400, 4880), (310, 4860), (305, 2210), (240, 2190), (240, 1050), (320, 985), (320, 700), (360, 540), (420, 465)]
HOLES = [(620, 595, 105), (3622, 572, 118), (3520, 3335, 72)]

if __name__ == "__main__":
    print(len(P), "parts", sum(len(p["pins"]) for p in P.values()), "pins", len(N), "nets", len(T), "tests")
