// LoadPlacement.h — 直列の R / L / C を FDTD の負荷 (load 行) として格子に置く
//
// カーネル (OpenFDTD sol/input2.c, eload.c) の load の性質:
//   - 1 つの load は 1 つのセル辺を占め、そこにあった導体を置き換える
//   - 同じ辺に 2 つ置くと合成されず、片方しか効かない
//   → 直列回路は、同じ線上の連続したセルに 1 つずつ置いて作る
//   - L はセルの容量 C0 = ε0·ds/dl と並列になる。1/(L·C0) が時間刻みに対して
//     大きいと発散するので、置ける L に下限がある
#ifndef OFD_CORE_LOADPLACEMENT_H
#define OFD_CORE_LOADPLACEMENT_H

#include <QString>
#include <QVector>

#include "Material.h"

namespace ofd {

class Project;

struct SeriesLoadPlacement {
    QVector<Load> loads;   // 格子に合わせた座標。空なら reason に理由
    QString       reason;
};

// (x, y, z) に最も近いセルから dir の + 向きに、0 でない素子を R, L, C の順に置く
SeriesLoadPlacement placeSeriesLoads(const Project &p, QChar dir, double x, double y,
                                     double z, double r_ohm, double l_H, double c_F);

} // namespace ofd

#endif // OFD_CORE_LOADPLACEMENT_H
