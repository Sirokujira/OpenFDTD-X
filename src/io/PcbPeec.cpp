// PcbPeec.cpp — 基板 → 端点を共有する PEEC の導体網
#include "PcbPeec.h"

#include <QHash>
#include <QSet>
#include <QTextStream>

#include <algorithm>
#include <array>
#include <cmath>
#include <functional>
#include <utility>

using namespace ofd;

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kJoin = 1e-6;       // これより近い点は同じ点とみなす [m]

double dist(const QPointF &a, const QPointF &b)
{
    return std::hypot(a.x() - b.x(), a.y() - b.y());
}

bool inPoly(const GdsPolygon &p, const QPointF &q)
{
    bool in = false;
    const int n = p.x_m.size();
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((p.y_m[i] > q.y()) != (p.y_m[j] > q.y())
            && q.x() < p.x_m[i] + (q.y() - p.y_m[i]) * (p.x_m[j] - p.x_m[i])
                                      / (p.y_m[j] - p.y_m[i]))
            in = !in;
    return in;
}

// 面の輪郭。何度も点を調べるので外接箱を持つ
struct Area {
    const GdsPolygon *p = nullptr;
    double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
    explicit Area(const GdsPolygon *g = nullptr) : p(g)
    {
        if (!g) return;
        for (double v : g->x_m) { x0 = qMin(x0, v); x1 = qMax(x1, v); }
        for (double v : g->y_m) { y0 = qMin(y0, v); y1 = qMax(y1, v); }
    }
    bool has(const QPointF &q) const
    {
        return q.x() >= x0 && q.x() <= x1 && q.y() >= y0 && q.y() <= y1 && inPoly(*p, q);
    }
};

// 格子線と輪郭の交点 (昇順)。線上の点の内外は手前の交点の数の偶奇で決まる
QVector<double> crossings(const GdsPolygon &p, double at, bool horizontal)
{
    const QVector<double> &u = horizontal ? p.x_m : p.y_m;
    const QVector<double> &v = horizontal ? p.y_m : p.x_m;
    QVector<double> c;
    const int n = u.size();
    for (int i = 0, j = n - 1; i < n; j = i++)
        if ((v[i] > at) != (v[j] > at))
            c << u[i] + (at - v[i]) * (u[j] - u[i]) / (v[j] - v[i]);
    std::sort(c.begin(), c.end());
    return c;
}

struct Seg { QPointF a, b; double w; int na, nb; };

QPointF project(const Seg &s, const QPointF &p, double *t)
{
    const QPointF d = s.b - s.a;
    const double l2 = d.x() * d.x() + d.y() * d.y();
    *t = l2 > 0 ? ((p.x() - s.a.x()) * d.x() + (p.y() - s.a.y()) * d.y()) / l2 : 0;
    return s.a + d * qBound(0.0, *t, 1.0);
}

// 配線や面がつながる相手 (ビアの円・パッドの形)
struct Anchor {
    QPointF c;
    double  r = 0;               // 円 (ビア)
    const PcbPad *pad = nullptr;
    double  reach = 0;           // パッドの最も遠い頂点まで
    bool has(const QPointF &q) const
    {
        if (r > 0 && dist(q, c) <= r) return true;
        if (pad && dist(q, c) <= reach)
            for (const GdsPolygon &g : pad->polys)
                if (inPoly(g, q)) return true;
        return false;
    }
    // 縁までの距離 (中なら 0)
    double gap(const QPointF &q) const
    {
        if (has(q)) return 0;
        double g = r > 0 ? dist(q, c) - r : 1e9, t;
        if (pad)
            for (const GdsPolygon &o : pad->polys)
                for (int i = 0, j = o.x_m.size() - 1; i < o.x_m.size(); j = i++) {
                    const Seg e{ { o.x_m[j], o.y_m[j] }, { o.x_m[i], o.y_m[i] }, 0, 0, 0 };
                    g = qMin(g, dist(q, project(e, q, &t)));
                }
        return g;
    }
    // 線分の上で、縁に最も近い点 (離れた形どうしの最短は、必ずどちらかの頂点)
    QPointF nearest(const Seg &s, double *t) const
    {
        QPointF best = s.a;
        double g = gap(s.a), u;
        *t = 0;
        if (gap(s.b) < g) { best = s.b; g = gap(s.b); *t = 1; }
        if (pad && dist(project(s, c, &u), c) <= reach + s.w)
            for (const GdsPolygon &o : pad->polys)
                for (int i = 0; i < o.x_m.size(); ++i) {
                    const QPointF v(o.x_m[i], o.y_m[i]), q = project(s, v, &u);
                    if (dist(v, q) < g) { best = q; g = dist(v, q); *t = qBound(0.0, u, 1.0); }
                }
        return best;
    }
    bool meets(const Anchor &o) const
    {
        if (dist(c, o.c) > qMax(r, reach) + qMax(o.r, o.reach) + kJoin) return false;
        for (int side = 0; side < 2; ++side) {
            const Anchor &p = side ? *this : o, &q = side ? o : *this;
            if (p.has(q.c)) return true;
            if (q.r > 0 && p.gap(q.c) <= q.r + kJoin) return true;
            if (q.pad)
                for (const GdsPolygon &g : q.pad->polys)
                    for (int i = 0; i < g.x_m.size(); ++i)
                        if (p.gap({ g.x_m[i], g.y_m[i] }) <= kJoin) return true;
        }
        return false;
    }
    bool touches(const Area &a) const
    {
        if (a.has(c)) return true;
        for (int i = 0; i < 16 && r > 0; ++i)
            if (a.has(c + QPointF(r * std::cos(kPi * i / 8), r * std::sin(kPi * i / 8))))
                return true;
        if (pad)
            for (const GdsPolygon &g : pad->polys)
                for (int i = 0; i < g.x_m.size(); ++i)
                    if (a.has({ g.x_m[i], g.y_m[i] })) return true;
        // サーマルの腕の先など、面の頂点が相手の中にある場合
        for (int i = 0; i < a.p->x_m.size(); ++i)
            if (has({ a.p->x_m[i], a.p->y_m[i] })) return true;
        return false;
    }
};

