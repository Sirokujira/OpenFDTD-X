// RoomFill.cpp — 直方体でない室 (.ofdx acoustic.room.fill — ADR-0017)。
#include "RoomFill.h"

#include "Project.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace ofd {
namespace roomfill {

namespace {

// 三角柱 : 柱軸 own の a0..a1、断面 (第 1 軸 = own+1、第 2 軸 = own+2) の 3 点を
// (軸番号 au の座標, もう一方の座標) で受け取って並べる
Geometry prism(int own, double a0, double a1, int au, const double p[3][2])
{
    Geometry g;
    g.materialId = 1;
    g.shape = 31 + own;
    g.g[0] = a0;
    g.g[1] = a1;
    const bool first = (au == (own + 1) % 3);
    for (int i = 0; i < 3; ++i) {
        g.g[2 + i] = p[i][first ? 0 : 1];
        g.g[5 + i] = p[i][first ? 1 : 0];
    }
    return g;
}

const char *prefix() { return "room-"; }

// ── 容積・表面積 ────────────────────────────────────────────────────────────
// 室の壁と埋め草の面を凸多角形として始め、別の埋め草 (凸多面体) に覆われた
// 部分を平面で順に切り落とす。残りは凸な断片の集まりになる。接する面どうしを
// 「覆われた」とみなすため、室の側へ kEps だけずらして調べる。容積は発散定理
// V = (1/3) Σ A (x·n)。OpenAcoustics の ga_room.c と同じ考え方。
const double kEps = 1e-7;               // [m]

typedef std::array<double, 3> V3;
typedef std::vector<V3> Poly;

double dot(const V3 &a, const V3 &b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
V3 cross(const V3 &a, const V3 &b)
{
    return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
             a[0] * b[1] - a[1] * b[0] };
}
V3 minus(const V3 &a, const V3 &b)
{
    return { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
}

struct Face { Poly poly; V3 n; double d; };        // n·x <= d が内側 (n は外向き)
typedef std::vector<Face> Solid;                   // 凸多面体

V3 areaVector(const Poly &q)
{
    V3 s = { 0, 0, 0 };
    for (std::size_t i = 1; i + 1 < q.size(); ++i) {
        const V3 c = cross(minus(q[i], q[0]), minus(q[i + 1], q[0]));
        for (int k = 0; k < 3; ++k) s[k] += 0.5 * c[k];
    }
    return s;
}

// sgn > 0 なら平面の外側 (n·x >= d)、< 0 なら内側を残す
Poly clip(const Poly &q, const V3 &n, double d, double sgn)
{
    Poly out;
    for (std::size_t i = 0; i < q.size(); ++i) {
        const V3 &a = q[i], &b = q[(i + 1) % q.size()];
        const double fa = sgn * (dot(a, n) - d), fb = sgn * (dot(b, n) - d);
        if (fa >= 0.0) out.push_back(a);
        if ((fa > 0.0 && fb < 0.0) || (fa < 0.0 && fb > 0.0)) {
            const double t = fa / (fa - fb);
            out.push_back({ a[0] + t * (b[0] - a[0]), a[1] + t * (b[1] - a[1]),
                            a[2] + t * (b[2] - a[2]) });
        }
    }
    if (out.size() < 3) out.clear();
    return out;
}

// 柱 (底面 = base、軸 ax の a0..a1) の面。直方体も四角柱として扱う
Solid extrude(int ax, double a0, double a1, Poly base)
{
    V3 c = { 0, 0, 0 };
    Solid s;
    Poly top;
    for (V3 &v : base) {
        v[ax] = a0;
        V3 t = v;
        t[ax] = a1;
        top.push_back(t);
        for (int k = 0; k < 3; ++k) c[k] += 0.5 * (v[k] + t[k]) / double(base.size());
    }
    std::vector<Poly> polys = { base, top };
    for (std::size_t i = 0; i < base.size(); ++i) {
        const std::size_t j = (i + 1) % base.size();
        polys.push_back({ base[i], base[j], top[j], top[i] });
    }
    for (const Poly &q : polys) {
        V3 n = areaVector(q);
        const double len = std::sqrt(dot(n, n));
        if (!(len > 0.0)) return Solid();
        const double sg = dot(n, minus(q[0], c)) < 0.0 ? -1.0 : 1.0;
        for (double &x : n) x *= sg / len;
        s.push_back({ q, n, dot(n, q[0]) });
    }
    return s;
}

Solid solidOf(const Geometry &g)       // 体積 0・使えない形なら空
{
    if (g.shape == 1) {
        if (!(g.g[0] != g.g[1] && g.g[2] != g.g[3] && g.g[4] != g.g[5]))
            return Solid();
        return extrude(2, std::min(g.g[4], g.g[5]), std::max(g.g[4], g.g[5]),
                       { V3{ g.g[0], g.g[2], 0 }, V3{ g.g[1], g.g[2], 0 },
                         V3{ g.g[1], g.g[3], 0 }, V3{ g.g[0], g.g[3], 0 } });
    }
    if (!shapeAllowed(g.shape) || g.g[0] == g.g[1]) return Solid();
    const int own = g.shape - 31;
    Poly base;
    for (int i = 0; i < 3; ++i) {
        V3 v = { 0, 0, 0 };
        v[(own + 1) % 3] = g.g[2 + i];
        v[(own + 2) % 3] = g.g[5 + i];
        base.push_back(v);
    }
    return extrude(own, std::min(g.g[0], g.g[1]), std::max(g.g[0], g.g[1]), base);
}

// pieces から s に覆われた部分を除く。nf (室の側) へ shift だけずらして調べる
std::vector<Poly> subtract(const std::vector<Poly> &pieces, const Solid &s,
                           const V3 &nf, double shift)
{
    std::vector<Poly> out;
    for (Poly in : pieces)
        for (const Face &f : s) {
            const double d = f.d - shift * dot(f.n, nf);
            const Poly a = clip(in, f.n, d, 1.0);
            if (!a.empty()) out.push_back(a);
            in = clip(in, f.n, d, -1.0);
            if (in.empty()) break;
        }
    return out;
}

} // namespace

double sizeLimit(const Spec &s, const double lo[3], const double hi[3])
{
    switch (s.shape) {
        case Shape::Fan: {
            const int w = s.axis == 0 ? 1 : 0;
            return hi[w] - lo[w];
        }
        case Shape::Gable:
        case Shape::Shed:
            return hi[2] - lo[2];
        case Shape::CornerCut:
            return 0.5 * std::min(hi[0] - lo[0], hi[1] - lo[1]);
    }
    return 0.0;
}

QVector<Part> build(const Spec &s, const double lo[3], const double hi[3])
{
    QVector<Part> out;
    if (!(s.size > 0.0) || !(s.size < sizeLimit(s, lo, hi))) return out;
    if (s.axis != 0 && s.axis != 1) return out;
    const int ax = s.axis, ow = 1 - ax;      // 奥行など / 水平のもう一方
    const auto add = [&out](const Geometry &g, int role, const char *name) {
        Part p;
        p.g = g;
        p.role = role;
        p.g.name = QString::fromLatin1(prefix()) + QLatin1String(name)
                 + QString::number(out.size() + 1);
        out.push_back(p);
    };

    switch (s.shape) {
        case Shape::Fan: {
            // 狭い側の端で両側から d ずつ、広い側の端で 0 に細る三角柱 2 本
            const double d = 0.5 * (hi[ow] - lo[ow] - s.size);
            const double n = s.flip ? hi[ax] : lo[ax];
            const double f = s.flip ? lo[ax] : hi[ax];
            const double a[3][2] = { {n, lo[ow]}, {f, lo[ow]}, {n, lo[ow] + d} };
            const double b[3][2] = { {n, hi[ow]}, {f, hi[ow]}, {n, hi[ow] - d} };
            const int role = (ow == 1) ? 2 : 3;   // 埋める壁と同じ吸音率
            add(prism(2, lo[2], hi[2], ax, a), role, "fan-");
            add(prism(2, lo[2], hi[2], ax, b), role, "fan-");
            break;
        }
        case Shape::Gable: {
            // 棟は ax の向き、断面は (ow, z)。棟の高さ = 室の上端
            const double m = 0.5 * (lo[ow] + hi[ow]), e = lo[2] + s.size;
            const double a[3][2] = { {lo[ow], e}, {lo[ow], hi[2]}, {m, hi[2]} };
            const double b[3][2] = { {hi[ow], e}, {hi[ow], hi[2]}, {m, hi[2]} };
            add(prism(ax, lo[ax], hi[ax], ow, a), 1, "gable-");
            add(prism(ax, lo[ax], hi[ax], ow, b), 1, "gable-");
            break;
        }
        case Shape::Shed: {
            // ax の向きに傾く : 低い側の端で size、反対の端で室の上端
            const double l = s.flip ? hi[ax] : lo[ax];
            const double h = s.flip ? lo[ax] : hi[ax];
            const double a[3][2] = { {l, lo[2] + s.size}, {l, hi[2]}, {h, hi[2]} };
            add(prism(ow, lo[ow], hi[ow], ax, a), 1, "shed-");
            break;
        }
        case Shape::CornerCut:
            for (int i = 0; i < 4; ++i) {
                const double x = (i & 1) ? hi[0] : lo[0];
                const double y = (i & 2) ? hi[1] : lo[1];
                const double dx = (i & 1) ? -s.size : s.size;
                const double dy = (i & 2) ? -s.size : s.size;
                const double a[3][2] = { {x, y}, {x + dx, y}, {x, y + dy} };
                add(prism(2, lo[2], hi[2], 0, a), 2, "corner-");
            }
            break;
    }
    return out;
}

int removeGenerated(Project &p)
{
    int n = 0;
    for (int i = p.geometries().size() - 1; i >= 0; --i) {
        if (!p.geometries()[i].name.startsWith(QLatin1String(prefix()))) continue;
        if (!p.acoustic().roomFillRow(i + 1)) continue;
        p.geometries().removeAt(i);
        p.geometryRemoved(i);
        ++n;
    }
    return n;
}

int apply(Project &p, const QVector<Part> &parts)
{
    removeGenerated(p);
    for (const Part &q : parts) {
        p.geometries().push_back(q.g);
        p.acoustic().setRoomFill(p.geometries().size(), q.role);
    }
    return parts.size();
}

bool shapeAllowed(int shape)
{
    return shape == 1 || (shape >= 31 && shape <= 33);
}

bool contains(const Geometry &g, double x, double y, double z)
{
    const double v[3] = { x, y, z };
    if (g.shape == 1) {
        for (int a = 0; a < 3; ++a) {
            const double l = std::min(g.g[2 * a], g.g[2 * a + 1]);
            const double h = std::max(g.g[2 * a], g.g[2 * a + 1]);
            if (!(v[a] > l && v[a] < h)) return false;
        }
        return true;
    }
    if (g.shape < 31 || g.shape > 33) return false;
    const int own = g.shape - 31, u = (own + 1) % 3, w = (own + 2) % 3;
    if (!(v[own] > std::min(g.g[0], g.g[1])
          && v[own] < std::max(g.g[0], g.g[1]))) return false;
    int pos = 0, neg = 0;
    for (int i = 0; i < 3; ++i) {
        const int j = (i + 1) % 3;
        const double c = (g.g[2 + j] - g.g[2 + i]) * (v[w] - g.g[5 + i])
                       - (g.g[5 + j] - g.g[5 + i]) * (v[u] - g.g[2 + i]);
        if (c > 0.0) ++pos;
        if (c < 0.0) ++neg;
    }
    return pos == 3 || neg == 3;
}

Measure measure(const Project &p)
{
    Measure m;
    V3 lo, hi, mid;
    for (int a = 0; a < 3; ++a) {
        const auto &nodes = p.mesh(a).nodes;
        if (nodes.size() < 2) return m;
        lo[a] = *std::min_element(nodes.begin(), nodes.end());
        hi[a] = *std::max_element(nodes.begin(), nodes.end());
        if (!(hi[a] > lo[a])) return m;
        m.size[a] = hi[a] - lo[a];
        mid[a] = 0.5 * (lo[a] + hi[a]);
    }
    std::vector<Solid> fills;
    for (int i = 0; i < p.geometries().size(); ++i) {
        if (!p.acoustic().roomFillRow(i + 1)) continue;
        const Solid s = solidOf(p.geometries()[i]);
        if (s.empty()) {
            m.status = Measure::Status::BadPart;
            m.geometry = i + 1;
            return m;
        }
        fills.push_back(s);
    }

    double vol3 = 0.0;
    const auto add = [&](const Poly &q, const V3 &nf, int own) {
        std::vector<Poly> l = { q };
        for (int i = 0; i < int(fills.size()); ++i) {
            if (i == own) continue;
            l = subtract(l, fills[i], nf, kEps);
            // 同じ平面・同じ向きの面が重なる所は、番号の若い方だけが数える
            if (own >= 0 && i < own) l = subtract(l, fills[i], nf, -kEps);
        }
        for (const Poly &r : l) {
            const V3 av = areaVector(r);
            const double area = std::sqrt(dot(av, av));
            m.surface += area;
            vol3 -= area * dot(minus(r[0], mid), nf);   // 外向き = -nf
        }
    };
    Geometry room;
    for (int a = 0; a < 3; ++a) {
        room.g[2 * a] = lo[a];
        room.g[2 * a + 1] = hi[a];
    }
    for (const Face &f : solidOf(room))
        add(f.poly, { -f.n[0], -f.n[1], -f.n[2] }, -1);
    for (int i = 0; i < int(fills.size()); ++i)
        for (const Face &f : fills[i]) {
            Poly q = f.poly;           // 室の外・壁に接する部分を除く
            for (int a = 0; a < 3 && !q.empty(); ++a) {
                V3 e = { 0, 0, 0 };
                e[a] = 1.0;
                q = clip(q, e, lo[a] + kEps * (0.5 + std::max(0.0, -f.n[a])), 1.0);
                if (!q.empty())
                    q = clip(q, e, hi[a] - kEps * (0.5 + std::max(0.0, f.n[a])), -1.0);
            }
            if (!q.empty()) add(q, f.n, i);
        }
    m.volume = vol3 / 3.0;
    m.status = m.volume > 1e-6 * m.size[0] * m.size[1] * m.size[2]
        ? Measure::Status::Ok : Measure::Status::NoRoom;
    return m;
}

} // namespace roomfill
} // namespace ofd
