// PcbBoard.cpp — 基板 → 直方体
#include "PcbBoard.h"
#include "GdsGeometry.h"

#include <QSet>

#include <algorithm>
#include <cmath>

using namespace ofd;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr int    kMaxUnits = 200000;

GdsPolygon toPolygon(const QVector<QPointF> &pts)
{
    GdsPolygon p;
    for (const QPointF &q : pts) { p.x_m << q.x(); p.y_m << q.y(); }
    return p;
}

double area2(const QVector<QPointF> &p)
{
    double s = 0;
    for (int i = 0; i < p.size(); ++i) {
        const QPointF &a = p[i], &b = p[(i + 1) % p.size()];
        s += a.x() * b.y() - b.x() * a.y();
    }
    return s;
}

} // namespace

void PcbBoard::layoutStackup()
{
    double z = 0;
    for (int i = copper.size() - 1; i >= 0; --i) {
        copper[i].z0_m = z;
        z += copper[i].thick_m;
        copper[i].z1_m = z;
        if (i > 0 && i - 1 < dielectric.size()) {
            dielectric[i - 1].z0_m = z;
            z += dielectric[i - 1].thick_m;
            dielectric[i - 1].z1_m = z;
        }
    }
}

double PcbBoard::totalThickness() const
{
    return copper.isEmpty() ? 0.0 : copper.first().z1_m;
}

QVector<QVector<QPointF>> ofd::chainLoops(QVector<QVector<QPointF>> parts,
                                          double tol, int *open)
{
    QVector<QVector<QPointF>> loops;
    int left = 0;
    auto near = [tol](const QPointF &a, const QPointF &b) {
        return std::hypot(a.x() - b.x(), a.y() - b.y()) <= tol;
    };
    while (!parts.isEmpty()) {
        QVector<QPointF> cur = parts.takeFirst();
        if (cur.size() < 2) continue;
        while (!near(cur.first(), cur.last())) {
            int hit = -1;
            bool rev = false;
            for (int i = 0; i < parts.size() && hit < 0; ++i) {
                if (near(parts[i].first(), cur.last())) hit = i;
                else if (near(parts[i].last(), cur.last())) { hit = i; rev = true; }
            }
            if (hit < 0) break;
            QVector<QPointF> n = parts.takeAt(hit);
            if (rev) std::reverse(n.begin(), n.end());
            for (int k = 1; k < n.size(); ++k) cur << n[k];
        }
        if (cur.size() >= 4 && near(cur.first(), cur.last())) {
            cur.removeLast();
            loops << cur;
        } else {
            ++left;
        }
    }
    // 外形 = 最も広い輪郭
    std::stable_sort(loops.begin(), loops.end(),
                     [](const QVector<QPointF> &a, const QVector<QPointF> &b) {
                         return std::fabs(area2(a)) > std::fabs(area2(b));
                     });
    if (open) *open = left;
    return loops;
}

PcbGeometry ofd::pcbToGeometry(const PcbBoard &b, const PcbConvertOptions &o)
{
    PcbGeometry g;
    if (b.copper.isEmpty()) {
        g.error = QStringLiteral("no copper layer");
        return g;
    }
    const QSet<QString> nets(o.nets.cbegin(), o.nets.cend());
    auto wanted = [&](const QString &n) { return nets.isEmpty() || nets.contains(n); };
    auto addBox = [&](double x0, double x1, double y0, double y1, double z0,
                      double z1, int mat, const QString &name) {
        Geometry u;
        u.shape = 1;
        u.materialId = mat;
        u.g[0] = x0; u.g[1] = x1; u.g[2] = y0; u.g[3] = y1; u.g[4] = z0; u.g[5] = z1;
        u.name = name;
        g.units.push_back(u);
    };

    // 誘電体を先に置く (後の形状が優先されるので、導体が上書きする)
    if (o.dielectric && !b.outline.isEmpty()) {
        // 外形と切り抜きを 1 本の輪郭にする (行きと帰りの橋は偶奇で打ち消す)
        QVector<QPointF> all = b.outline.first();
        if (area2(all) < 0) std::reverse(all.begin(), all.end());
        all << all.first();
        const QPointF home = all.first();
        for (int i = 1; i < b.outline.size(); ++i) {
            QVector<QPointF> h = b.outline[i];
            if (area2(h) > 0) std::reverse(h.begin(), h.end());
            for (const QPointF &q : h) all << q;
            all << h.first() << home;
        }
        const GdsDecompose d = decomposePolygon(toPolygon(all), o.step_m);
        if (!d.manhattan) ++g.slanted;
        for (const PcbDielectric &l : b.dielectric) {
            if (!(l.thick_m > 0)) continue;
            Material m;
            m.name = l.name;
            m.epsr = l.epsr;
            // tanδ = σ / (ω ε0 εr)。指定の周波数で一致させる
            m.esgm = 2 * kPi * o.freq_Hz * 8.8541878128e-12 * l.epsr * l.tand;
            int id = -1;                 // 同じ物性の層は 1 つの材料にまとめる
            for (int k = 0; k < g.materials.size(); ++k)
                if (g.materials[k].epsr == m.epsr && g.materials[k].esgm == m.esgm)
                    id = k;
            if (id < 0) { id = g.materials.size(); g.materials << m; }
            for (const GdsRect &r : d.rects) {
                addBox(r.x0, r.x1, r.y0, r.y1, l.z0_m, l.z1_m,
                       o.firstMaterialId + id, l.name);
                ++g.dielectricBoxes;
            }
        }
    }
    // 厚み 0 の面にするときの高さ = 誘電体と接する側
    auto zRange = [&](int layer) {
        const PcbCopperLayer &c = b.copper[layer];
        if (!o.flatCopper) return qMakePair(c.z0_m, c.z1_m);
        const double z = layer == 0 ? c.z0_m : c.z1_m;
        return qMakePair(z, z);
    };
    for (const PcbShape &s : b.shapes) {
        if (!wanted(s.net) || s.layer < 0 || s.layer >= b.copper.size()) continue;
        const GdsDecompose d = decomposePolygon(s.poly, o.step_m);
        if (!d.valid) continue;
        if (!d.manhattan) ++g.slanted;
        const auto z = zRange(s.layer);
        const QString name = b.copper[s.layer].name
                             + (s.net.isEmpty() ? QString() : QLatin1Char(' ') + s.net);
        for (const GdsRect &r : d.rects) {
            addBox(r.x0, r.x1, r.y0, r.y1, z.first, z.second, 1, name);
            ++g.copperBoxes;
        }
        if (g.units.size() > kMaxUnits) {
            g.error = QStringLiteral("more than %1 boxes").arg(kMaxUnits);
            g.units.clear();
            return g;
        }
    }
    if (o.vias) {
        for (const PcbVia &v : b.vias) {
            if (!wanted(v.net) || v.top < 0 || v.bottom >= b.copper.size()) continue;
            // 円柱は PEEC の棒に写せないので、断面積の等しい角柱にする
            const double h = 0.25 * std::sqrt(kPi) * v.drill_m;
            addBox(v.x_m - h, v.x_m + h, v.y_m - h, v.y_m + h,
                   zRange(v.bottom).first, zRange(v.top).second, 1,
                   QStringLiteral("via")
                       + (v.net.isEmpty() ? QString() : QLatin1Char(' ') + v.net));
            ++g.viaBoxes;
        }
    }
    if (g.copperBoxes + g.viaBoxes == 0)
        g.error = QStringLiteral("no copper on the selected nets");
    return g;
}