struct Node { double x, y, z; };
struct Edge { int a, b; double w, t; bool wire; double sigma; };

class Mesh {
public:
    QVector<Node> node;
    QVector<Edge> edge;

    // 同じ層の 1 µm 以内の点は 1 つにまとめる
    int at(int net, int layer, const QPointF &p, double z)
    {
        const qint64 ix = qint64(std::floor(p.x() / kCell));
        const qint64 iy = qint64(std::floor(p.y() / kCell));
        for (qint64 dx = -1; dx <= 1; ++dx)
            for (qint64 dy = -1; dy <= 1; ++dy)
                for (int n : m_grid.value(key(net, layer, ix + dx, iy + dy)))
                    if (std::hypot(node[n].x - p.x(), node[n].y - p.y()) <= kJoin)
                        return n;
        node.push_back({ p.x(), p.y(), z });
        m_grid[key(net, layer, ix, iy)] << node.size() - 1;
        return node.size() - 1;
    }
    void link(int a, int b, double w, double t, bool wire, double sigma)
    {
        if (a == b) return;
        const quint64 k = (quint64(qMin(a, b)) << 32) | quint64(qMax(a, b));
        if (m_seen.contains(k)) return;           // 重ね書きの配線は 1 本でよい
        m_seen.insert(k);
        edge.push_back({ a, b, w, t, wire, sigma });
    }

private:
    static constexpr double kCell = 1e-5;
    static QByteArray key(int n, int l, qint64 x, qint64 y)
    {
        return QByteArray::number(n) + '/' + QByteArray::number(l) + '/'
               + QByteArray::number(x) + '/' + QByteArray::number(y);
    }
    QHash<QByteArray, QVector<int>> m_grid;
    QSet<quint64> m_seen;
};

struct Built {
    Mesh m;
    QHash<QString, int> pad;     // 名前 → 節点
    int  isolatedAreas = 0;      // 格子を引けなかった面
    bool tooMany = false;
};

// 必ず通す座標 need と両端から、間隔 h 以下の格子線を作る
QVector<double> gridLines(QVector<double> need, double lo, double hi, double h)
{
    std::sort(need.begin(), need.end());
    QVector<double> keep;
    for (double v : need)
        if (v >= lo && v <= hi && (keep.isEmpty() || v - keep.last() > 0.25 * h))
            keep << v;
    QVector<double> out;
    // 端は半目だけ内側に置く (bar の幅の外側がちょうど端に来る)
    auto fill = [&](double a, double b, bool atA, bool atB) {
        const double len = b - a;
        if (len <= 0) return;
        if (atA && atB) {                 // 通す線が無い: 一様なセルの中心
            const int n = qMax(1, int(std::ceil(len / h - 1e-9)));
            for (int i = 0; i < n; ++i) out << a + (i + 0.5) * len / n;
        } else if (atA || atB) {          // 片側が端: 端の外側は半目
            const int n = int(std::floor(len / h + 0.5 - 1e-9));
            const double d = n > 0 ? len / (n + 0.5) : 0;
            for (int i = 0; i < n; ++i)
                out << (atA ? a + (i + 0.5) * d : a + (i + 1) * d);
        } else {
            const int n = qMax(1, int(std::ceil(len / h - 1e-9)));
            for (int i = 1; i < n; ++i) out << a + i * len / n;
        }
    };
    if (keep.isEmpty()) {
        fill(lo, hi, true, true);
        return out;
    }
    fill(lo, keep.first(), true, false);
    for (int i = 0; i < keep.size(); ++i) {
        out << keep[i];
        if (i + 1 < keep.size()) fill(keep[i], keep[i + 1], false, false);
    }
    fill(keep.last(), hi, false, true);
    return out;
}

