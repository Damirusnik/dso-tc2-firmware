"""Build the board map from board.py.

  python3 build.py            -> index.html (uses front.jpg / back.jpg next to it), schematic, dso-tc2.kicad_pcb
  python3 build.py --single F -> one self-contained HTML file F for the phone

KiCad part needs KiCad 9 (pcbnew module) and FreeCAD (draws the 3D models, see models3d.py).
"""
import base64
import json
import os
import sys

sys.dont_write_bytecode = True
import board as b
import schematic

HERE = os.path.dirname(os.path.abspath(__file__))
W, H = 4140, 5500


def html(out, single=False):
    data = dict(W=W, H=H, vias=[v[:2] for v in b.V], parts=list(b.P.values()), nets=b.N, tests=b.T)
    img = {}
    for s in ("front", "back"):
        img[s] = f"{s}.jpg"
        if single:
            with open(os.path.join(HERE, f"{s}.jpg"), "rb") as f:
                img[s] = "data:image/jpeg;base64," + base64.b64encode(f.read()).decode()
    t = open(os.path.join(HERE, "template.html"), encoding="utf-8").read()
    t = t.replace("/*DATA*/null", json.dumps(data, ensure_ascii=False, separators=(",", ":")).replace("</", "<\\/"))
    t = t.replace("%FRONT%", img["front"]).replace("%BACK%", img["back"])
    open(out, "w", encoding="utf-8").write(t)


FPL = "/usr/share/kicad/footprints/"
LIB = {"MM32": "Package_QFP:LQFP-64_10x10mm_P0.5mm", "CH32": "Package_QFP:LQFP-48_7x7mm_P0.5mm", "TL084": "Package_SO:SOIC-14_3.9x8.7mm_P1.27mm",
       "CD4051": "Package_SO:SOIC-16_3.9x9.9mm_P1.27mm", "RS2227": "Package_SO:MSOP-10_3x3mm_P0.5mm", "TP5400": "Package_SO:SOIC-8_3.9x4.9mm_P1.27mm",
       "U16": "Package_SO:SSOP-8_2.95x2.8mm_P0.65mm", "U17": "Package_SO:SSOP-8_2.95x2.8mm_P0.65mm", "LD1": "LED_SMD:LED_0805_2012Metric",
       "L2": "Inductor_SMD:L_1812_4532Metric", "L203": "Inductor_SMD:L_1210_3225Metric",
       "CP1": "Capacitor_Tantalum_SMD:CP_EIA-7343-31_Kemet-D"}
LIB.update({i: "Diode_SMD:D_SMA" for i in ("D2", "D13", "D12")})
# own footprints: id -> (library name, model style, body w, d (mm, None = from photo box), height, under the board)
OWN = {"K1": ("Relay_HFD4-5-S_SMD", "relay", 6.4, 10.2, 5.6, 0), "SW1": ("Switch_ACDC_SOP-4", "chip", 4.0, 3.6, 2.2, 0), "Y1": ("Crystal_8MHz_HC49_Y1", "xtal", None, None, 3.6, 0),
       "Y2": ("Crystal_8MHz_HC49_Y2", "xtal", None, None, 3.6, 0), "J_SCOPE": ("MCX_RightAngle_Edge", "mcx", 6, 6, 6, 0), "J_GEN": ("MCX_RightAngle_Edge", "mcx", 6, 6, 6, 0),
       "J_VOLT": ("MCX_RightAngle_Edge", "mcx", 6, 6, 6, 0), "ZIF": ("ZIF_Textool_2x07_Back", "zif", 31, 15, 9, 1), "IR1": ("IR_Receiver_Flat_Back", "ir", 6, 7, 3, 1),
       "CT1": ("Trimmer_Capacitor", "trim", 5.4, 5.4, 3, 0), "LED1": ("LED_4pin", "rgb", 3, 3, 1.2, 0), "USB": ("USB-C_Edge_Back", "usbc", 9, 7.4, 3.2, 1),
       "K2": ("Button_SMD_K2", "button2", 5.8, 4, 3.4, 0), "BZ1": ("Buzzer_8.5mm", "buzzer", 8.3, 8.5, 3, 0), "L201": ("Inductor_7x7mm_L201", "ind", 7, 7, 4, 0),
       "L202": ("Inductor_7x7mm_L202", "ind", 7, 7, 4, 0), "J_BAT": ("Battery_Connector_2pin", "jst", 7.4, 7.4, 5.5, 0), "BAT": ("Pads_Battery", None, 0, 0, 0, 0),
       "SWD_CH32": ("Pads_SWD_CH32", None, 0, 0, 0, 0), "SWD_MM32": ("Pads_SWD_MM32", None, 0, 0, 0, 0)}
