"""STEP models with colours for parts KiCad has no models for. Needs pythonocc: build.py runs this file
with the Python bundled in FreeCAD, MODELS_SPEC=<json written by build.py> and MODELS_OUT=<folder>.

Every model is drawn from the pads of its footprint, body sizes and heights are estimates from photos.
Units mm, z = 0 is the board surface, "under" models hang below a 1.6 mm board.
"""
import json
import math
import os

from OCC.Core.BRepAlgoAPI import BRepAlgoAPI_Cut, BRepAlgoAPI_Fuse
from OCC.Core.BRepPrimAPI import BRepPrimAPI_MakeBox, BRepPrimAPI_MakeCylinder, BRepPrimAPI_MakePrism, BRepPrimAPI_MakeSphere
from OCC.Core.BRepBuilderAPI import BRepBuilderAPI_MakeFace, BRepBuilderAPI_MakePolygon
from OCC.Core.BRepFilletAPI import BRepFilletAPI_MakeChamfer, BRepFilletAPI_MakeFillet
from OCC.Core.IFSelect import IFSelect_RetDone
from OCC.Core.Quantity import Quantity_Color, Quantity_TOC_sRGB
from OCC.Core.STEPCAFControl import STEPCAFControl_Writer
from OCC.Core.TDocStd import TDocStd_Document
from OCC.Core.TopAbs import TopAbs_EDGE
from OCC.Core.TopExp import TopExp_Explorer
from OCC.Core.BRepAdaptor import BRepAdaptor_Curve
from OCC.Core.TopoDS import topods
from OCC.Core.XCAFDoc import XCAFDoc_ColorSurf, XCAFDoc_DocumentTool
from OCC.Core.gp import gp_Ax2, gp_Dir, gp_Pnt, gp_Vec

BLACK, TIN, GOLD, WHITE = (.10, .10, .11), (.62, .62, .64), (.72, .54, .18), (.78, .78, .75)
GREY, DARK, TAN, YEL, BROWN = (.42, .41, .38), (.22, .22, .24), (.55, .42, .27), (.68, .48, .14), (.36, .19, .07)
BLUE, GREEN, MARK, CLEAR = (.10, .18, .62), (.05, .45, .33), (.75, .75, .75), (.85, .92, .95)


class Model:
    def __init__(self, under=False):
        self.s, self.under = [], under

    def z(self, z0, h):
        return -1.6 - z0 - h if self.under else z0

    def add(self, shape, c):
        self.s.append((shape, c))

    def box(self, cx, cy, w, d, z0, h, c, r=0, vertical=True):
        s = BRepPrimAPI_MakeBox(gp_Pnt(cx - w / 2, cy - d / 2, self.z(z0, h)), w, d, h).Shape()
        if r:
            f = BRepFilletAPI_MakeFillet(s)
            e = TopExp_Explorer(s, TopAbs_EDGE)
            seen = set()
            while e.More():
                ed = topods.Edge(e.Current())
                a = BRepAdaptor_Curve(ed)
                v = a.Line().Direction()
                p = a.Value(a.FirstParameter())
                q = a.Value(a.LastParameter())
                key = tuple(round((getattr(p, i)() + getattr(q, i)()) / 2, 3) for i in "XYZ")
                if key not in seen and (abs(v.Z()) > .9) == vertical:
                    if vertical or key[2] > s_mid(self, z0, h):
                        f.Add(r, ed)
                        seen.add(key)
                e.Next()
            s = f.Shape()
        self.add(s, c)

    def cyl(self, cx, cy, r, z0, h, c, axis=(0, 0, 1)):
        z = self.z(z0, h) if axis == (0, 0, 1) else (-1.6 - z0 if self.under else z0)
        self.add(BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(cx, cy, z), gp_Dir(*axis)), r, h).Shape(), c)

    def save(self, fn):
        doc = TDocStd_Document("model")
        st, ct = XCAFDoc_DocumentTool.ShapeTool(doc.Main()), XCAFDoc_DocumentTool.ColorTool(doc.Main())
        for s, c in self.s:
            ct.SetColor(st.AddShape(s, False), Quantity_Color(*c, Quantity_TOC_sRGB), XCAFDoc_ColorSurf)
        w = STEPCAFControl_Writer()
        w.SetColorMode(True)
        w.Transfer(doc)
        assert w.Write(fn) == IFSelect_RetDone, fn


def s_mid(m, z0, h):
    return m.z(z0, h) + h / 2