// 格子線 i が受け持つ帯のうち、実際に銅のある幅。cut は隣の格子線までの間の
// 3 か所で帯を横切る線と輪郭の交点 (直列なので調和平均)
double lineWidth(const QVector<double> &g, int i, double lo, double hi,
                 const std::array<QVector<double>, 3> &cut)
{
    const double a = i > 0 ? 0.5 * (g[i - 1] + g[i]) : lo;
    const double b = i + 1 < g.size() ? 0.5 * (g[i] + g[i + 1]) : hi;
    double sum = 0;
    for (const QVector<double> &c : cut) {
        double p = a, q = b;
        const int k = int(std::upper_bound(c.begin(), c.end(), g[i]) - c.begin());
        if (k % 2) { p = qMax(p, c[k - 1]); q = qMin(q, c[k]); }   // 偶数はパッドの上
        sum += 1 / qMax(q - p, 1e-3 * (b - a));
    }
    return 3 / sum;
}

struct Union {
    QVector<int> p;
    explicit Union(int n) : p(n) { for (int i = 0; i < n; ++i) p[i] = i; }
    int root(int i) { while (p[i] != i) i = p[i] = p[p[i]]; return i; }
    bool join(int a, int b)
    {
        a = root(a);
        b = root(b);
        p[a] = b;
        return a != b;
    }
};