OWN["CN1"] = ("FPC_40P_0.5mm_ContactsLeft", "fpc", 5.6, 23.2, 1.9, 0)
OWN.update({i: ("Diode_SMA_LongPads_" + i, "diode", *((2.7, 4.5) if i in ("D1", "D202") else (4.5, 2.7)), 2.2, 0) for i in ("D1", "D5", "D7", "D8", "D202")})
OWN["D4"] = ("Diode_SOD-123_D4", "diode", 2.7, 1.7, 1.2, 0)
OWN.update({i: ("Diode_SMB_LongPads_" + i, "diode", 4.8, 3.6, 2.4, 0) for i in ("D201", "D203")})
OWN.update({i: ("Button_6x6_SMD", "button", 6, 6, 5, 0) for i in ("K4", "K5", "K6", "K7", "K_A", "K_B")})
# style, body w, d, h for library packages (body along the footprint axes)
BODY = {"LQFP-64": ("chip", 10, 10, 1.5), "LQFP-48": ("chip", 7, 7, 1.5), "SOIC-14": ("chip", 3.9, 8.65, 1.6), "SOIC-16": ("chip", 3.9, 9.9, 1.6), "MSOP-10": ("chip", 3, 3, 1),
        "SOIC-8": ("chip", 3.9, 4.9, 1.6), "SSOP-8": ("chip", 2.8, 2.95, 1.1), "SOT-23": ("chip", 1.4, 2.9, 1.1), "R_0603": ("res", 1.6, .8, .45), "R_0805": ("res", 2, 1.25, .5), "C_0603": ("cap", 1.6, .8, .8),
        "C_0805": ("cap", 2, 1.25, 1.1), "C_1206": ("cap", 3.2, 1.6, 1.4), "LED_0805": ("ledc", 2, 1.25, .8), "D_SMA": ("diode", 4.3, 2.6, 2.2),
        "CP_EIA-7343": ("tant", 6.6, 4.0, 2.9), "CP_EIA-6032": ("tant", 5.6, 3.2, 2.5), "L_1812": ("ind", 4.0, 3.0, 2.4), "L_1210": ("ind", 3.0, 3.2, 2.2)}
STRIPE = {"CP1": 1, "CP2": 1, "CP3": 1, "D7": 1}  # which end is marked on the photo (+1 = pin 2)


def libname(p):
    if p["id"] in LIB:
        return LIB[p["id"]]
    n, kd = len(p["pins"]), p["kind"]
    if p["id"] in OWN:
        return None
    if kd == "Q":
        return "Package_TO_SOT_SMD:SOT-23"
    if kd == "U":
        return f"Package_TO_SOT_SMD:SOT-23-{n}"
    if p["id"].startswith("CP"):
        return "Capacitor_Tantalum_SMD:CP_EIA-6032-28_Kemet-C"
    a, c = p["pins"]
    d = abs(a["x"] - c["x"]) + abs(a["y"] - c["y"])
    s = "1206_3216" if d > 150 else "0805_2012" if d > 100 else "0603_1608"
    return {"R": "Resistor_SMD:R_", "C": "Capacitor_SMD:C_"}[kd] + s + "Metric"


def fpid(p):
    return libname(p) or "dso-tc2:" + OWN[p["id"]][0]


