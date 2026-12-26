// StrokePath.h — 幅のある折れ線を 1 つの多角形にする
// (GDSII の PATH、基板の配線・弧)。角は留め継ぎ (miter) でつなぐ。
#pragma once
#include <QPointF>
#include <QVector>

#include <cmath>

namespace ofd {

enum class StrokeCap { Flat, Round, Square };

// pts の両側へ halfWidth ずつ広げる。extBegin / extEnd は端の延長 (Flat の
// ときだけ使う)。同じ点の連続は 1 点にまとめる。作れなければ空
inline QVector<QPointF> strokePath(const QVector<QPointF> &in, double hw,
                                   StrokeCap cap, double extBegin = 0.0,
                                   double extEnd = 0.0, int roundSteps = 8)
{
    QVector<QPointF> p, left, right;
    for (const QPointF &q : in)
        if (p.isEmpty() || std::hypot(q.x() - p.last().x(), q.y() - p.last().y())
                               > 1e-12)
            p.push_back(q);
    if (!(hw > 0.0) || p.size() < 2) return {};
    const int n = p.size();
    auto unit = [&](int i) {      // 線分 i → i+1 の向き
        const QPointF d = p[i + 1] - p[i];
        return d / std::hypot(d.x(), d.y());
    };
    if (cap == StrokeCap::Square) { extBegin = extEnd = hw; }
    if (cap == StrokeCap::Round) { extBegin = extEnd = 0.0; }
    const QPointF u0 = unit(0), u1 = unit(n - 2);
    p[0] -= u0 * extBegin;
    p[n - 1] += u1 * extEnd;
    auto normal = [](const QPointF &u) { return QPointF(-u.y(), u.x()); };
    left << p[0] + normal(u0) * hw;
    right << p[0] - normal(u0) * hw;
    for (int i = 1; i + 1 < n; ++i) {
        const QPointF a = unit(i - 1), b = unit(i);
        const QPointF na = normal(a), nb = normal(b);
        const double c = a.x() * b.x() + a.y() * b.y();
        if (c > -1e-9) {                      // 90° 以下の曲がり: 留め継ぎ
            const QPointF m = (na + nb) * (hw / (1.0 + c));
            left << p[i] + m;
            right << p[i] - m;
        } else {                              // 鋭い折り返し: 角を落とす
            left << p[i] + na * hw << p[i] + nb * hw;
            right << p[i] - na * hw << p[i] - nb * hw;
        }
    }
    left << p[n - 1] + normal(u1) * hw;
    right << p[n - 1] - normal(u1) * hw;
    constexpr double kPi = 3.14159265358979323846;
    auto fan = [&](QVector<QPointF> &out, const QPointF &c, const QPointF &from) {
        for (int k = 1; k < roundSteps; ++k) {     // from から時計回りに半周
            const double t = -kPi * k / roundSteps;
            out << c + QPointF(from.x() * std::cos(t) - from.y() * std::sin(t),
                               from.x() * std::sin(t) + from.y() * std::cos(t));
        }
    };
    QVector<QPointF> out = left;
    if (cap == StrokeCap::Round) fan(out, p[n - 1], normal(u1) * hw);
    for (int i = right.size() - 1; i >= 0; --i) out << right[i];
    if (cap == StrokeCap::Round) fan(out, p[0], normal(u0) * -hw);
    return out;
}

} // namespace ofd