// 1 枚の面の上にあるのに格子がつながらなかった節点どうしを、面の中の最短路で
// つなぐ (くびれが分割幅より細いと格子線が通らない)。細かい升目に全節点から
// 同時に波を広げ、違う組の波が出会った所を短い順に採る。
void bridge(const Area &a, const QVector<Anchor> &on, const QVector<int> &nodes,
            Union &u, const PcbPeecOptions &o,
            const std::function<int(const QPointF &)> &node,
            const std::function<void(int, int, double)> &bar, const QVector<Node> &pos)
{
    const double x0 = a.x0 - 1e-4, y0 = a.y0 - 1e-4;
    const double lx = a.x1 - a.x0 + 2e-4, ly = a.y1 - a.y0 + 2e-4;
    const double d = qMax(0.05e-3, std::sqrt(lx * ly / 4e6));
    const int nx = int(lx / d) + 1, ny = int(ly / d) + 1;
    auto at = [&](int k) { return QPointF(x0 + (k % nx + 0.5) * d, y0 + (k / nx + 0.5) * d); };
    auto cell = [&](const QPointF &p) {
        const int i = int(std::floor((p.x() - x0) / d)), j = int(std::floor((p.y() - y0) / d));
        return i < 0 || j < 0 || i >= nx || j >= ny ? -1 : j * nx + i;
    };
    QVector<char> cu(nx * ny, 0);
    for (int j = 0; j < ny; ++j) {
        const QVector<double> c = crossings(*a.p, y0 + (j + 0.5) * d, true);
        for (int k = 0; k + 1 < c.size(); k += 2)
            for (int i = qMax(0, int(std::ceil((c[k] - x0) / d - 0.5)));
                 i < nx && x0 + (i + 0.5) * d <= c[k + 1]; ++i)
                cu[j * nx + i] = 1;
    }
    for (const Anchor &k : on) {
        const double e = qMax(k.r, k.reach);
        for (int j = qMax(0, int((k.c.y() - e - y0) / d)); j < ny && y0 + j * d <= k.c.y() + e; ++j)
            for (int i = qMax(0, int((k.c.x() - e - x0) / d)); i < nx && x0 + i * d <= k.c.x() + e; ++i)
                if (k.has(at(j * nx + i))) cu[j * nx + i] = 1;
    }
    QVector<int> from(nx * ny, -1), prev(nx * ny, -1), step(nx * ny, 0), queue;
    for (int n : nodes) {
        const int c = cell({ pos[n].x, pos[n].y });
        if (c < 0 || from[c] >= 0) continue;
        cu[c] = 1;
        from[c] = n;
        queue << c;
    }
    struct Meet { int len, a, b; };
    QVector<Meet> meets;
    for (int h = 0; h < queue.size(); ++h) {
        const int c = queue[h], i = c % nx, j = c / nx;
        const int nb[4] = { i > 0 ? c - 1 : -1, i + 1 < nx ? c + 1 : -1,
                            j > 0 ? c - nx : -1, j + 1 < ny ? c + nx : -1 };
        for (int k : nb) {
            if (k < 0 || !cu[k]) continue;
            if (from[k] < 0) {
                from[k] = from[c];
                prev[k] = c;
                step[k] = step[c] + 1;
                queue << k;
            } else if (from[k] != from[c] && u.root(from[k]) != u.root(from[c])) {
                meets.push_back({ step[k] + step[c], c, k });
            }
        }
    }
    std::stable_sort(meets.begin(), meets.end(),
                     [](const Meet &p, const Meet &q) { return p.len < q.len; });
    auto clear = [&](const QPointF &p, const QPointF &q) {
        const int n = qMax(1, int(std::ceil(dist(p, q) / (0.5 * d))));
        for (int i = 0; i <= n; ++i) {
            const int c = cell(p + (q - p) * (double(i) / n));
            if (c < 0 || !cu[c]) return false;
        }
        return true;
    };
    // 線分に直交する向きの銅の幅 (分割幅まで)。直列なので調和平均をとる
    auto width = [&](const QPointF &p, const QPointF &q) {
        const double len = dist(p, q);
        const QPointF t = (q - p) / len, nrm(-t.y(), t.x());
        const int n = qBound(1, int(std::ceil(len / d)), 16);
        double sum = 0;
        for (int i = 0; i < n; ++i) {
            const QPointF m = p + (q - p) * ((i + 0.5) / n);
            double lo = -0.5 * o.mesh_m, hi = 0.5 * o.mesh_m;
            if (a.has(m)) {               // 輪郭との交点まで
                const int nv = a.p->x_m.size();
                for (int k = 0, l = nv - 1; k < nv; l = k++) {
                    const QPointF e0 = QPointF(a.p->x_m[l], a.p->y_m[l]) - m;
                    const QPointF e1 = QPointF(a.p->x_m[k], a.p->y_m[k]) - m;
                    const double s0 = QPointF::dotProduct(e0, t), s1 = QPointF::dotProduct(e1, t);
                    if ((s0 > 0) == (s1 > 0)) continue;
                    const double v0 = QPointF::dotProduct(e0, nrm), v1 = QPointF::dotProduct(e1, nrm);
                    const double v = v0 + (v1 - v0) * s0 / (s0 - s1);
                    if (v >= 0) hi = qMin(hi, v); else lo = qMax(lo, v);
                }
            }
            sum += 1 / qMax(hi - lo, 0.2 * d);
        }
        return n / sum;
    };
    for (const Meet &m : meets) {
        const int n1 = from[m.a], n2 = from[m.b];
        if (!u.join(n1, n2)) continue;
        QVector<QPointF> path;
        for (int c = m.a; c >= 0; c = prev[c]) path.prepend(at(c));
        for (int c = m.b; c >= 0; c = prev[c]) path << at(c);
        path.first() = { pos[n1].x, pos[n1].y };
        path.last() = { pos[n2].x, pos[n2].y };
        int i = 0, last = n1;
        while (i + 1 < path.size()) {
            int k = path.size() - 1;
            while (k > i + 1 && !clear(path[i], path[k])) --k;
            const int n = k + 1 == path.size() ? n2 : node(path[k]);
            if (dist(path[i], path[k]) > kJoin) bar(last, n, width(path[i], path[k]));
            last = n;
            i = k;
        }
    }
}