def kicad(out):
    """Board with 3D models: library footprints where they fit the photo, own ones for the rest."""
    import glob
    import hashlib
    import io
    import math
    import re
    import shutil
    import subprocess
    import tempfile
    import xml.etree.ElementTree as ET

    import pcbnew as k
    from PIL import Image

    mm = lambda v: k.FromMM(round(v / b.PX_MM, 3))
    OX, OY = 20 * b.PX_MM, 0  # keep the board inside an A4 sheet
    pt = lambda x, y: k.VECTOR2I(mm(x + OX), mm(y + OY))
    if os.path.exists(out):
        os.remove(out)
    lib = os.path.join(HERE, "dso-tc2.pretty")
    mdir = os.path.join(HERE, "models")
    read = lambda f: open(f, encoding="utf-8").read()
    # KiCad gives every save new ids: keep the old file when nothing else changed
    old = {f: read(f) for f in glob.glob(lib + "/*.kicad_mod")}
    shutil.rmtree(lib, ignore_errors=True)
    os.makedirs(lib)
    paths = schematic.build({i: fpid(p) for i, p in b.P.items()})
    brd = k.NewBoard(out)
    nets, of = {}, {}
    for n in b.N:
        ni = k.NETINFO_ITEM(brd, n["name"])
        brd.Add(ni)
        nets[n["name"]] = ni
        for q in n["pins"]:
            assert q not in of, q
            of[q] = ni
    # the netlist of the schematic has to say the same; it also names the pins nobody traced
    with tempfile.TemporaryDirectory() as tmp:
        subprocess.run(["kicad-cli", "sch", "export", "netlist", "--format", "kicadxml", "-o", tmp + "/n.xml", os.path.join(HERE, "dso-tc2.kicad_sch")], check=True, capture_output=True)
        sch = {n.get("name"): {x.get("ref") + "." + x.get("pin") for x in n} for n in ET.parse(tmp + "/n.xml").getroot().iter("net")}
    sref = lambda q: schematic.REF(q.split(".")[0]) + "." + q.split(".")[1]
    assert {n: v for n, v in sch.items() if not n.startswith("unconnected-")} == {n["name"]: {sref(q) for q in n["pins"]} for n in b.N if n["pins"]}
    back = {sref(f'{p["id"]}.{q["n"]}'): f'{p["id"]}.{q["n"]}' for p in b.P.values() for q in p["pins"]}
    for n, v in sch.items():
        if n.startswith("unconnected-"):
            ni = k.NETINFO_ITEM(brd, n)
            brd.Add(ni)
            of.update({back[q]: ni for q in v})
    spec, saved, fiterr = {}, set(), []

    def model(fp, name, sp):
        """Attach the STEP model, remember what to draw."""
        sp.update(name=name, pads=[dict(n=q.GetNumber(), x=q.GetFPRelativePosition().x / 1e6, y=q.GetFPRelativePosition().y / 1e6,
                                        w=q.GetSizeX() / 1e6, h=q.GetSizeY() / 1e6) for q in fp.Pads() if q.GetNumber()])
        for q, d in zip([q for q in fp.Pads() if q.GetNumber()], sp["pads"]):
            if round(q.GetFPRelativeOrientation().AsDegrees()) % 180:
                d["w"], d["h"] = d["h"], d["w"]
        spec.setdefault(name, sp)
        fp.Models().clear()
        m = k.FP_3DMODEL()
        m.m_Filename = "${KIPRJMOD}/models/" + name + ".step"
        fp.Add3DModel(m)

    def fromlib(p, ln):
        l, n = ln.split(":")
        fp = k.FootprintLoad(FPL + l + ".pretty", n)
        A = {q.GetNumber(): (q.GetPosition().x / 1e6, q.GetPosition().y / 1e6) for q in fp.Pads() if q.GetNumber()}
        U = [(q["x"] / b.PX_MM * (-1 if p["side"] == "B" else 1), q["y"] / b.PX_MM) for q in p["pins"]]
        best = None
        for r in (0, 90, 180, 270):
            t = math.radians(r)
            R = [(x * math.cos(t) + y * math.sin(t), y * math.cos(t) - x * math.sin(t)) for x, y in (A[q["n"]] for q in p["pins"])]
            o = [sum(u[i] - v[i] for u, v in zip(U, R)) / len(U) for i in (0, 1)]
            e = max(math.hypot(u[0] - o[0] - v[0], u[1] - o[1] - v[1]) for u, v in zip(U, R))
            if not best or e < best[0]:
                best = (e, r, o)
        e, r, o = best
        fiterr.append((round(e, 2), p["id"]))
        assert e < .75, (p["id"], e)
        st, w, d, h = BODY[next(x for x in sorted(BODY, key=len, reverse=True) if n.startswith(x))]
        nm = re.split(r"_\d|mm|_Kemet", n)[0] if not n[0:2] in ("R_", "C_", "L_") else "_".join(n.split("_")[:2])
        sp = dict(style=st, body=[0, 0, w, d], h=h, rot=0)
        if p["id"] in STRIPE:
            sp["stripe"] = STRIPE[p["id"]]
            nm += "_mark" 
        fp.SetPosition(k.VECTOR2I(k.FromMM(0), k.FromMM(0)))
        if p["group"] == "empty":
            fp.Models().clear()
        else:
            model(fp, nm, sp)
        if p["id"] == "L2":  # library pads are taller than the real ones and would touch the PA0/PA1 traces
            for q in fp.Pads():
                q.SetSize(k.VECTOR2I(q.GetSizeX(), mm(p["pins"][0]["h"])))
        fp.SetPosition(k.VECTOR2I(k.FromMM(round(abs(o[0]) + OX / b.PX_MM, 3)), k.FromMM(round(o[1] + OY / b.PX_MM, 3))))
        fp.SetOrientationDegrees(r)
        return fp

    def own(p):
        name, st, w, d, h, under = OWN[p["id"]]
        m = -1 if p["side"] == "B" else 1  # back parts are built mirrored, then flipped
        X, Y = p["x"], p["y"]
        L = lambda x, y: k.VECTOR2I(mm(m * (x - X)), mm(y - Y))
        fp = k.FOOTPRINT(brd)
        fp.SetFPID(k.LIB_ID("dso-tc2", name))
        for q in p["pins"]:
            pad = k.PAD(fp)
            pad.SetNumber(q["n"])
            pad.SetShape(k.PAD_SHAPE_RECT if p["side"] != "T" else k.PAD_SHAPE_OVAL)
            pad.SetSize(k.VECTOR2I(mm(q["w"]), mm(q["h"])))
            pad.SetPosition(L(q["x"], q["y"]))
            if p["side"] == "T":
                pad.SetAttribute(k.PAD_ATTRIB_PTH)
                f = .55
                if p["id"] == "USB":
                    pad.SetDrillShape(k.PAD_DRILL_SHAPE_OBLONG)
                    pad.SetDrillSize(k.VECTOR2I(mm(q["w"] * f), mm(q["h"] * .8)))
                else:
                    dr = mm(min(q["w"], q["h"]) * f)
                    pad.SetDrillSize(k.VECTOR2I(dr, dr))
                pad.SetLayerSet(k.PAD.PTHMask())
            else:
                pad.SetAttribute(k.PAD_ATTRIB_SMD)
                pad.SetLayerSet(k.PAD.SMDMask())
            fp.Add(pad)
        bw, bh = p["box"]
        cx, cy = 0, 0
        if p["id"] == "ZIF":
            cx, cy = (3070 - X) / b.PX_MM, (3930 - Y) / b.PX_MM
        if p["id"] == "IR1":
            cy = (1735 - Y) / b.PX_MM
        if st == "mcx":
            cx, cy = (p["pins"][0]["x"] - X) / b.PX_MM, (p["pins"][0]["y"] - Y) / b.PX_MM
        if st and w:
            box = (cx, cy, w, d)
        else:
            box = (0, 0, bw / b.PX_MM, bh / b.PX_MM)
        for ly, g in ((k.F_Fab, 0), (k.B_SilkS if under else k.F_SilkS, .12)):
            s = k.PCB_SHAPE(fp, k.SHAPE_T_RECT)
            s.SetStart(k.VECTOR2I(k.FromMM(box[0] - box[2] / 2 - g), k.FromMM(box[1] - box[3] / 2 - g)))
            s.SetEnd(k.VECTOR2I(k.FromMM(box[0] + box[2] / 2 + g), k.FromMM(box[1] + box[3] / 2 + g)))
            s.SetLayer(ly)
            s.SetWidth(k.FromMM(.1 if not g else .15))
            if ly == k.F_Fab or p["id"] not in ("J_SCOPE", "J_GEN", "J_VOLT", "USB"):
                fp.Add(s)
        if st:
            model(fp, name, dict(style=st, body=list(box), h=h, under=bool(under), rot=0, stripe=STRIPE.get(p["id"], 0)))
        fp.SetReference("REF**")
        fp.SetValue(name)
        if name not in saved:
            saved.add(name)
            k.PCB_IO_MGR.PluginFind(k.PCB_IO_MGR.KICAD_SEXP).FootprintSave(lib, fp)
        fp.SetPosition(pt(X, Y))
        return fp

    for p in b.P.values():
        ln = libname(p)
        fp = fromlib(p, ln) if ln else own(p)
        fp.SetReference(schematic.REF(p["id"]))
        fp.SetFPID(k.LIB_ID(*fpid(p).split(":")))
        fp.SetPath(k.KIID_PATH(paths[p["id"]]))
        fp.SetDNP(p["group"] == "empty")
        fp.SetExcludedFromBOM(p["group"] == "empty")
        fp.SetValue(p["val"] or p["kind"])
        c = pt(p["x"], p["y"])
        for f in (fp.Reference(), fp.Value()):
            f.SetTextSize(k.VECTOR2I(k.FromMM(.7), k.FromMM(.7)))
            f.SetTextThickness(k.FromMM(.1))
            f.SetPosition(c)
            f.SetLayer(k.F_Fab)
        fp.Reference().SetVisible(True)
        fp.Value().SetVisible(False)
        for g in list(fp.GraphicalItems()):
            if g.GetClass() == "PCB_TEXT":
                fp.Remove(g)
        fn = {q["n"]: q["f"] for q in p["pins"]}
        for pad in fp.Pads():
            pad.SetPinFunction(fn.get(pad.GetNumber(), ""))
            ni = of.get(f'{p["id"]}.{pad.GetNumber()}')
            if ni:
                pad.SetNet(ni)
        brd.Add(fp)
        if p["side"] == "B":
            fp.Flip(fp.GetPosition(), k.FLIP_DIRECTION_LEFT_RIGHT)
    want = []
    for n in b.N:
        for tr in n["tr"]:
            for a, c in zip(tr["p"], tr["p"][1:]):
                t = k.PCB_TRACK(brd)
                t.SetStart(pt(*a))
                t.SetEnd(pt(*c))
                t.SetWidth(k.FromMM(tr.get("w", .2)))
                t.SetLayer(k.F_Cu if tr["l"] == "F" else k.B_Cu)
                t.SetNet(nets[n["name"]])
                brd.Add(t)
                want.append((t, n["name"]))
    for x, y, n in b.V:
        v = k.PCB_VIA(brd)
        v.SetPosition(pt(x, y))
        v.SetDrill(k.FromMM(.2))
        v.SetWidth(k.FromMM(.4))
        v.SetNet(nets[n])
        brd.Add(v)
        want.append((v, n))

    def edge(kind, a, c):
        s = k.PCB_SHAPE(brd, kind)
        s.SetStart(a)
        s.SetEnd(c)
        s.SetLayer(k.Edge_Cuts)
        s.SetWidth(k.FromMM(.1))
        brd.Add(s)

    for a, c in zip(b.OUTLINE, b.OUTLINE[1:] + b.OUTLINE[:1]):
        edge(k.SHAPE_T_SEGMENT, pt(*a), pt(*c))
    for x, y, r in b.HOLES:
        edge(k.SHAPE_T_CIRCLE, pt(x, y), pt(x + r, y))
    ds = brd.GetDesignSettings()
    ds.m_CopperEdgeClearance = k.FromMM(.3)
    ds.m_ViasMinSize, ds.m_MinThroughDrill, ds.m_HoleClearance = k.FromMM(.3), k.FromMM(.2), k.FromMM(.1)
    ds.m_MinClearance = k.FromMM(.05)
    ds.m_NetSettings.GetDefaultNetclass().SetClearance(k.FromMM(.1))
    for ly in (k.F_Cu, k.B_Cu):  # the ground pour is visible on both sides, its exact shape is not traced
        z = k.ZONE(brd)
        z.SetLayer(ly)
        z.SetNet(nets["GND"])
        z.SetLocalClearance(k.FromMM(.15))
        z.SetMinThickness(k.FromMM(.15))
        z.SetThermalReliefGap(k.FromMM(.2))
        z.SetThermalReliefSpokeWidth(k.FromMM(.2))
        o = z.Outline()
        o.NewOutline()
        for q in b.OUTLINE:
            v = pt(*q)
            o.Append(v.x, v.y)
        brd.Add(z)
    k.ZONE_FILLER(brd).Fill(brd.Zones())
    bad = [(n, t) for t, n in want if t.GetNetname() != n]
    print("traces KiCad moved to another net because they touch foreign copper:", sorted({f"{n} -> {t.GetNetname()}" for n, t in bad}))
    for n, t in bad:
        t.SetNet(nets[n])
    brd.SetLayerName(k.User_1, "Photo.Front")
    brd.SetLayerName(k.User_2, "Photo.Back")
    brd.SetEnabledLayers(brd.GetEnabledLayers().AddLayer(k.User_1).AddLayer(k.User_2))
    k.SaveBoard(out, brd)
    s = open(out, encoding="utf-8").read().rstrip()
    assert s.endswith(")")
    s = s[:-1]
    # blue solder mask, 1.6 mm
    st = "\t\t(stackup\n"
    for nm, tp, ex in (("F.SilkS", "Top Silk Screen", '(color "White")'), ("F.Paste", "Top Solder Paste", ""), ("F.Mask", "Top Solder Mask", '(color "#062A78E0") (thickness 0.01)'),
                       ("F.Cu", "copper", "(thickness 0.035)"), ("dielectric 1", "core", '(thickness 1.51) (material "FR4") (epsilon_r 4.5) (loss_tangent 0.02)'),
                       ("B.Cu", "copper", "(thickness 0.035)"), ("B.Mask", "Bottom Solder Mask", '(color "#062A78E0") (thickness 0.01)'), ("B.Paste", "Bottom Solder Paste", ""),
                       ("B.SilkS", "Bottom Silk Screen", '(color "White")')):
        st += f'\t\t\t(layer "{nm}" (type "{tp}") {ex})\n'
    st += '\t\t\t(copper_finish "None")\n\t\t\t(dielectric_constraints no)\n\t\t)\n'
    if "(stackup" not in s:
        assert s.count("\t(setup\n") == 1
        s = s.replace("\t(setup\n", "\t(setup\n" + st)
    # photos as reference images (KiCad treats an image without dpi as 300 dpi)
    for name in ("front", "back"):
        im = Image.open(os.path.join(HERE, name + ".jpg")).convert("RGB")
        im = im.resize((im.width * 6 // 10, im.height * 6 // 10))
        f = io.BytesIO()
        im.save(f, "JPEG", quality=60)
        d = base64.b64encode(f.getvalue()).decode()
        cx, cy = (W / 2 + OX) / b.PX_MM, (H / 2 + OY) / b.PX_MM
        lid = {"front": "User.1", "back": "User.2"}[name]
        s += f'\t(image (at {cx:.4f} {cy:.4f}) (layer "{lid}") (scale {W / b.PX_MM / (im.width / 300 * 25.4):.6f})\n\t\t(data\n'
        s += "".join(f'\t\t\t"{x}"\n' for x in re.findall(".{1,76}", d)) + "\t\t)\n\t)\n"
    open(out, "w", encoding="utf-8").write(s + ")\n")
    open(os.path.join(HERE, "fp-lib-table"), "w").write(
        '(fp_lib_table\n  (version 7)\n  (lib (name "dso-tc2")(type "KiCad")(uri "${KIPRJMOD}/dso-tc2.pretty")(options "")(descr "Own parts of the DSO-TC2 board"))\n)\n')
    print("worst fit to library footprints, mm:", sorted(fiterr)[-4:], "own footprints:", len(saved), "models:", len(spec))
    noid = lambda t: re.sub(r'\(uuid "[^"]*"\)', "", t)
    for f, t in old.items():
        if os.path.exists(f) and noid(read(f)) == noid(t):
            open(f, "w", encoding="utf-8").write(t)
    # models are redrawn only when their description or the generator changed
    key = hashlib.sha256((json.dumps(list(spec.values()), sort_keys=True) + read(os.path.join(HERE, "models3d.py"))).encode()).hexdigest()
    stamp = os.path.join(mdir, "source.sha256")
    if os.path.exists(stamp) and read(stamp) == key and all(os.path.exists(f"{mdir}/{n}.step") for n in spec):
        print("models unchanged")
        return
    shutil.rmtree(mdir, ignore_errors=True)
    os.makedirs(mdir)
    with tempfile.NamedTemporaryFile("w", suffix=".json", delete=False) as f:
        json.dump(list(spec.values()), f)
    usr = os.environ.get("FREECAD_USR") or sorted(glob.glob(os.path.expanduser("~/Applications/FreeCAD*/squashfs-root/usr")))[-1]
    r = subprocess.run([usr + "/bin/python", "-B", os.path.join(HERE, "models3d.py")], capture_output=True, text=True, timeout=600,
                       env=dict(os.environ, PYTHONHOME=usr, LD_LIBRARY_PATH=usr + "/lib", MODELS_SPEC=f.name, MODELS_OUT=mdir))
    os.unlink(f.name)
    print("\n".join(x for x in (r.stdout + r.stderr).splitlines() if re.search("FAILED|DONE|Error|terminate|line ", x)))
    if r.returncode == 0 and "failed: 0" in r.stdout:
        open(stamp, "w").write(key)


if __name__ == "__main__":
    if "--single" in sys.argv:
        html(sys.argv[sys.argv.index("--single") + 1], True)
    else:
        html(os.path.join(HERE, "index.html"))
        kicad(os.path.join(HERE, "dso-tc2.kicad_pcb"))
