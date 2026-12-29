// RoomTemplate.cpp — 曲がった壁・天井の室のひな形 (ADR-0019 段階 3)。
#include "RoomTemplate.h"

#include "../I18n.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace ofd {
namespace roommesh {

namespace {

const bool s_i18n = [] {
    I18n::reg("rmesh_front", "前壁", "Front wall");
    I18n::reg("rmesh_wall", "壁", "Wall");
    return true;
}();

const double kPi  = std::acos(-1.0);
const double kFacet = 5.0 * kPi / 180.0;      // 曲面の 1 枚
constexpr double kEdge = 1e-3;                // これより低い壁は作らず、曲面を延ばす [m]

struct Point { double a, b; int wall; };      // 断面の頂点と、ここから次までの壁

// 三角形を部位に分けて貯める。面の向きは外向き (右手系の座標で書く)
class Maker {
public:
    Maker(const double lo[3], const double hi[3]) : m_lo(lo), m_hi(hi) {}

    // 局所座標 (u, v, w) の軸の割り当て。w は常に高さ。flip は u を大きい側から測る
    void axes(int u, bool flip)
    {
        m_u = u;
        m_flip = flip;
    }
    int vertex(double u, double v, double w)
    {
        double p[3];
        p[m_u] = m_flip ? m_hi[m_u] - u : m_lo[m_u] + u;
        p[1 - m_u] = m_lo[1 - m_u] + v;
        p[2] = m_lo[2] + w;
        for (double x : p) m_mesh.vertices << std::round(x * 1e6) / 1e6;
        return int(m_mesh.vertices.size()) / 3 - 1;
    }
    int part(const QString &name, int role, bool smooth)
    {
        Part q;
        q.name = name;
        q.role = role;
        q.smooth = smooth;
        m_mesh.parts << q;
        return int(m_mesh.parts.size()) - 1;
    }
    void tri(int part, int a, int b, int c)
    {
        if ((m_u == 1) != m_flip) std::swap(b, c);           // 鏡像の置き方
        m_mesh.parts[part].triangles << a << b << c;
    }
    void quad(int part, int a, int b, int c, int d)
    {
        tri(part, a, b, c);
        tri(part, a, c, d);
    }
    // 凸な断面 (反時計回り) を 0..depth に押し出した筒。upright なら断面が (u, v) で
    // 高さ方向に、そうでなければ断面が (v, w) で u 方向に押し出す
    void prism(const std::vector<Point> &s, double depth, bool upright, int first,
               int last)
    {
        std::vector<int> at[2];
        for (int e = 0; e < 2; ++e)
            for (const Point &p : s) {
                const double r = e ? depth : 0.0;
                at[e].push_back(upright ? vertex(p.a, p.b, r) : vertex(r, p.a, p.b));
            }
        const std::size_t n = s.size();
        for (std::size_t i = 0; i < n; ++i) {
            const std::size_t j = (i + 1) % n;
            quad(s[i].wall, at[0][i], at[0][j], at[1][j], at[1][i]);
            if (i == 0 || j == 0) continue;
            tri(first, at[0][0], at[0][j], at[0][i]);
            tri(last, at[1][0], at[1][i], at[1][j]);
        }
    }
    // 三角形の無い部位 (高さ 0 になった壁) を除いて返す
    Mesh take()
    {
        for (int i = int(m_mesh.parts.size()) - 1; i >= 0; --i)
            if (m_mesh.parts[i].triangles.isEmpty()) m_mesh.parts.removeAt(i);
        return m_mesh;
    }

private:
    const double *m_lo, *m_hi;
    int  m_u = 0;
    bool m_flip = false;
    Mesh m_mesh;
};

QString roleName(int role) { return I18n::tr(QString("rmesh_role%1").arg(role)); }

// 弦 w・矢高 s の円弧を 1 枚 5 度以下に割る。弦の中央から測った位置 x と、弦からの
// 高さ y を、x の大きい側から並べる (偶数に割るので、真ん中の点が高さ s に届く)
std::vector<Point> arc(double w, double s, int wall)
{
    const double r = (w * w / 4.0 + s * s) / (2.0 * s);
    const double half = std::atan2(w / 2.0, r - s);
    const int n = 2 * std::max(2, int(std::ceil(half / kFacet - 1e-9)));
    std::vector<Point> out;
    for (int i = 0; i <= n; ++i) {
        const double t = half - 2.0 * half * i / n;
        out.push_back({ i == 0 ? w / 2.0 : i == n ? -w / 2.0 : r * std::sin(t),
                        i == 0 || i == n ? 0.0 : r * std::cos(t) - (r - s), wall });
    }
    return out;
}

// 円・楕円の平面に、球帽を引き伸ばしたドーム。どこでも隣の面と 5 度くらいで折れる
// ように、位置ではなく面の向きを等分する (楕円のきつく曲がる端は細かく、なだらかな
// 側は粗くなる)
void dome(Maker &k, const double size[3], double rise)
{
    const double a = size[0] / 2.0, b = size[1] / 2.0, r0 = std::min(a, b);
    const double wallTop = size[2] - rise;
    const int n = int(std::lround(2.0 * kPi / kFacet));
    const int floor = k.part(roleName(4), 4, false),
              wall = k.part(I18n::tr("rmesh_wall"), 2, true),
              top = k.part(roleName(1), 1, rise > 0.0);
    const auto ring = [&](double rho, double z) {
        std::vector<int> v;
        for (int i = 0; i < n; ++i) {
            // t = 壁の法線の向き。4 方向の端は、箱の面にちょうど載せる
            const double t = 2.0 * kPi * i / n;
            const double c = i % (n / 2) == n / 4 ? 0.0 : a * std::cos(t),
                         s = i % (n / 2) == 0 ? 0.0 : b * std::sin(t);
            const double h = std::hypot(c, s);
            v.push_back(k.vertex(a + a * rho * c / h, b + b * rho * s / h, z));
        }
        return v;
    };
    std::vector<int> low = ring(1.0, 0.0);
    for (int i = 1; i + 1 < n; ++i)
        k.tri(floor, low[0], low[std::size_t(i) + 1], low[std::size_t(i)]);
    const auto band = [&](int part, const std::vector<int> &p, const std::vector<int> &q) {
        for (std::size_t i = 0; i < p.size(); ++i) {
            const std::size_t j = (i + 1) % p.size();
            k.quad(part, p[i], p[j], q[j], q[i]);
        }
    };
    if (wallTop > 0.0) {
        const std::vector<int> up = ring(1.0, wallTop);
        band(wall, low, up);
        low = up;
    }
    if (rise > 0.0) {
        // 半径 r0 の円に載る球帽。面の傾きは短い軸と長い軸で違うので、その中間
        // (幾何平均) の傾きを等分すると、どちらの向きの折れ角も 5 度に収まる
        const double r = (r0 * r0 + rise * rise) / (2.0 * rise);
        const double q = std::sqrt(std::max(a, b) / r0);
        const double edge = std::atan2(r0, q * (r - rise));
        const int m = std::max(2, int(std::ceil(q * edge / kFacet - 1e-9)));
        for (int i = 1; i < m; ++i) {
            const double e = edge * (m - i) / m;
            const double t = std::atan2(q * std::sin(e), std::cos(e));
            const std::vector<int> up =
                ring(r * std::sin(t) / r0, wallTop + r * std::cos(t) - (r - rise));
            band(top, low, up);
            low = up;
        }
    }
    const int apex = k.vertex(a, b, size[2]);
    for (std::size_t i = 0; i < low.size(); ++i)
        k.tri(top, apex, low[i], low[(i + 1) % low.size()]);
}

void tilted(Maker &k, const double size[3], double dx, double dy)
{
    int v[2][4];
    static const double c[4][2] = { {0, 0}, {1, 0}, {1, 1}, {0, 1} };
    for (int i = 0; i < 4; ++i) {
        const double down = (dx > 0.0 ? dx * (1.0 - c[i][0]) : -dx * c[i][0])
                          + (dy > 0.0 ? dy * (1.0 - c[i][1]) : -dy * c[i][1]);
        v[0][i] = k.vertex(size[0] * c[i][0], size[1] * c[i][1], 0.0);
        v[1][i] = k.vertex(size[0] * c[i][0], size[1] * c[i][1], size[2] - down);
    }
    k.quad(k.part(roleName(4), 4, false), v[0][0], v[0][3], v[0][2], v[0][1]);
    k.quad(k.part(roleName(1), 1, false), v[1][0], v[1][1], v[1][2], v[1][3]);
    const QString name[4] = { roleName(2) + " 1", roleName(3), roleName(2) + " 2",
                              I18n::tr("rmesh_front") };      // -Y、+X、+Y、-X
    for (int i = 0; i < 4; ++i) {
        const int j = (i + 1) % 4;
        k.quad(k.part(name[i], i % 2 ? 3 : 2, false), v[0][i], v[0][j], v[1][j], v[1][i]);
    }
}

} // namespace

double riseLimit(const Template &t, const double size[3])
{
    const double shorter = std::min(size[0], size[1]);
    switch (t.kind) {
    case Template::Kind::ArcRear: {
        const int u = t.side < 2 ? 0 : 1;
        return std::min(size[1 - u] / 2.0, size[u]);
    }
    case Template::Kind::Vault:
        return std::min(size[t.side == 0 ? 1 : 0] / 2.0, size[2]);
    case Template::Kind::Dome:
        return std::min(shorter / 2.0, size[2]);
    case Template::Kind::Tilted:
        return 0.9 * size[2];         // 一番低い隅の壁を残す
    }
    return 0.0;
}

Mesh fromTemplate(const Template &t, const double lo[3], const double hi[3])
{
    double size[3];
    for (int k = 0; k < 3; ++k) {
        size[k] = hi[k] - lo[k];
        if (!(size[k] >= 0.01 && size[k] <= 1e4)) return Mesh();
    }
    const double limit = riseLimit(t, size) + 1e-9;
    const bool flat = t.kind == Template::Kind::Tilted;
    const double used = flat ? std::abs(t.rise) + std::abs(t.riseY) : t.rise;
    if (!(used <= limit)
        || (!flat && !(t.rise >= (t.kind == Template::Kind::Dome ? 0.0 : kEdge))))
        return Mesh();

    Maker k(lo, hi);
    if (t.kind == Template::Kind::Dome) {
        double s = t.rise < kEdge ? 0.0 : t.rise;
        if (size[2] - s < kEdge) s = size[2];
        dome(k, size, s);
        return k.take();
    }
    if (flat) {
        tilted(k, size, t.rise, t.riseY);
        return k.take();
    }

    const bool vault = t.kind == Template::Kind::Vault;
    const int u = vault ? (t.side == 0 ? 0 : 1) : (t.side < 2 ? 0 : 1);
    k.axes(u, !vault && t.side % 2 == 1);
    const double depth = size[u], width = size[1 - u];
    const double base = vault ? size[2] : depth;       // 曲面がふくらむ方向の長さ
    const double s = base - t.rise < kEdge ? base : t.rise;
    const int floor = k.part(roleName(4), 4, false),
              top = k.part(roleName(1), 1, vault),
              side1 = k.part(roleName(2) + " 1", 2, false),
              side2 = k.part(roleName(2) + " 2", 2, false),
              front = k.part(I18n::tr("rmesh_front"), 3, false),
              rear = k.part(roleName(3), 3, !vault);
    std::vector<Point> ring;
    // 曲面の弦の上の壁が無くなったら (base == s)、弦の両端が平らな面の角になる
    if (vault) {                                       // 断面 (v, w)
        ring.push_back({ 0.0, 0.0, floor });
        if (base > s) ring.push_back({ width, 0.0, side2 });
        for (Point p : arc(width, s, top))
            ring.push_back({ width / 2.0 + p.a, base - s + p.b, top });
        if (base > s) ring.back().wall = side1;
        else ring.pop_back();
        k.prism(ring, depth, false, front, rear);
    } else {                                           // 平面 (u, v)
        if (base > s) ring.push_back({ 0.0, 0.0, side1 });
        for (Point p : arc(width, s, rear))
            ring.push_back({ base - s + p.b, width / 2.0 - p.a, rear });
        if (base > s) {
            ring.back().wall = side2;
            ring.push_back({ 0.0, width, front });
        } else {
            ring.back().wall = front;
        }
        k.prism(ring, size[2], true, floor, top);
    }
    return k.take();
}

} // namespace roommesh
} // namespace ofd