void buildLayer(const PcbBoard &b, const PcbPeecOptions &o, const QString &net, int netId,
                int layer, Built &out)
{
    const PcbCopperLayer &cu = b.copper[layer];
    const double z = 0.5 * (cu.z0_m + cu.z1_m), t = cu.thick_m;
    Mesh &m = out.m;
    auto node = [&](const QPointF &p) { return m.at(netId, layer, p, z); };
    auto bar = [&](int p, int q, double w) { m.link(p, q, w, t, false, o.sigma); };

    QVector<Anchor> anchors;
    for (const PcbVia &v : b.vias)
        if (v.net == net && v.top <= layer && layer <= v.bottom) {
            Anchor a;
            a.c = { v.x_m, v.y_m };
            a.r = 0.5 * qMax(v.size_m, v.drill_m);
            anchors << a;
        }
    for (const PcbPad &p : b.pads)
        if (p.net == net && p.layers.contains(layer)) {
            Anchor a;
            a.c = p.at;
            a.pad = &p;
            for (const GdsPolygon &g : p.polys)
                for (int i = 0; i < g.x_m.size(); ++i)
                    a.reach = qMax(a.reach, dist(p.at, { g.x_m[i], g.y_m[i] }));
            anchors << a;
        }
    for (const Anchor &a : anchors) {
        const int n = node(a.c);
        if (a.pad && !out.pad.contains(a.pad->name)) out.pad.insert(a.pad->name, n);
    }
    // パッドの中のビア、重なった・接したパッド
    for (int i = 0; i < anchors.size(); ++i)
        for (int j = i + 1; j < anchors.size(); ++j)
            if (anchors[i].meets(anchors[j]))
                bar(node(anchors[i].c), node(anchors[j].c),
                    qMax(0.1e-3, 2 * qMax(anchors[i].r, anchors[j].r)));

    QVector<Area> areas;
    for (const PcbShape &s : b.shapes)
        if (s.kind == PcbShape::Area && s.layer == layer && s.net == net)
            areas << Area(&s.poly);

    // 配線。面の中に丸ごと入る線は面の銅と同じものなので、端だけ残す
    QVector<Seg> seg;
    QVector<QPointF> ends;
    for (const PcbTrack &tr : b.tracks) {
        if (tr.layer != layer || tr.net != net) continue;
        for (int i = 0; i + 1 < tr.pts.size(); ++i) {
            const QPointF p = tr.pts[i], q = tr.pts[i + 1];
            if (dist(p, q) <= kJoin) continue;
            ends << p << q;
            bool buried = false;
            for (const Area &a : areas)
                buried = buried || (a.has(p) && a.has(q) && a.has(0.5 * (p + q)));
            if (!buried) seg.push_back({ p, q, tr.width_m, node(p), node(q) });
        }
    }
    QHash<int, int> degree;
    for (const Seg &s : seg) { ++degree[s.na]; ++degree[s.nb]; }
    for (const Anchor &a : anchors) degree[node(a.c)] += 2;

    QVector<QVector<QPair<double, int>>> cut(seg.size());
    auto join = [&](int i, const QPointF &p, int np, const QPointF &q, double tq) {
        // 線分 i の上の点 q と、つなぐ相手 p (節点 np)
        const double len = dist(seg[i].a, seg[i].b);
        const bool inside = tq * len > kJoin && (1 - tq) * len > kJoin;
        const int nq = !inside ? (tq < 0.5 ? seg[i].na : seg[i].nb)
                       : dist(p, q) <= kJoin ? np : node(q);
        if (inside) cut[i] << qMakePair(tq, nq);
        bar(nq, np, seg[i].w);
    };
    for (int i = 0; i < seg.size(); ++i) {
        for (const Anchor &a : anchors) {
            double tq;
            const QPointF q = project(seg[i], a.c, &tq);
            if (a.has(q) || dist(q, a.c) <= seg[i].w / 2) {
                join(i, a.c, node(a.c), q, qBound(0.0, tq, 1.0));
                continue;
            }
            // 中心線の最寄り点は外だが、幅を入れれば触れている
            const QPointF e = a.nearest(seg[i], &tq);
            if (a.gap(e) <= seg[i].w / 2) join(i, a.c, node(a.c), e, tq);
        }
        for (int j = 0; j < seg.size(); ++j) {
            if (j == i) continue;
            // 相手の行き止まりの端がこの線に乗っている (T 字)
            for (int e = 0; e < 2; ++e) {
                const int n = e ? seg[j].nb : seg[j].na;
                const QPointF p = e ? seg[j].b : seg[j].a;
                if (degree.value(n) != 1 || n == seg[i].na || n == seg[i].nb) continue;
                double tq;
                const QPointF q = project(seg[i], p, &tq);
                if (dist(p, q) <= seg[i].w / 2) join(i, p, n, q, qBound(0.0, tq, 1.0));
            }
            // 途中どうしの交差
            if (j < i) continue;
            const QPointF u = seg[i].b - seg[i].a, v = seg[j].b - seg[j].a;
            const double d = u.x() * v.y() - u.y() * v.x();
            if (std::fabs(d) < 1e-9 * dist(seg[i].a, seg[i].b) * dist(seg[j].a, seg[j].b))
                continue;
            const QPointF w = seg[j].a - seg[i].a;
            const double s1 = (w.x() * v.y() - w.y() * v.x()) / d;
            const double s2 = (w.x() * u.y() - w.y() * u.x()) / d;
            const double l1 = kJoin / dist(seg[i].a, seg[i].b);
            const double l2 = kJoin / dist(seg[j].a, seg[j].b);
            if (s1 > l1 && s1 < 1 - l1 && s2 > l2 && s2 < 1 - l2) {
                const int n = node(seg[i].a + u * s1);
                cut[i] << qMakePair(s1, n);
                cut[j] << qMakePair(s2, n);
            }
        }
    }
    for (int i = 0; i < seg.size(); ++i) {
        std::sort(cut[i].begin(), cut[i].end());
        int prev = seg[i].na;
        for (const auto &c : cut[i]) { bar(prev, c.second, seg[i].w); prev = c.second; }
        bar(prev, seg[i].nb, seg[i].w);
    }

    // 面 → 格子
    for (const Area &a : areas) {
        QVector<Anchor> on;
        QVector<QPointF> pts;
        for (const Anchor &k : anchors)
            if (k.touches(a)) { on << k; pts << k.c; }
        for (const QPointF &p : ends)
            if (a.has(p)) pts << p;
        QVector<double> xs, ys;
        for (const QPointF &p : pts) { xs << p.x(); ys << p.y(); }
        xs = gridLines(xs, a.x0, a.x1, o.mesh_m);
        ys = gridLines(ys, a.y0, a.y1, o.mesh_m);
        if (double(xs.size()) * ys.size() > 40.0 * o.maxCells) { out.tooMany = true; return; }
        const int nx = xs.size(), ny = ys.size();
        QVector<QVector<double>> rows(ny), cols(nx);
        for (int j = 0; j < ny; ++j) rows[j] = crossings(*a.p, ys[j], true);
        for (int i = 0; i < nx; ++i) cols[i] = crossings(*a.p, xs[i], false);
        auto copper = [&](const QPointF &p, const QVector<double> &c, double at) {
            if ((std::upper_bound(c.begin(), c.end(), at) - c.begin()) % 2) return true;
            for (const Anchor &k : on) if (k.has(p)) return true;
            return false;
        };
        auto solid = [&](const QPointF &p, const QPointF &q, const QVector<double> &c,
                         bool horizontal) {
            const int n = qBound(4, int(std::ceil(dist(p, q) / 0.05e-3)), 40);
            for (int i = 0; i <= n; ++i) {
                const QPointF m = p + (q - p) * (double(i) / n);
                if (!copper(m, c, horizontal ? m.x() : m.y())) return false;
            }
            return true;
        };
        QVector<std::array<QVector<double>, 3>> cutX(nx), cutY(ny);
        for (int k = 0; k < 3; ++k) {
            const double f = (k + 0.5) / 3;
            for (int i = 0; i + 1 < nx; ++i)
                cutX[i][k] = crossings(*a.p, xs[i] + f * (xs[i + 1] - xs[i]), false);
            for (int j = 0; j + 1 < ny; ++j)
                cutY[j][k] = crossings(*a.p, ys[j] + f * (ys[j + 1] - ys[j]), true);
        }
        QVector<int> mine;
        for (int j = 0; j < ny; ++j)
            for (int i = 0; i < nx; ++i) {
                const QPointF p(xs[i], ys[j]);
                if (i + 1 < nx && solid(p, { xs[i + 1], ys[j] }, rows[j], true)) {
                    const int n1 = node(p), n2 = node({ xs[i + 1], ys[j] });
                    bar(n1, n2, lineWidth(ys, j, a.y0, a.y1, cutX[i]));
                    mine << n1 << n2;
                }
                if (j + 1 < ny && solid(p, { xs[i], ys[j + 1] }, cols[i], false)) {
                    const int n1 = node(p), n2 = node({ xs[i], ys[j + 1] });
                    bar(n1, n2, lineWidth(xs, i, a.x0, a.x1, cutY[j]));
                    mine << n1 << n2;
                }
            }
        std::sort(mine.begin(), mine.end());
        mine.erase(std::unique(mine.begin(), mine.end()), mine.end());
        QVector<int> all = mine;
        for (const QPointF &p : pts) all << node(p);
        std::sort(all.begin(), all.end());
        all.erase(std::unique(all.begin(), all.end()), all.end());
        if (all.size() < 2) { out.isolatedAreas += all.isEmpty(); continue; }
        Union u(m.node.size());
        for (const Edge &e : m.edge) u.join(e.a, e.b);
        bool split = false;
        for (int n : all) split = split || u.root(n) != u.root(all.first());
        if (split) bridge(a, on, all, u, o, node, bar, m.node);
    }
}

