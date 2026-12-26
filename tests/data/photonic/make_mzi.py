#!/usr/bin/env python3
"""実際の設計ツールが書いた MZI (レイアウトとネットリスト)。

    pip install gdsfactory
    python3 make_mzi.py        # mzi.gds / mzi.yml と、KLayout が測った面積を出す
"""
import json
import os

import gdsfactory as gf
import klayout.db as db
import yaml

here = os.path.dirname(os.path.abspath(__file__))
gf.gpdk.PDK.activate()
c = gf.components.mzi(delta_length=10)
c.write_gds(os.path.join(here, "mzi.gds"))
net = json.loads(json.dumps(c.get_netlist(), default=str))
with open(os.path.join(here, "mzi.yml"), "w") as f:
    f.write(yaml.safe_dump(net, sort_keys=False))

ly = db.Layout()
ly.read(os.path.join(here, "mzi.gds"))
r = db.Region(ly.top_cell().begin_shapes_rec(ly.layer(1, 0)))
print(ly.top_cell().name, r.count(), sum(p.area() for p in r.each()) * ly.dbu ** 2)
