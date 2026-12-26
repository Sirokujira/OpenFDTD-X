#!/usr/bin/env python3
"""GDS の階層とパスの検証用ファイルを KLayout に書かせる。

    pip install klayout
    python3 make_layout.py        # hier.gds と、KLayout が測った面積を出す

このリポジトリの読み手とは独立な書き手・面積計算を使うため、期待値は
tests/test_circuit_files.cpp に KLayout の出力を写してある。
"""
import os

import klayout.db as db

ly = db.Layout()
ly.dbu = 0.001
top, mid, leaf = (ly.create_cell(n) for n in ("TOP", "MID", "LEAF"))
si, metal, pins = ly.layer(1, 0), ly.layer(41, 0), ly.layer(1, 10)
um = 1000

# L 字 (反転と回転の取り違えが外形に出る)
leaf.shapes(si).insert(db.Polygon([db.Point(0, 0), db.Point(0, 3 * um),
                                   db.Point(1 * um, 3 * um), db.Point(1 * um, 1 * um),
                                   db.Point(2 * um, 1 * um), db.Point(2 * um, 0)]))
leaf.shapes(pins).insert(db.Box(0, 0, 100, 100))
# 回転・反転・拡大した配置と、2 x 3 の斜めの配列
mid.insert(db.CellInstArray(leaf.cell_index(), db.Trans(1, False, 10 * um, 0)))
mid.insert(db.CellInstArray(leaf.cell_index(), db.Trans(0, True, 20 * um, 0)))
mid.insert(db.CellInstArray(leaf.cell_index(),
                            db.ICplxTrans(2.0, 30.0, True, 40 * um, 5 * um)))
top.insert(db.CellInstArray(mid.cell_index(), db.Trans(1, True, 0, 0),
                            db.Vector(60 * um, 0), db.Vector(5 * um, 70 * um), 2, 3))
# パス: 端の形 4 種 (平ら / 丸 / 半幅延長 / 任意延長) と 90°・45° の曲がり
pts = [db.Point(0, -20 * um), db.Point(10 * um, -20 * um),
       db.Point(10 * um, -30 * um), db.Point(20 * um, -40 * um)]
for i, (b, e, rnd) in enumerate([(0, 0, False), (250, 250, True), (250, 250, False),
                                 (100, 700, False)]):
    top.shapes(metal).insert(db.Path(pts, 500, b, e, rnd).moved(i * 30 * um, 0))
top.shapes(metal).insert(db.Text("label", db.Trans(0, 0)))

here = os.path.dirname(os.path.abspath(__file__))
opt = db.SaveLayoutOptions()
opt.format = "GDS2"
opt.gds2_write_timestamps = False
ly.write(os.path.join(here, "hier.gds"), opt)

back = db.Layout()
back.read(os.path.join(here, "hier.gds"))
for li in back.layer_indexes():
    r = db.Region(back.top_cell().begin_shapes_rec(li))
    n, a, b = r.count(), sum(p.area() for p in r.each()) * 1e-6, r.bbox()
    print(back.get_info(li), n, "polygons, area", round(a, 6), "um2, bbox",
          b.left, b.bottom, b.right, b.top)
# 点が入っているかを格子で数える (外形だけでなく向きを見る)
r = db.Region(back.top_cell().begin_shapes_rec(back.layer(1, 0))).merged()
box = r.bbox()
probe = db.Region()
n = 0
for i in range(60):
    for j in range(60):
        x = box.left + (2 * i + 1) * box.width() // 120
        y = box.bottom + (2 * j + 1) * box.height() // 120
        probe.insert(db.Box(x, y, x + 1, y + 1))
print("probe hits", probe.inside(r).count())
