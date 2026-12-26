// LoadPlacement.cpp — 直列の R / L / C を FDTD の負荷として格子に置く (実装)
#include "LoadPlacement.h"

#include "Project.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace ofd {

namespace {

const double kEps0 = 8.8541878128e-12;

QVector<double> meshNodes(const MeshAxis &m)
{
    QVector<double> n;
    for (int s = 0; s < m.divs.size(); ++s)
        for (int i = 0; i < m.divs[s]; ++i)
            n << m.nodes[s] + (m.nodes[s + 1] - m.nodes[s]) * i / m.divs[s];
    n << m.nodes.last();
    return n;
}

// 辺の番号: 向きの軸はセル番号、ほかの 2 軸は節点番号 (カーネルの getindex と同じ)
std::array<int, 3> edgeAt(const QVector<double> n[3], int axis, const double p[3])
{
    std::array<int, 3> at{ 0, 0, 0 };
    for (int a = 0; a < 3; ++a) {
        double best = 1e308;
        const int count = int(n[a].size()) - (a == axis ? 1 : 0);
        for (int i = 0; i < count; ++i) {
            const double c = a == axis ? 0.5 * (n[a][i] + n[a][i + 1]) : n[a][i];
            if (std::fabs(p[a] - c) < best) { best = std::fabs(p[a] - c); at[a] = i; }
        }
    }
    return at;
}

} // namespace

SeriesLoadPlacement placeSeriesLoads(const Project &p, QChar dir, double x, double y,
                                     double z, double r_ohm, double l_H, double c_F)
{
    SeriesLoadPlacement out;
    auto fail = [&](const QString &why) { out.loads.clear(); out.reason = why; return out; };

    const int axis = QStringLiteral("XYZ").indexOf(dir.toUpper());
    if (axis < 0) return fail(QStringLiteral("向きは X / Y / Z のどれかです"));
    struct Part { QChar kind; double value; };
    QVector<Part> parts;
    for (const Part &q : { Part{ 'R', r_ohm }, Part{ 'L', l_H }, Part{ 'C', c_F } }) {
        if (!std::isfinite(q.value) || q.value < 0)
            return fail(QStringLiteral("%1 の値が正しくありません").arg(q.kind));
        if (q.value > 0) parts << q;
    }
    if (parts.isEmpty()) return fail(QStringLiteral("R・L・C がどれも 0 です"));

    QVector<double> n[3];
    const double at[3] = { x, y, z };
    for (int a = 0; a < 3; ++a) {
        if (!p.mesh(a).isValid()) return fail(QStringLiteral("メッシュが設定されていません"));
        n[a] = meshNodes(p.mesh(a));
        if (!(at[a] >= n[a].first() && at[a] <= n[a].last()))
            return fail(QStringLiteral("位置が解析領域の外です (%1)").arg(QChar('X' + a)));
    }
    const std::array<int, 3> e = edgeAt(n, axis, at);
    // 境界の上の辺は、カーネルが双対セルの幅を配列の外から読む
    for (int a = 0; a < 3; ++a)
        if (a != axis && (e[a] == 0 || e[a] == n[a].size() - 1))
            return fail(QStringLiteral("解析領域の境界の上には置けません (%1)")
                            .arg(QChar('X' + a)));
    if (e[axis] + parts.size() > n[axis].size() - 1)
        return fail(QStringLiteral("%1 方向に連続した %2 セルが要りますが、解析領域からはみ出します")
                        .arg(QChar('X' + axis)).arg(parts.size()));

    // 既にある load / feed と同じ辺に重ねると、どちらかが効かなくなる
    auto used = [&](QChar d, double px, double py, double pz) {
        const int a = QStringLiteral("XYZ").indexOf(d.toUpper());
        if (a != axis) return false;
        const double q[3] = { px, py, pz };
        const std::array<int, 3> o = edgeAt(n, a, q);
        for (int b = 0; b < 3; ++b)
            if (b != axis && o[b] != e[b]) return false;
        return o[axis] >= e[axis] && o[axis] < e[axis] + parts.size();
    };
    for (const Load &l : p.loads())
        if (used(l.dir, l.x, l.y, l.z))
            return fail(QStringLiteral("その場所には既に負荷があります。重ねると片方しか効きません"));
    for (const Feed &f : p.feeds())
        if (used(f.dir, f.x, f.y, f.z))
            return fail(QStringLiteral("その場所には給電点があります"));

    const double dtc = p.courantDt();
    const double dt = p.general().dt > 0 ? p.general().dt : dtc;
    const int u = (axis + 1) % 3, v = (axis + 2) % 3;
    const double ds = 0.25 * (n[u][e[u] + 1] - n[u][e[u] - 1]) * (n[v][e[v] + 1] - n[v][e[v] - 1]);
    for (int i = 0; i < parts.size(); ++i) {
        const int k = e[axis] + i;
        if (parts[i].kind == 'L') {
            // 安定の十分条件は dt²/(L·C0) ≤ 4(1 − (dt/dt_CFL)²)。CFL の上限で使うと
            // 0 になるが、実カーネルでは立方体セルで dt²/C0 の約 0.55 倍、縦横比 3 の
            // セルで 0.7〜1.0 倍から安定だったので、1.5 倍を下限にする
            const double base = dt * dt * (n[axis][k + 1] - n[axis][k]) / (kEps0 * ds);
            const double k2 = dtc > 0 ? std::min(1.0, dt * dt / (dtc * dtc)) : 1.0;
            const double lmin = base * std::min(1.5, k2 < 1.0 ? 0.25 / (1.0 - k2) : 1.5);
            if (parts[i].value < lmin)
                return fail(QStringLiteral(
                    "L = %1 nH は小さすぎて FDTD が発散します (この格子では %2 nH 以上)。"
                    "L を空にするか、時間刻みを小さくしてください")
                        .arg(parts[i].value * 1e9, 0, 'g', 3).arg(lmin * 1e9, 0, 'g', 3));
        }
        double c[3];
        for (int a = 0; a < 3; ++a)
            c[a] = a == axis ? 0.5 * (n[a][k] + n[a][k + 1]) : n[a][e[a]];
        Load l;
        l.dir = QChar('X' + axis);
        l.x = c[0]; l.y = c[1]; l.z = c[2];
        l.kind = parts[i].kind;
        l.value = parts[i].value;
        out.loads << l;
    }
    return out;
}

} // namespace ofd
