#!/usr/bin/env python3
"""box_inch.step を作る (1 x 2 x 3 inch の直方体、ISO 10303-21 / AP214)。

OpenCASCADE に書かせず規格の実体を直接並べてある。変換ツールの読み手と同じ
ライブラリで書いたファイルだけで検証すると、共通の誤解を見逃すため。
"""
import itertools, sys
L = (1.0, 2.0, 3.0)
out, n = [], 0
def e(s):
    global n
    n += 1
    out.append("#%d=%s;" % (n, s))
    return "#%d" % n
def r(v): return ("%.6f" % v).rstrip("0")
def pt(p): return e("CARTESIAN_POINT('',(%s))" % ",".join(map(r, p)))
def dr(p): return e("DIRECTION('',(%s))" % ",".join(map(r, p)))
ac = e("APPLICATION_CONTEXT('automotive design')")
e("APPLICATION_PROTOCOL_DEFINITION('international standard','automotive_design',2000,%s)" % ac)
pc = e("PRODUCT_CONTEXT('',%s,'mechanical')" % ac)
pr = e("PRODUCT('Inch Box','Inch Box','',(%s))" % pc)
pf = e("PRODUCT_DEFINITION_FORMATION('','',%s)" % pr)
pd = e("PRODUCT_DEFINITION('design','',%s,%s)" % (pf, e("PRODUCT_DEFINITION_CONTEXT('part definition',%s,'design')" % ac)))
ps = e("PRODUCT_DEFINITION_SHAPE('','',%s)" % pd)
de = e("DIMENSIONAL_EXPONENTS(1.,0.,0.,0.,0.,0.,0.)")
mm = e("(LENGTH_UNIT()NAMED_UNIT(*)SI_UNIT(.MILLI.,.METRE.))")
lm = e("LENGTH_MEASURE_WITH_UNIT(LENGTH_MEASURE(25.4),%s)" % mm)
inch = e("(CONVERSION_BASED_UNIT('INCH',%s)LENGTH_UNIT()NAMED_UNIT(%s))" % (lm, de))
rad = e("(NAMED_UNIT(*)PLANE_ANGLE_UNIT()SI_UNIT($,.RADIAN.))")
sr = e("(NAMED_UNIT(*)SI_UNIT($,.STERADIAN.)SOLID_ANGLE_UNIT())")
un = e("UNCERTAINTY_MEASURE_WITH_UNIT(LENGTH_MEASURE(1.E-6),%s,'','')" % inch)
ctx = e("(GEOMETRIC_REPRESENTATION_CONTEXT(3)GLOBAL_UNCERTAINTY_ASSIGNED_CONTEXT((%s))"
        "GLOBAL_UNIT_ASSIGNED_CONTEXT((%s,%s,%s))REPRESENTATION_CONTEXT('',''))" % (un, inch, rad, sr))
P = {c: tuple(c[i] * L[i] for i in range(3)) for c in itertools.product((0, 1), repeat=3)}
V = {c: e("VERTEX_POINT('',%s)" % pt(P[c])) for c in P}
E = {}
for c in P:
    for a in range(3):
        if c[a] == 0:
            d = tuple(int(i == a) for i in range(3))
            q = tuple(1 if i == a else c[i] for i in range(3))
            ln = e("LINE('',%s,%s)" % (pt(P[c]), e("VECTOR('',%s,1.)" % dr(d))))
            E[(c, q)] = e("EDGE_CURVE('',%s,%s,%s,.T.)" % (V[c], V[q], ln))
faces = []
for a in range(3):
    for s in (0, 1):
        u, v = (a + 1) % 3, (a + 2) % 3
        loop = [(0, 0), (1, 0), (1, 1), (0, 1)]
        if s == 0: loop.reverse()
        cs = []
        for i, j in loop:
            c = [0, 0, 0]; c[a] = s; c[u] = i; c[v] = j
            cs.append(tuple(c))
        oe = []
        for k in range(4):
            p, q = cs[k], cs[(k + 1) % 4]
            f = (p, q) in E
            oe.append(e("ORIENTED_EDGE('',*,*,%s,%s)" % (E[(p, q)] if f else E[(q, p)], ".T." if f else ".F.")))
        nrm = tuple((1 if s else -1) if i == a else 0 for i in range(3))
        ref = tuple(int(i == u) for i in range(3))
        pl = e("PLANE('',%s)" % e("AXIS2_PLACEMENT_3D('',%s,%s,%s)" % (pt(P[cs[0]]), dr(nrm), dr(ref))))
        b = e("FACE_OUTER_BOUND('',%s,.T.)" % e("EDGE_LOOP('',(%s))" % ",".join(oe)))
        faces.append(e("ADVANCED_FACE('',(%s),%s,.T.)" % (b, pl)))
br = e("MANIFOLD_SOLID_BREP('',%s)" % e("CLOSED_SHELL('',(%s))" % ",".join(faces)))
ax = e("AXIS2_PLACEMENT_3D('',%s,%s,%s)" % (pt((0, 0, 0)), dr((0, 0, 1)), dr((1, 0, 0))))
sh = e("ADVANCED_BREP_SHAPE_REPRESENTATION('',(%s,%s),%s)" % (ax, br, ctx))
e("SHAPE_DEFINITION_REPRESENTATION(%s,%s)" % (ps, sh))
# 立体全体を赤にする
rgb = e("COLOUR_RGB('',1.,0.,0.)")
fa = e("FILL_AREA_STYLE('',(%s))" % e("FILL_AREA_STYLE_COLOUR('',%s)" % rgb))
side = e("SURFACE_SIDE_STYLE('',(%s))" % e("SURFACE_STYLE_FILL_AREA(%s)" % fa))
psa = e("PRESENTATION_STYLE_ASSIGNMENT((%s))" % e("SURFACE_STYLE_USAGE(.BOTH.,%s)" % side))
e("MECHANICAL_DESIGN_GEOMETRIC_PRESENTATION_REPRESENTATION('',(%s),%s)"
  % (e("STYLED_ITEM('color',(%s),%s)" % (psa, br)), ctx))
open(sys.argv[1], "w", newline="\n").write(
    "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION((''),'2;1');\n"
    "FILE_NAME('box_inch.step','2026-12-22T00:00:00',(''),(''),'','','');\n"
    "FILE_SCHEMA(('AUTOMOTIVE_DESIGN { 1 0 10303 214 1 1 1 1 }'));\nENDSEC;\nDATA;\n"
    + "\n".join(out) + "\nENDSEC;\nEND-ISO-10303-21;\n")