def make(sp):
    st, P, u = sp["style"], sp["pads"], sp.get("under", False)
    for p in P:
        p["y"] = -p["y"]
    m = Model(u)
    bx, by, bw, bd = sp["body"][0], -sp["body"][1], sp["body"][2], sp["body"][3]
    H = sp.get("h", 1)
    along_x = bw >= bd
    if st == "chip":  # gull-wing package: a lead per pad
        for p in P:
            dx, dy = p["x"] - bx, p["y"] - by
            side = abs(dx) / bw > abs(dy) / bd
            lw = min(p["w"], p["h"]) * .72
            s = math.copysign(1, dx if side else dy)
            edge = (bw if side else bd) / 2
            tip = abs(dx if side else dy) + (p["w"] if side else p["h"]) * .22
            knee = edge + (tip - edge) * .4
            # one bent strip: foot, riser, shoulder
            t, zt = .15, H * .45
            prof = [(tip, .02), (tip, .02 + t), (knee + t / 2, .02 + t), (knee + t / 2, zt + t), (edge - .05, zt + t), (edge - .05, zt), (knee - t / 2, zt), (knee - t / 2, .02)]
            w = BRepBuilderAPI_MakePolygon()
            for a, z in prof:
                w.Add(gp_Pnt(bx + a * s, p["y"] - lw / 2, z) if side else gp_Pnt(p["x"] - lw / 2, by + a * s, z))
            w.Close()
            m.add(BRepPrimAPI_MakePrism(BRepBuilderAPI_MakeFace(w.Wire()).Face(), gp_Vec(*((0, lw, 0) if side else (lw, 0, 0)))).Shape(), TIN)
        m.box(bx, by, bw, bd, .1, H - .1, BLACK, .08, False)
        p1 = [p for p in P if p["n"] == "1"]
        if p1 and len(P) > 3:
            r = min(.45, min(bw, bd) * .09)
            cl = lambda v, l: max(-l / 2 + 2.2 * r, min(l / 2 - 2.2 * r, v))
            m.cyl(bx + cl(p1[0]["x"] - bx, bw), by + cl(p1[0]["y"] - by, bd), r, H - .02, .03, MARK)
    elif st in ("res", "cap", "ledc"):
        col, t = {"res": (BLACK, .28), "cap": (TAN, .22), "ledc": (WHITE, .3)}[st]
        L, W = (bw, bd) if along_x else (bd, bw)
        t = L * t * (.8 if st != "res" else .7)
        for s in (-1, 1):
            q = s * (L - t) / 2
            m.box(bx + q, by, t, W, .02, H, TIN) if along_x else m.box(bx, by + q, W, t, .02, H, TIN)
        m.box(bx, by, *((L - 2 * t, W * .98) if along_x else (W * .98, L - 2 * t)), .02, H, WHITE if st == "res" else col)
        if st == "res":
            m.box(bx, by, *((L - 2 * t, W * .9) if along_x else (W * .9, L - 2 * t)), H + .02, .03, BLACK)
    elif st in ("diode", "tant", "ind"):
        c = {"diode": BLACK, "tant": YEL, "ind": GREY}[st]
        for p in P:
            m.box(p["x"], p["y"], p["w"] * .85, p["h"] * (.6 if st != "ind" else .8), .02, .2, TIN)
            m.box((p["x"] + bx) / 2, (p["y"] + by) / 2, max(abs(p["x"] - bx) * .8, p["w"] * .5 if not along_x else .2),
                  max(abs(p["y"] - by) * .8, p["h"] * .5 if along_x else .2), .02, .25, TIN)
        m.box(bx, by, bw, bd, .15, H - .15, c, .12 if st != "ind" else .5, st == "ind")
        s = sp.get("stripe", 0)
        if s:
            q = s * (max(bw, bd) / 2 - (.35 if st == "diode" else .5))
            t = .35 if st == "diode" else .8
            m.box(bx + q, by, t, bd * .97, H - .02, .04, MARK if st == "diode" else BROWN) if along_x else \
                m.box(bx, by - q, bw * .97, t, H - .02, .04, MARK if st == "diode" else BROWN)
        if st == "ind" and sp.get("round"):
            m.cyl(bx, by, min(bw, bd) * .42, H, .15, DARK)
    elif st == "xtal":
        L, W = max(bw, bd), min(bw, bd)
        for w, z0, h, c in ((W, 0, .6, TIN), (W * .86, .6, H - .6, (.55, .55, .54))):
            s = BRepPrimAPI_MakeBox(gp_Pnt(bx - (L - W) / 2 if along_x else bx - w / 2, by - (w / 2 if along_x else (L - W) / 2), z0),
                                    *((L - W, w) if along_x else (w, L - W)), h).Shape()
            for q in (-1, 1):
                a = gp_Pnt(bx + q * (L - W) / 2, by, z0) if along_x else gp_Pnt(bx, by + q * (L - W) / 2, z0)
                s = BRepAlgoAPI_Fuse(s, BRepPrimAPI_MakeCylinder(gp_Ax2(a, gp_Dir(0, 0, 1)), w / 2, h).Shape()).Shape()
            m.add(s, c)
        for p in P:
            m.cyl(p["x"], p["y"], .4, .01, .35, TIN)
    elif st == "relay":
        for p in P:
            m.box((p["x"] + bx + math.copysign(bw / 2, p["x"] - bx)) / 2, p["y"], abs(abs(p["x"] - bx) - bw / 2) + .5, .45, .02, .25, TIN)
        m.box(bx, by, bw, bd, .25, H - .25, WHITE, .3)
        m.box(bx - bw * .36, by + bd * .1, .5, bd * .5, H, .03, DARK)
    elif st == "mcx":  # right-angle connector on the edge, socket looks out of the board
        m.box(bx, by, bw, bd, .3, 5.4, GOLD, .25)
        for sx in (-1, 1):
            for sy in (-1, 1):
                m.cyl(bx + sx * bw * .43, by + sy * bd * .43, .45, -2.4, 2.8, GOLD)
        m.cyl(bx, by, .45, -2.4, 2.8, GOLD)
        m.cyl(bx, by, bw * .44, 5.7, .35, (.55, .40, .12))
        o = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(bx, by + bd / 2 - .1, 3), gp_Dir(0, 1, 0)), 1.9, 4.6).Shape()
        i = BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(bx, by + bd / 2 + 1.5, 3), gp_Dir(0, 1, 0)), 1.45, 4).Shape()
        m.add(BRepAlgoAPI_Cut(o, i).Shape(), GOLD)
        m.cyl(bx, by + bd / 2 + 1, .3, 3, 2.6, GOLD, (0, 1, 0))
    elif st == "zif":
        s = BRepPrimAPI_MakeBox(gp_Pnt(bx - bw / 2, by - bd / 2, m.z(.3, H)), bw, bd, H).Shape()
        for p in P:
            s = BRepAlgoAPI_Cut(s, BRepPrimAPI_MakeBox(gp_Pnt(p["x"] - .45, p["y"] - .9, m.z(H - 2.7, 3.2)), .9, 1.8, 3.2).Shape()).Shape()
        m.add(s, BLUE)
        for p in P:
            m.box(p["x"], p["y"], .5, .3, -2.2, 4, TIN)
            m.box(p["x"], p["y"], .88, 1.78, H - 2.5, 2.7, BLACK)
            m.box(p["x"], p["y"] + .5, .6, .3, H - 2.4, 2.65, GOLD)
        m.cyl(bx - bw / 2 + 2, by, 1.0, H + .3, .3, TIN)
        m.cyl(bx + bw / 2 + 1.2, by - bd / 2 + 2, .7, H * .6, 9, TIN, (0, 0, -1) if u else (0, 0, 1.0))
        m.box(bx + bw / 2 + .6, by - bd / 2 + 2, 1.4, 2.2, H * .4, 2.2, BLUE)
    elif st == "ir":  # receiver lies on the back, legs bent into the holes
        for p in P:
            m.cyl(p["x"], p["y"], .3, -2.2, 2.6, TIN)
            m.box(p["x"], (p["y"] + by + bd / 2 * -1) / 2, .45, abs(p["y"] - (by - bd / 2)), .3, .35, TIN)
        m.box(bx, by, bw, bd, .1, H, BLACK, .3)
        r = min(bw, bd) * .38
        m.add(BRepPrimAPI_MakeSphere(gp_Pnt(bx, by, m.z(H, 0)), r).Shape(), (.16, .13, .16))
    elif st == "trim":
        r = min(bw, bd) / 2
        for p in P:
            m.box((p["x"] + bx) / 2, p["y"], abs(p["x"] - bx), 1.1, .02, .3, TIN)
        m.cyl(bx, by, r, .3, H - .9, GREEN)
        m.cyl(bx, by, r * .55, H - .6, .5, TIN)
        for a in ((1.8, .35), (.35, 1.8)):
            m.box(bx, by, *a, H - .12, .05, DARK)
    elif st == "rgb":
        for p in P:
            m.box(p["x"], p["y"], p["w"] * .8, p["h"] * .8, .02, .3, TIN)
        m.box(bx, by, bw, bd, .15, H, WHITE, .2)
        m.cyl(bx, by, min(bw, bd) * .38, H + .14, .04, (.85, .78, .35))
    elif st == "button":
        for p in P:
            m.box(p["x"], (p["y"] + by + math.copysign(bd / 2, p["y"] - by)) / 2, .7, abs(abs(p["y"] - by) - bd / 2) + .3, .02, .25, TIN)
        m.box(bx, by, bw, bd, .2, 3.1, BLACK, .3)
        m.box(bx, by, bw * .98, bd * .98, 3.3, .3, TIN, .3)
        for sx in (-1, 1):
            for sy in (-1, 1):
                m.cyl(bx + sx * bw * .36, by + sy * bd * .36, .45, 3.6, .15, BLACK)
        m.cyl(bx, by, 1.75, 3.6, H - 3.6, BLACK)
    elif st == "button2":
        for p in P:
            m.box(p["x"], p["y"], p["w"] * .9, .9, .02, .25, TIN)
        m.box(bx, by, bw, bd, .1, H - .8, BLACK, .3)
        m.box(bx, by, bw * .5, bd * .45, H - .7, .9, WHITE, .3)
    elif st == "buzzer":
        s = BRepPrimAPI_MakeBox(gp_Pnt(bx - bw / 2, by - bd / 2, .1), bw, bd, H).Shape()
        f = BRepFilletAPI_MakeFillet(s)
        e = TopExp_Explorer(s, TopAbs_EDGE)
        done = set()
        while e.More():
            ed = topods.Edge(e.Current())
            a = BRepAdaptor_Curve(ed)
            q = a.Value(a.FirstParameter())
            if abs(a.Line().Direction().Z()) > .9 and (round(q.X(), 2), round(q.Y(), 2)) not in done:
                done.add((round(q.X(), 2), round(q.Y(), 2)))
                f.Add(1.6, ed)
            e.Next()
        m.add(BRepAlgoAPI_Cut(f.Shape(), BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(bx, by, H - .5), gp_Dir(0, 0, 1)), .8, 2).Shape()).Shape(), BLACK)
        for p in P:
            m.box(p["x"], p["y"], p["w"] * .9, p["h"] * .9, .02, .3, TIN)
    elif st == "usbc":
        W, L, T, r = bw, bd, 3.2, 1.55

        def tube(w, t, r, l, y0):
            b0 = BRepPrimAPI_MakeBox(gp_Pnt(bx - w / 2 + r, y0, m.z(.05 + (3.2 - t) / 2, t)), w - 2 * r, l, t).Shape()
            for q in (-1, 1):
                b0 = BRepAlgoAPI_Fuse(b0, BRepPrimAPI_MakeCylinder(gp_Ax2(gp_Pnt(bx + q * (w / 2 - r), y0, m.z(.05 + 1.6, 0)), gp_Dir(0, 1, 0)), r, l).Shape()).Shape()
            return b0
        m.add(BRepAlgoAPI_Cut(tube(W, T, 1.6, L, by - L / 2), tube(W - .6, T - .6, 1.3, L - 1, by - L / 2 - 1)).Shape(), TIN)
        m.box(bx, by - .6, W - 2.4, L - 2.2, 1.35, .7, BLACK)
        for p in P:
            m.box(p["x"], p["y"], .6, 1.6, -1.3, 2.4, TIN)
    elif st == "fpc":  # contacts on the left, the flat cable goes in from the right
        for p in P:
            m.box(p["x"] + .5, p["y"], p["w"] + 1, .2, .05, .15, GOLD)
        for q in (-1, 1):
            m.box(bx - .3, by + q * (bd / 2 + .55), 2.2, 1.3, .02, .4, TIN)
        m.box(bx - bw * .22, by, bw * .56, bd, .1, H, (.70, .68, .60), .15)
        m.box(bx + bw * .28, by, bw * .44, bd + .8, .1, H - .3, DARK, .15)
        m.box(bx + bw * .1, by, bw * .75, bd - 2.6, H + .1, .12, (.60, .66, .72))
    elif st == "jst":
        for p in P:
            m.box(p["x"], p["y"], p["w"] * .7, p["h"], .02, .3, TIN)
        s = BRepPrimAPI_MakeBox(gp_Pnt(bx - bw / 2, by - bd / 2, .1), bw, bd, H).Shape()
        s = BRepAlgoAPI_Cut(s, BRepPrimAPI_MakeBox(gp_Pnt(bx - bw / 2 + .9, by - bd / 2 + 1.5, .9), bw - 1.8, bd, H - 1.6).Shape()).Shape()
        m.add(s, WHITE)
        for p in P:
            m.box(p["x"], by, .5, bd - 1.5, H * .45, .5, TIN)
        for q in (-1, 1):
            m.box(bx + q * (bw / 2 + .35), by, .9, bd * .6, .02, .35, TIN)
    else:
        raise ValueError(st)
    m.save(os.path.join(os.environ["MODELS_OUT"], sp["name"] + ".step"))


bad = 0
for sp in json.load(open(os.environ["MODELS_SPEC"])):
    try:
        make(sp)
    except Exception as e:
        bad += 1
        print("FAILED", sp["name"], repr(e))
print("MODELS DONE, failed:", bad)
