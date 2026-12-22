#!/usr/bin/env python3
"""基板の取り込みの検証用ファイルを KiCad (pcbnew) に書かせる。

    python3 make_board.py       # board.kicad_pcb を作り、導体の面積を出す
    kicad-cli pcb export gerbers -l F.Cu,In1.Cu,In2.Cu,B.Cu,Edge.Cuts -o gerber board.kicad_pcb
    kicad-cli pcb export drill -o gerber/ board.kicad_pcb

読み手とは独立な書き手・面積計算を使うため、期待値は tests/test_circuit_files.cpp
に KiCad の出力を写してある (KiCad 7.0.11 で作成)。
"""
import os

import pcbnew as k

here = os.path.dirname(os.path.abspath(__file__))
b = k.BOARD()
b.SetCopperLayerCount(4)
mm = k.FromMM
P = lambda x, y: k.VECTOR2I(mm(x), mm(y))
nets = {}
for n in ("GND", "SIG", "VCC"):
    nets[n] = k.NETINFO_ITEM(b, n)
    b.Add(nets[n])

# 外形 30 x 20 mm、右上の角を丸め、中に四角い切り抜き
def edge(kind, *pts):
    s = k.PCB_SHAPE(b, kind)
    s.SetLayer(k.Edge_Cuts)
    s.SetWidth(mm(0.1))
    if kind == k.SHAPE_T_ARC:
        s.SetArcGeometry(*pts)
    else:
        s.SetStart(pts[0])
        s.SetEnd(pts[1])
    b.Add(s)

import math
c = 5 * math.sqrt(0.5)
edge(k.SHAPE_T_SEGMENT, P(100, 100), P(125, 100))
edge(k.SHAPE_T_ARC, P(125, 100), P(125 + c, 105 - c), P(130, 105))
edge(k.SHAPE_T_SEGMENT, P(130, 105), P(130, 120))
edge(k.SHAPE_T_SEGMENT, P(130, 120), P(100, 120))
edge(k.SHAPE_T_SEGMENT, P(100, 120), P(100, 100))
edge(k.SHAPE_T_RECT, P(120, 110), P(124, 114))

def track(net, layer, w, *pts):
    for p, q in zip(pts, pts[1:]):
        t = k.PCB_TRACK(b)
        t.SetStart(p); t.SetEnd(q); t.SetWidth(mm(w)); t.SetLayer(layer)
        t.SetNet(nets[net])
        b.Add(t)

track("SIG", k.F_Cu, 0.3, P(105, 105), P(112, 105), P(116, 109))   # 横 + 45°
a = k.PCB_ARC(b)
a.SetStart(P(116, 116)); a.SetMid(P(116 - 2 + c * .4, 116 + c * .4)); a.SetEnd(P(114, 118))
a.SetWidth(mm(0.4)); a.SetLayer(k.B_Cu); a.SetNet(nets["VCC"])
b.Add(a)

def via(net, x, y, l0=k.F_Cu, l1=k.B_Cu, kind=k.VIATYPE_THROUGH):
    v = k.PCB_VIA(b)
    v.SetViaType(kind)
    v.SetPosition(P(x, y)); v.SetDrill(mm(0.3)); v.SetWidth(mm(0.6))
    v.SetLayerPair(l0, l1); v.SetNet(nets[net])
    b.Add(v)

via("SIG", 116, 109)
via("GND", 104, 116)
via("VCC", 108, 116, k.F_Cu, k.In2_Cu, k.VIATYPE_BLIND_BURIED)

# 30° 回した部品: 四角・長円・丸スルーホール・ずらした穴
fp = k.FOOTPRINT(b)
fp.SetReference("U1")
fp.SetPosition(P(110, 111))
def pad(num, net, shape, x, y, w, h, drill=0):
    q = k.PAD(fp)
    q.SetNumber(num); q.SetShape(shape); q.SetSize(k.VECTOR2I(mm(w), mm(h)))
    if drill:
        q.SetAttribute(k.PAD_ATTRIB_PTH); q.SetLayerSet(q.PTHMask())
        q.SetDrillSize(k.VECTOR2I(mm(drill), mm(drill)))
    else:
        q.SetAttribute(k.PAD_ATTRIB_SMD); q.SetLayerSet(q.SMDMask())
    q.SetPos0(P(x, y)); q.SetPosition(P(110 + x, 111 + y)); q.SetNet(nets[net])
    fp.Add(q)
pad("1", "SIG", k.PAD_SHAPE_RECT, -2, 0, 1.5, 0.8)
pad("2", "VCC", k.PAD_SHAPE_OVAL, 2, 0, 1.6, 0.9)
pad("3", "GND", k.PAD_SHAPE_CIRCLE, 0, 2.5, 1.6, 1.6, 0.8)
b.Add(fp)
fp.SetOrientationDegrees(30)

# In1 全面の GND ベタ (ビアの逃げと切り抜きを KiCad に計算させる)
z = k.ZONE(b)
z.SetLayer(k.In1_Cu)
z.SetNet(nets["GND"])
z.SetPadConnection(k.ZONE_CONNECTION_FULL)
z.SetLocalClearance(mm(0.3))
o = z.Outline()
o.NewOutline()
for x, y in ((101, 101), (129, 101), (129, 119), (101, 119)):
    o.Append(mm(x), mm(y))
b.Add(z)
path = os.path.join(here, "board.kicad_pcb")
k.SaveBoard(path, b)
b = k.LoadBoard(path)          # 塗りの計算は読み直した基板でないと落ちる
k.ZONE_FILLER(b).Fill(b.Zones())
k.SaveBoard(path, b)


def report(path):
    names = ["all"] + [str(n) for n in k.LoadBoard(path).GetNetsByName() if str(n)]
    for net in names:
        b = k.LoadBoard(path)              # ほかのネットを消してから測る
        if net != "all":
            for it in list(b.GetTracks()) + list(b.Zones()):
                if it.GetNetname() != net:
                    b.Delete(it)
            for f in b.GetFootprints():
                for p in list(f.Pads()):
                    if p.GetNetname() != net:
                        f.Delete(p)
        out = {}
        b.GetDesignSettings().m_MaxError = mm(0.0005)   # 既定の円の近似は 5 um と粗い
        for lay in b.GetEnabledLayers().CuStack():
            s = k.SHAPE_POLY_SET()
            b.ConvertBrdLayerToPolygonalContours(lay, s)
            s.Simplify(k.SHAPE_POLY_SET.PM_FAST)
            out[b.GetLayerName(lay)] = round(s.Area() * 1e-12, 5)
        print(net, out)
    e = k.SHAPE_POLY_SET()
    b.GetBoardPolygonOutlines(e)
    print("outline mm2", round(e.Area() * 1e-12, 5))


if __name__ == "__main__":
    import sys
    report(sys.argv[1] if len(sys.argv) > 1 else path)