Built build(const PcbBoard &b, const PcbPeecOptions &o)
{
    Built out;
    QStringList nets = o.nets;
    if (nets.isEmpty()) {
        QSet<QString> s;
        for (const PcbShape &p : b.shapes) s << p.net;
        nets = s.values();
    }
    nets.sort();
    for (int k = 0; k < nets.size() && !out.tooMany; ++k) {
        for (int l = 0; l < b.copper.size() && !out.tooMany; ++l)
            buildLayer(b, o, nets[k], k, l, out);
        for (const PcbVia &v : b.vias) {
            if (v.net != nets[k]) continue;
            // 仕上がり穴径の外側に、めっきの筒がある
            const double r = 0.5 * v.drill_m + o.plating_m;
            const double area = kPi * (r * r - 0.25 * v.drill_m * v.drill_m);
            for (int l = v.top; l < v.bottom; ++l) {
                auto n = [&](int layer) {
                    const PcbCopperLayer &c = b.copper[layer];
                    return out.m.at(k, layer, { v.x_m, v.y_m }, 0.5 * (c.z0_m + c.z1_m));
                };
                out.m.link(n(l), n(l + 1), r, 0, true, o.sigma * area / (kPi * r * r));
            }
        }
    }
    return out;
}

} // namespace

QVector<QStringList> ofd::pcbPadGroups(const PcbBoard &b, const PcbPeecOptions &o)
{
    const Built k = build(b, o);
    Union u(k.m.node.size());
    for (const Edge &e : k.m.edge) u.join(e.a, e.b);
    QMap<int, QStringList> g;
    for (auto it = k.pad.cbegin(); it != k.pad.cend(); ++it) g[u.root(it.value())] << it.key();
    QVector<QStringList> out;
    for (QStringList &s : g) { s.sort(); out << s; }
    std::sort(out.begin(), out.end());
    return out;
}

PcbPeecInput ofd::pcbToPeec(const PcbBoard &b, const QVector<PcbTerminalPair> &pairs,
                            const PcbPeecOptions &o)
{
    PcbPeecInput r;
    const Built k = build(b, o);
    auto tooMany = [&](const QString &n) {
        r.reason = QStringLiteral("分割が多すぎます (%1、上限 %2)。導体分割幅を大きくするか、"
                                  "ネットを減らしてください").arg(n).arg(o.maxCells);
        return r;
    };
    if (k.tooMany) return tooMany(QStringLiteral("面の格子"));

    int ports = 0;
    for (const PcbTerminalPair &p : pairs) {
        for (const QString &n : { p.a, p.b })
            if (!k.pad.contains(n)) {
                r.reason = QStringLiteral("端子 %1 は、選んだネットの上にありません")
                               .arg(n.isEmpty() ? QStringLiteral("(未選択)") : n);
                return r;
            }
        if (k.pad.value(p.a) == k.pad.value(p.b)) {
            r.reason = QStringLiteral("端子 %1 と %2 は同じ点です").arg(p.a, p.b);
            return r;
        }
        ports += p.kind == PcbTerminalPair::Port;
    }
    if (!ports) {
        r.reason = QStringLiteral("ポートを 1 つ以上置いてください");
        return r;
    }

    Union u(k.m.node.size());
    for (const Edge &e : k.m.edge) u.join(e.a, e.b);
    for (const PcbTerminalPair &p : pairs)
        if (p.kind == PcbTerminalPair::Resistor) u.join(k.pad.value(p.a), k.pad.value(p.b));
    if (!o.capacitance)
        for (const PcbTerminalPair &p : pairs)
            if (p.kind == PcbTerminalPair::Port
                && u.root(k.pad.value(p.a)) != u.root(k.pad.value(p.b))) {
                r.reason = QStringLiteral(
                    "ポート %1 – %2 の間に電流の通る道がありません。先の端子どうしを短絡"
                    " (または抵抗) でつなぐか、部分容量 Cp を有効にしてください")
                               .arg(p.a, p.b);
                return r;
            }
    // 端子につながらない銅は、容量を解かないなら電流が流れないので省く
    QSet<int> live;
    for (const PcbTerminalPair &p : pairs)
        live << u.root(k.pad.value(p.a)) << u.root(k.pad.value(p.b));
    QVector<Edge> edges;
    int dropped = 0;
    for (const Edge &e : k.m.edge) {
        if (o.capacitance || live.contains(u.root(e.a))) edges << e;
        else ++dropped;
    }
    if (dropped)
        r.warnings << QStringLiteral("端子とつながっていない導体 %1 本を省きました").arg(dropped);
    if (k.isolatedAreas)
        r.warnings << QStringLiteral("分割幅より小さい面 %1 個を省きました").arg(k.isolatedAreas);
    if (o.capacitance)
        r.warnings << QStringLiteral("基板の誘電体は入れていません。容量は空気中の値になります");
    if (std::any_of(edges.begin(), edges.end(), [](const Edge &e) { return e.wire; }))
        r.warnings << QStringLiteral("ビアは、めっき厚 %1 µm の筒とみなしました")
                          .arg(o.plating_m * 1e6);

    auto num = [](double v) { return QString::number(v, 'g', 12); };
    auto pos = [&](int n) {
        return num(k.m.node[n].x) + ' ' + num(k.m.node[n].y) + ' ' + num(k.m.node[n].z);
    };
    QString body;
    QTextStream t(&body);
    for (const Edge &e : edges) {
        const Node &p = k.m.node[e.a], &q = k.m.node[e.b];
        const double len = std::sqrt((p.x - q.x) * (p.x - q.x) + (p.y - q.y) * (p.y - q.y)
                                     + (p.z - q.z) * (p.z - q.z));
        const int nd = qMax(1, int(std::ceil(len / qMax(1e-6, o.mesh_m) - 1e-6)));
        r.cells += nd;
        if (e.wire) {
            ++r.wires;
            t << "wire = " << pos(e.a) << ' ' << pos(e.b) << ' ' << num(e.w) << ' '
              << num(e.sigma) << ' ' << nd << '\n';
        } else {
            ++r.bars;
            t << "bar = " << pos(e.a) << ' ' << pos(e.b) << ' ' << num(e.w) << ' '
              << num(e.t) << ' ' << num(e.sigma) << ' ' << nd << '\n';
        }
    }
    t.flush();
    if (r.cells > o.maxCells) return tooMany(QString::number(r.cells));
    if (o.spice && r.cells > o.maxSpiceCells) {
        r.reason = QStringLiteral("SPICE 等価回路は分割 %1 個までです (今は %2)。導体分割幅を"
                                  "大きくするか、SPICE の書き出しを外してください")
                       .arg(o.maxSpiceCells).arg(r.cells);
        return r;
    }

    QString head;
    QTextStream h(&head);
    h << "OpenPEEC 1 0\ntitle = OpenFDTD-X board extraction\n";
    if (o.capacitance) h << "capacitance = 1\n";
    if (o.skinEffect) h << "skineffect = 1\n";
    if (o.retardation) h << "retardation = 1\n";
    if (o.spice) h << "spice = 1\n";
    if (r.cells > 500) h << "acceleration = 1\n";      // 掃引で LU を使い回す
    QHash<int, int> id;
    for (const PcbTerminalPair &p : pairs)
        for (const QString &n : { p.a, p.b }) {
            const int q = k.pad.value(n);
            if (id.contains(q)) continue;
            id.insert(q, id.size() + 1);
            h << "# " << QString(n).remove('\n') << "\nnode = " << id.value(q) << ' '
              << pos(q) << '\n';
        }
    h << body;
    for (const PcbTerminalPair &p : pairs) {
        const int n1 = id.value(k.pad.value(p.a)), n2 = id.value(k.pad.value(p.b));
        if (p.kind == PcbTerminalPair::Port)
            h << "port = " << n1 << ' ' << n2 << ' ' << num(p.ohm > 0 ? p.ohm : 50) << '\n';
        else                                          // 0 は 1 µΩ で表す
            h << "resistor = " << n1 << ' ' << n2 << ' ' << num(qMax(1e-6, p.ohm)) << '\n';
    }
    h << "frequency = " << num(qMax(1e-30, o.fmin_Hz)) << ' '
      << num(qMax(o.fmin_Hz, o.fmax_Hz)) << ' ' << qMax(0, o.fdiv)
      << (o.logSweep && o.fdiv > 0 && o.fmin_Hz > 0 && o.fmax_Hz > o.fmin_Hz ? " log" : "")
      << "\nend\n";
    h.flush();
    r.ports = ports;
    r.text = head;
    return r;
}
