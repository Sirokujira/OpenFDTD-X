// RoomMesh.cpp — 三角形メッシュの室 (.ofdx acoustic.room.mesh — ADR-0019)。
#include "RoomMesh.h"

#include "../I18n.h"
#include "../io/MeshImporter.h"

#include <QHash>
#include <QSet>

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>

namespace ofd {
namespace roommesh {

namespace {

const bool s_i18n = [] {
    I18n::reg("rmesh_face", "面 %1", "Face %1");
    I18n::reg("rmesh_curved", "%1 (曲面)", "%1 (curved)");
    I18n::reg("rmesh_room", "室", "Room");
    I18n::reg("rmesh_role1", "天井", "Ceiling");
    I18n::reg("rmesh_role2", "側壁", "Side wall");
    I18n::reg("rmesh_role3", "後壁", "Rear wall");
    I18n::reg("rmesh_role4", "床", "Floor");
    I18n::reg("rmesh_empty", "三角形がありません。", "There are no triangles.");
    I18n::reg("rmesh_unreadable",
        ".ofdx の acoustic.room.mesh を読めません (vertices と triangles は 3 の倍数"
        "個の数、name は文字列、smooth は true / false、alpha は数の並び)。ファイルを"
        "直すか、形状タブの「室をモデルから作る」で作り直してください。",
        "acoustic.room.mesh in the .ofdx cannot be read (vertices and triangles must "
        "be numbers in multiples of 3, name a string, smooth true / false, alpha a "
        "list of numbers). Fix the file, or build the room again under “Room from a "
        "model” in the Geometry tab.");
    I18n::reg("rmesh_toolarge",
        "三角形が %1 枚あります。使えるのは %2 枚までです。粗く書き出し直して"
        "ください。",
        "The mesh has %1 triangles; the limit is %2. Export a coarser one.");
    I18n::reg("rmesh_badnumber", "頂点の座標に使えない数があります。",
              "A vertex has an unusable coordinate.");
    I18n::reg("rmesh_badindex",
        "部位 %1 の三角形が、無い頂点の番号を指しています。",
        "A triangle of part %1 refers to a vertex that does not exist.");
    I18n::reg("rmesh_badrole",
        "部位 %1 の役割 (床・天井・側壁・後壁) が決まっていません。",
        "Part %1 has no role (floor, ceiling, side wall or rear wall).");
    I18n::reg("rmesh_open",
        "閉じた形ではありません。穴またはすき間の辺が %1 本あります (最初の 1 本は "
        "%2 — %3 m)。隣り合う面の頂点がそろっていない場合もこうなります。穴は形が"
        "変わるので自動では塞ぎません。元のモデルを直してください。",
        "The shape is not closed: %1 edge(s) border a hole or a gap (the first is "
        "%2 — %3 m). This also happens when neighbouring faces do not share their "
        "vertices. Holes are not filled automatically because that changes the "
        "shape. Fix the source model.");
    I18n::reg("rmesh_crowded",
        " うち %1 本は 3 枚以上の面が集まる辺です。厚さ 0 の板で室を仕切っていると"
        "こうなります。板に厚みを付けるか、板を除いて障害物として置いてください。",
        " %1 of them are shared by three or more faces, as when a plate of zero "
        "thickness divides the room. Give the plate a thickness, or remove it and "
        "place an obstacle instead.");
    I18n::reg("rmesh_twisted",
        "面の向きがそろわない辺が %1 本あります (最初の 1 本は %2 — %3 m)。面どうしが"
        "突き抜けているか、裏返った面があります。元のモデルを直してください。",
        "At %1 edge(s) the faces do not turn the same way (the first is %2 — %3 m). "
        "Faces cut through each other, or some are flipped. Fix the source model.");
    I18n::reg("rmesh_novolume", "体積がありません (平らな形です)。",
              "The shape encloses no volume.");
    I18n::reg("rmesh_p_head",
        "室のメッシュが使えません: %1",
        "The room mesh cannot be used: %1");
    I18n::reg("rmesh_p_fill",
        "三角形メッシュの室と「室の一部」(埋め草 %1 個) は同時に使えません。形状タブの"
        "「室の形」で「直方体に戻す」を押すか、🔌 音響ソルバ連携タブの「室の一部」を"
        "外してください。",
        "A mesh room cannot be combined with “Part of room” geometries (%1 of them). "
        "Press “Back to a box” under Room shape in the Geometry tab, or clear “Part "
        "of room” in the Acoustic Solver tab.");
    I18n::reg("rmesh_p_range",
        "ソルバ領域 (メッシュ範囲) が室より各方向に 1 セル以上広くありません。室は "
        "X [%1, %2] · Y [%3, %4] · Z [%5, %6] m です。形状タブの「室をモデルから"
        "作る」で「メッシュ範囲を室に合わせる」を押してください。",
        "The solver region is not at least one cell wider than the room on every "
        "side. The room spans X [%1, %2] · Y [%3, %4] · Z [%5, %6] m. Press “Fit "
        "the solver region to the room” under Room from a model in the Geometry tab.");
    I18n::reg("rmesh_p_feed",
        "音源 #%1 の位置 (%2, %3, %4) が室の外です。音源を室内へ動かしてください。",
        "Source #%1 at (%2, %3, %4) is outside the room. Move the source.");
    I18n::reg("rmesh_p_point",
        "受音点 #%1 の位置 (%2, %3, %4) が室の外です。受音点を室内へ動かして"
        "ください。",
        "Receiver #%1 at (%2, %3, %4) is outside the room. Move the receiver.");
    I18n::reg("rmesh_p_feed_wall",
        "音源 #%1 の位置 (%2, %3, %4) が壁に近すぎます (1 mm 未満)。壁から離して"
        "ください。",
        "Source #%1 at (%2, %3, %4) is too close to a wall (under 1 mm). Move it "
        "away from the wall.");
    I18n::reg("rmesh_p_point_wall",
        "受音点 #%1 の位置 (%2, %3, %4) が壁に近すぎます (1 mm 未満)。壁から離して"
        "ください。",
        "Receiver #%1 at (%2, %3, %4) is too close to a wall (under 1 mm). Move it "
        "away from the wall.");
    I18n::reg("rmesh_w_coarse",
        "「%1」は隣の面と最大 %2 度折れています。曲面の反射の強さが狂うので、10 度"
        "以下 (目安 5 度) に割り直してください。",
        "“%1” bends by up to %2 degrees between neighbouring faces. That distorts "
        "the reflection level of a curved surface; use 10 degrees or less (about 5).");
    I18n::reg("rmesh_w_notsmooth",
        "「%1」は曲面を割った形に見えます (浅い角度で並ぶ面が %2 枚)。曲面なら「曲面」に"
        "印を付けてください。付けないと幾何音響の反射が数 dB 強く出ます。平らな板の並び"
        "なら、このままで構いません。",
        "“%1” looks like a curved surface split into flat faces (%2 faces at shallow "
        "angles). If it is curved, tick “Curved”; otherwise the geometric reflections "
        "come out several dB too strong. Leave it as it is for a row of flat panels.");
    I18n::reg("rmesh_w_size",
        "室の大きさが %1 × %2 × %3 m です。取り込んだモデルの単位 (mm / m など) を"
        "確かめてください。",
        "The room measures %1 x %2 x %3 m. Check the unit of the imported model "
        "(mm, m, ...).");
    I18n::reg("rmesh_w_spaces",
        "室が %1 個の空間に分かれています。空間の間を音は通りません。容積と表面積は"
        "合計です。",
        "The mesh encloses %1 separate spaces. No sound passes between them, and the "
        "volume and surface are their sum.");
    return true;
}();

const double kPi = 3.14159265358979323846;
const double kPlane = 1e-5;       // 同じ平面とみなす頂点のずれ [m]
const double kThin = 1e-3;        // 高さがこれより細い三角形は法線を信用しない [m]
const double kNoArea = 1e-12;     // [m²]

typedef std::array<double, 3> V3;

double dot(const double *a, const double *b)
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}
V3 cross(const double *a, const double *b)
{
    return { a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2],
             a[0] * b[1] - a[1] * b[0] };
}
V3 sub(const double *a, const double *b)
{
    return { a[0] - b[0], a[1] - b[1], a[2] - b[2] };
}

// 三角形の辺。a < b に並べ、書かれた向きを dir に残す
struct EdgeUse {
    int a, b, t, k, dir;
    bool operator<(const EdgeUse &o) const
    {
        if (a != o.a) return a < o.a;
        if (b != o.b) return b < o.b;
        if (t != o.t) return t < o.t;
        return k < o.k;
    }
};
std::vector<EdgeUse> sortedEdges(const std::vector<int> &t)
{
    std::vector<EdgeUse> e;
    e.reserve(t.size());
    for (std::size_t i = 0; i < t.size(); ++i) {
        const std::size_t f = i / 3 * 3;
        const int a = t[i], b = t[f + (i % 3 + 1) % 3];
        e.push_back({ std::min(a, b), std::max(a, b), int(i / 3), int(i % 3),
                      a < b ? 1 : -1 });
    }
    std::sort(e.begin(), e.end());
    return e;
}
// 同じ辺を使う範囲 [i, j) ごとに f を呼ぶ。同じ頂点を 2 回使う辺は飛ばす
template <typename F> void eachEdge(const std::vector<EdgeUse> &e, F f)
{
    for (std::size_t i = 0, j; i < e.size(); i = j) {
        for (j = i; j < e.size() && e[j].a == e[i].a && e[j].b == e[i].b; ++j) {}
        if (e[i].a != e[i].b) f(i, j);
    }
}

int root(std::vector<int> &uf, int i)
{
    while (uf[std::size_t(i)] != i)
        i = uf[std::size_t(i)] = uf[std::size_t(uf[std::size_t(i)])];
    return i;
}
void join(std::vector<int> &uf, int a, int b)
{
    a = root(uf, a);
    b = root(uf, b);
    if (a != b) uf[std::size_t(std::max(a, b))] = std::min(a, b);
}

double pointTriangle(const double p[3], const double *a, const double *b,
                     const double *c)
{
    // 最も近い点を、頂点・辺・面の領域に分けて求める (Ericson, 2005)
    const V3 ab = sub(b, a), ac = sub(c, a), ap = sub(p, a);
    const double d1 = dot(ab.data(), ap.data()), d2 = dot(ac.data(), ap.data());
    const V3 bp = sub(p, b), cp = sub(p, c);
    const double d3 = dot(ab.data(), bp.data()), d4 = dot(ac.data(), bp.data());
    const double d5 = dot(ab.data(), cp.data()), d6 = dot(ac.data(), cp.data());
    const double vc = d1 * d4 - d3 * d2, vb = d5 * d2 - d1 * d6,
                 va = d3 * d6 - d5 * d4;
    double v = 0.0, w = 0.0;
    if (d1 <= 0.0 && d2 <= 0.0) {}
    else if (d3 >= 0.0 && d4 <= d3) v = 1.0;
    else if (d6 >= 0.0 && d5 <= d6) w = 1.0;
    else if (vc <= 0.0 && d1 >= 0.0 && d3 <= 0.0) v = d1 / (d1 - d3);
    else if (vb <= 0.0 && d2 >= 0.0 && d6 <= 0.0) w = d2 / (d2 - d6);
    else if (va <= 0.0 && d4 - d3 >= 0.0 && d5 - d6 >= 0.0) {
        w = (d4 - d3) / ((d4 - d3) + (d5 - d6));
        v = 1.0 - w;
    } else {
        const double s = va + vb + vc;
        if (s != 0.0) { v = vb / s; w = vc / s; }
    }
    double r = 0.0;
    for (int k = 0; k < 3; ++k) {
        const double q = a[k] + v * ab[std::size_t(k)] + w * ac[std::size_t(k)]
                       - p[k];
        r += q * q;
    }
    return std::sqrt(r);
}

QString num(double v) { return QString::number(v, 'g', 6); }
QString point(const double p[3])
{
    return QStringLiteral("(%1, %2, %3)").arg(QString::number(p[0], 'g', 4),
                                              QString::number(p[1], 'g', 4),
                                              QString::number(p[2], 'g', 4));
}
const char *roleKey(int role)
{
    static const char *k[] = { "rmesh_room", "rmesh_role1", "rmesh_role2",
                               "rmesh_role3", "rmesh_role4" };
    return k[role >= 1 && role <= 4 ? role : 0];
}

} // namespace

// ── 位相と向き ──────────────────────────────────────────────────────────────
Model::Model(const Mesh &mesh) : m_mesh(mesh)
{
    Check &c = m_check;
    if (!mesh.unreadable.isUndefined()) {
        c.status = Check::Status::Unreadable;
        return;
    }
    long long nt = 0;
    for (const Part &q : mesh.parts) nt += q.triangles.size() / 3;
    c.triangles = int(std::min<long long>(nt, std::numeric_limits<int>::max()));
    if (nt == 0 || mesh.vertices.size() < 3) return;                  // Empty
    if (nt > kMaxTriangles || mesh.vertices.size() / 9 > kMaxTriangles) {
        c.status = Check::Status::TooLarge;
        return;
    }
    for (double v : mesh.vertices)
        if (!(std::abs(v) < 1e6)) {
            c.status = Check::Status::BadNumber;
            return;
        }
    const int nv = mesh.vertices.size() / 3;
    m_t.reserve(3 * std::size_t(nt));
    m_part.reserve(std::size_t(nt));
    for (int p = 0; p < mesh.parts.size(); ++p) {
        const QVector<int> &t = mesh.parts[p].triangles;
        for (int i = 0; i + 2 < t.size(); i += 3) {
            for (int k = 0; k < 3; ++k) {
                if (t[i + k] < 0 || t[i + k] >= nv) {
                    c.status = Check::Status::BadIndex;
                    c.part = p + 1;
                    m_t.clear();
                    m_part.clear();
                    return;
                }
                m_t.push_back(t[i + k]);
            }
            m_part.push_back(p);
        }
    }
    topology();
    if (c.status != Check::Status::Ok) return;
    for (int p = 0; p < mesh.parts.size(); ++p)
        if (mesh.parts[p].role < 1 || mesh.parts[p].role > 4) {
            c.status = Check::Status::BadRole;
            c.part = p + 1;
            return;
        }
}

const double *Model::vert(int tri, int k) const
{
    return m_mesh.vertices.constData()
         + 3 * std::size_t(m_t[3 * std::size_t(tri) + std::size_t(k)]);
}

double Model::angle(int t, int u) const
{
    const double c = dot(&m_n[3 * std::size_t(t)], &m_n[3 * std::size_t(u)]);
    return std::acos(std::max(-1.0, std::min(1.0, c))) * 180.0 / kPi;
}

void Model::topology()
{
    Check &c = m_check;
    const int nt = triangleCount();
    m_n.assign(3 * std::size_t(nt), 0.0);
    m_area.assign(std::size_t(nt), 0.0);
    m_thin.assign(std::size_t(nt), 0);
    m_nb.assign(3 * std::size_t(nt), -1);
    for (int k = 0; k < 3; ++k) {
        c.lo[k] = std::numeric_limits<double>::max();
        c.hi[k] = -c.lo[k];
    }
    for (int t = 0; t < nt; ++t) {
        const double *a = vert(t, 0), *b = vert(t, 1), *q = vert(t, 2);
        const V3 e1 = sub(b, a), e2 = sub(q, a), e3 = sub(q, b);
        const V3 n = cross(e1.data(), e2.data());
        const double l = std::sqrt(dot(n.data(), n.data()));
        const double longest = std::sqrt(std::max({ dot(e1.data(), e1.data()),
            dot(e2.data(), e2.data()), dot(e3.data(), e3.data()) }));
        const std::size_t i = std::size_t(t);
        m_area[i] = 0.5 * l;
        m_thin[i] = m_area[i] < kNoArea || l < kThin * longest;
        for (int k = 0; k < 3; ++k) {
            if (l > 0.0) m_n[3 * i + std::size_t(k)] = n[std::size_t(k)] / l;
            c.lo[k] = std::min({ c.lo[k], a[k], b[k], q[k] });
            c.hi[k] = std::max({ c.hi[k], a[k], b[k], q[k] });
        }
        c.surface += m_area[i];
    }

    std::vector<int> uf(std::size_t(nt), 0);
    for (int t = 0; t < nt; ++t) uf[std::size_t(t)] = t;
    const std::vector<EdgeUse> e = sortedEdges(m_t);
    int open = 0, twist = 0, crowded = 0;
    std::size_t at = 0;
    eachEdge(e, [&](std::size_t i, std::size_t j) {
        int sum = 0;
        for (std::size_t q = i; q < j; ++q) {
            sum += e[q].dir;
            join(uf, e[i].t, e[q].t);
        }
        if ((j - i) % 2) {
            if (open++ == 0) at = i;
            if (j - i > 1) ++crowded;
        }
        else if (sum != 0) { if (twist++ == 0 && open == 0) at = i; }
        else if (j - i == 2) {
            m_nb[3 * std::size_t(e[i].t) + std::size_t(e[i].k)] = e[i + 1].t;
            m_nb[3 * std::size_t(e[i + 1].t) + std::size_t(e[i + 1].k)] = e[i].t;
        }
    });
    m_comp.assign(std::size_t(nt), -1);
    for (int t = 0; t < nt; ++t) {
        const int r = root(uf, t);
        if (m_comp[std::size_t(r)] < 0) {
            m_comp[std::size_t(r)] = int(m_tris.size());
            m_tris.emplace_back();
        }
        m_comp[std::size_t(t)] = m_comp[std::size_t(r)];
        m_tris[std::size_t(m_comp[std::size_t(t)])].push_back(t);
    }
    if (open || twist) {                       // 室の側は決まらない
        c.status = open ? Check::Status::Open : Check::Status::Twisted;
        c.edges = open ? open : twist;
        c.crowded = crowded;
        for (int k = 0; k < 3; ++k) {
            c.at[0][k] = m_mesh.vertices[3 * e[at].a + k];
            c.at[1][k] = m_mesh.vertices[3 * e[at].b + k];
        }
        return;
    }
    sides();
    double box = 1.0;
    for (int k = 0; k < 3; ++k) box *= c.hi[k] - c.lo[k];
    c.status = c.volume > 1e-9 * box ? Check::Status::Ok : Check::Status::NoVolume;
}

// 組 (つながった面) ごとに、囲む体積の符号と入れ子の深さから室の側を決める。
// 深さが偶数の面は中が室、奇数の面 (柱など) は外が室
void Model::sides()
{
    Check &c = m_check;
    const std::size_t nc = m_tris.size();
    const double mid[3] = { 0.5 * (c.lo[0] + c.hi[0]), 0.5 * (c.lo[1] + c.hi[1]),
                            0.5 * (c.lo[2] + c.hi[2]) };
    m_box.assign(6 * nc, 0.0);
    m_side.assign(nc, 1.0);
    std::vector<double> vol(nc, 0.0);
    for (std::size_t g = 0; g < nc; ++g) {
        double *b = &m_box[6 * g];
        for (int k = 0; k < 3; ++k) {
            b[k] = std::numeric_limits<double>::max();
            b[3 + k] = -b[k];
        }
        for (int t : m_tris[g]) {
            for (int i = 0; i < 3; ++i)
                for (int k = 0; k < 3; ++k) {
                    b[k] = std::min(b[k], vert(t, i)[k]);
                    b[3 + k] = std::max(b[3 + k], vert(t, i)[k]);
                }
            const V3 r = sub(vert(t, 0), mid);
            vol[g] += m_area[std::size_t(t)]
                    * dot(r.data(), &m_n[3 * std::size_t(t)]) / 3.0;
        }
    }
    for (std::size_t g = 0; g < nc; ++g) {
        int depth = 0;
        for (std::size_t h = 0; h < nc; ++h) {
            bool in = h != g;
            for (int k = 0; in && k < 3; ++k)
                in = m_box[6 * g + std::size_t(k)] >= m_box[6 * h + std::size_t(k)]
                  && m_box[6 * g + 3 + std::size_t(k)]
                         <= m_box[6 * h + 3 + std::size_t(k)];
            if (!in) continue;
            for (int t : m_tris[g]) {          // 面に載っている点では決めない
                const double w = std::abs(winding(int(h), vert(t, 0)));
                if (w > 0.1 && w < 0.9) continue;
                if (w >= 0.9) ++depth;
                break;
            }
        }
        const bool room = depth % 2 == 0;      // 中が室
        c.volume += room ? std::abs(vol[g]) : -std::abs(vol[g]);
        if (room) ++c.spaces;
        m_side[g] = ((vol[g] > 0.0) == room) ? -1.0 : 1.0;
    }
}

// 組 comp が点 p を囲む回数 (立体角の和 / 4π)
double Model::winding(int comp, const double p[3]) const
{
    double sum = 0.0;
    for (int t : m_tris[std::size_t(comp)]) {
        const V3 a = sub(vert(t, 0), p), b = sub(vert(t, 1), p),
                 q = sub(vert(t, 2), p);
        const double la = std::sqrt(dot(a.data(), a.data())),
                     lb = std::sqrt(dot(b.data(), b.data())),
                     lq = std::sqrt(dot(q.data(), q.data()));
        const V3 bq = cross(b.data(), q.data());
        const double num = dot(a.data(), bq.data());
        const double den = la * lb * lq + dot(a.data(), b.data()) * lq
                         + dot(b.data(), q.data()) * la
                         + dot(q.data(), a.data()) * lb;
        if (num != 0.0 || den < 0.0) sum += 2.0 * std::atan2(num, den);
    }
    return sum / (4.0 * kPi);
}

bool Model::contains(double x, double y, double z) const
{
    if (m_side.empty()) return false;          // 閉じていない形に中は無い
    const double p[3] = { x, y, z };
    int n = 0;
    for (std::size_t g = 0; g < m_tris.size(); ++g) {
        bool in = true;
        for (std::size_t k = 0; in && k < 3; ++k)
            in = p[k] >= m_box[6 * g + k] && p[k] <= m_box[6 * g + 3 + k];
        if (in && std::abs(winding(int(g), p)) > 0.5) ++n;
    }
    return n % 2 == 1;
}

double Model::wallDistance(double x, double y, double z) const
{
    const double p[3] = { x, y, z };
    double d = std::numeric_limits<double>::max();
    for (int t = 0; t < triangleCount(); ++t)
        d = std::min(d, pointTriangle(p, vert(t, 0), vert(t, 1), vert(t, 2)));
    return d;
}

std::vector<int> Model::faces(bool flat, int *count) const
{
    const int nt = triangleCount();
    const double limit = flat ? 0.9999 : std::cos(kCreaseDeg * kPi / 180.0);
    std::vector<int> id(std::size_t(nt), -1);
    // 三角形と、隣と比べる法線を持つ三角形。細い三角形の法線は丸めで決まるので、
    // その手前の面の法線を持ち越す (細い三角形を通って角を越えないように)
    std::vector<std::pair<int, int>> stack;
    *count = 0;
    for (int pass = 0; pass < 2; ++pass)       // 細い三角形から始めるのは最後
        for (int s = 0; s < nt; ++s) {
            if (id[std::size_t(s)] >= 0 || (pass == 0 && m_thin[std::size_t(s)]))
                continue;
            const double d0 = dot(normal(s), vert(s, 0));
            id[std::size_t(s)] = *count;
            stack.assign(1, std::make_pair(s, s));
            while (!stack.empty()) {
                const std::pair<int, int> at = stack.back();
                stack.pop_back();
                for (std::size_t k = 0; k < 3; ++k) {
                    const int u = m_nb[3 * std::size_t(at.first) + k];
                    if (u < 0 || id[std::size_t(u)] >= 0 || partOf(u) != partOf(s))
                        continue;
                    const bool thin = m_thin[std::size_t(u)] != 0;
                    bool in = thin || m_thin[std::size_t(at.second)]
                           || dot(normal(at.second), normal(u)) >= limit;
                    for (int i = 0; flat && in && i < 3; ++i)
                        in = std::abs(dot(normal(s), vert(u, i)) - d0) <= kPlane;
                    if (!in) continue;
                    id[std::size_t(u)] = *count;
                    stack.push_back(std::make_pair(u, flat || thin ? at.second : u));
                }
            }
            ++*count;
        }
    return id;
}

// 室の側を向く単位法線 → 役割。ちょうど 45 度は丸め誤差に左右されないように、
// 天井・床と側壁の方に決める
static int roleOf(const double n[3])
{
    if (std::abs(n[2]) >= 0.7) return n[2] > 0.0 ? 4 : 1;
    return std::abs(n[0]) > 1.02 * std::abs(n[1]) ? 3 : 2;
}

QVector<PartInfo> Model::parts() const
{
    QVector<PartInfo> out(m_mesh.parts.size());
    const int nt = triangleCount();
    std::vector<std::array<double, 5>> cls(std::size_t(out.size()));
    for (auto &a : cls) a.fill(0.0);
    for (int t = 0; t < nt; ++t) {
        const std::size_t i = std::size_t(t);
        PartInfo &q = out[m_part[i]];
        const double s = m_side.empty() ? 0.0 : m_side[std::size_t(m_comp[i])];
        double n[3];
        for (int k = 0; k < 3; ++k) {
            n[k] = s * normal(t)[k];
            q.facing[k] += m_area[i] * n[k];
        }
        ++q.triangles;
        q.area += m_area[i];
        if (s == 0.0) continue;
        cls[std::size_t(m_part[i])][std::size_t(roleOf(n))] += m_area[i];
    }

    int nf = 0;
    const std::vector<int> flat = faces(true, &nf);
    std::vector<int> bends(std::size_t(nf), -1);        // 隣と浅く折れる面 → 部位
    for (int t = 0; t < nt; ++t)
        for (std::size_t k = 0; k < 3; ++k) {
            const int u = m_nb[3 * std::size_t(t) + k];
            if (u < t || partOf(u) != partOf(t) || m_thin[std::size_t(t)]
                || m_thin[std::size_t(u)]
                || flat[std::size_t(t)] == flat[std::size_t(u)]) continue;
            const double a = angle(t, u);
            PartInfo &q = out[partOf(t)];
            if (a <= kCreaseDeg) q.bend = std::max(q.bend, a);
            if (a < kFacetDeg)
                bends[std::size_t(flat[std::size_t(t)])] =
                    bends[std::size_t(flat[std::size_t(u)])] = partOf(t);
        }
    for (int p : bends) if (p >= 0) ++out[p].facets;

    for (int p = 0; p < out.size(); ++p) {
        PartInfo &q = out[p];
        const auto &a = cls[std::size_t(p)];
        if (!(q.area > 0.0)) continue;
        for (double &x : q.facing) x /= q.area;
        const double l = std::sqrt(dot(q.facing, q.facing));
        if (l >= 0.1) {
            const double u[3] = { q.facing[0] / l, q.facing[1] / l, q.facing[2] / l };
            q.role = roleOf(u);
        } else {                               // 打ち消し合う : 面積の一番広い向き
            for (std::size_t r = 1; r <= 4; ++r)
                if (a[r] > 1.02 * a[std::size_t(q.role)]) q.role = int(r);
        }
        q.mixed = a[1] >= 0.05 * q.area && a[4] >= 0.05 * q.area;
    }
    return out;
}

QVector<Part> Model::divided(Split split, bool grouped) const
{
    const int nt = triangleCount(), np = m_mesh.parts.size();
    int nseg = 0, nflat = 0;
    std::vector<int> seg = faces(false, &nseg);

    // 壁からなめらかに続くかまぼこ天井のように、曲面の組に大きな平らな面が混じる
    // ときは、その面を別の組にする (曲面の 1 枚の大きさの 5 倍を超える面)
    {
        const std::vector<int> flat = faces(true, &nflat);
        std::vector<double> area(std::size_t(nflat), 0.0);
        std::vector<int> of(std::size_t(nflat), -1), cut(std::size_t(nflat), -1);
        for (int t = 0; t < nt; ++t) {
            const std::size_t f = std::size_t(flat[std::size_t(t)]);
            area[f] += m_area[std::size_t(t)];
            of[f] = seg[std::size_t(t)];
        }
        std::vector<std::vector<double>> sizes;
        sizes.resize(std::size_t(nseg));
        for (std::size_t f = 0; f < area.size(); ++f)
            sizes[std::size_t(of[f])].push_back(area[f]);
        std::vector<double> median(std::size_t(nseg), 0.0);
        for (std::size_t g = 0; g < sizes.size(); ++g) {
            std::vector<double> &z = sizes[g];
            if (int(z.size()) < 2 * kFacets) continue;   // 曲面と呼べるほど割れていない
            const auto mid = z.begin() + std::ptrdiff_t(z.size() / 2);
            std::nth_element(z.begin(), mid, z.end());
            median[g] = *mid;
        }
        for (std::size_t f = 0; f < area.size(); ++f)
            if (median[std::size_t(of[f])] > 0.0
                && area[f] > 5.0 * median[std::size_t(of[f])])
                cut[f] = nseg++;
        for (int t = 0; t < nt; ++t) {
            const int c = cut[std::size_t(flat[std::size_t(t)])];
            if (c >= 0) seg[std::size_t(t)] = c;
        }
    }

    // 組を部位にしてみて、向きと曲がり具合を見る
    Mesh pieces;
    pieces.vertices = m_mesh.vertices;
    pieces.parts.resize(nseg);
    std::vector<int> owner(std::size_t(nseg), 0);
    for (int t = 0; t < nt; ++t) {
        const int s = seg[std::size_t(t)];
        owner[std::size_t(s)] = partOf(t);
        for (int k = 0; k < 3; ++k)
            pieces.parts[s].triangles.push_back(vertexOf(t, k));
    }
    const QVector<PartInfo> info = parts(), piece = Model(pieces).parts();
    QVector<QVector<int>> mine(np);                    // 部位ごとの組を、広い順に
    for (int s = 0; s < nseg; ++s)
        if (piece[s].triangles > 0) mine[owner[std::size_t(s)]].push_back(s);
    for (QVector<int> &q : mine)
        std::stable_sort(q.begin(), q.end(), [&](int a, int b) {
            return piece[a].area > piece[b].area;
        });

    QVector<Split> mode(np, split);
    if (split == Split::Auto) {
        int total = 0;
        for (int p = 0; p < np; ++p) {
            double curved = 0.0;
            for (int s : mine[p]) if (piece[s].looksSmooth()) curved += piece[s].area;
            const bool blend = curved >= 0.05 * info[p].area
                            && curved <= 0.95 * info[p].area;
            mode[p] = grouped && !info[p].mixed && !blend ? Split::Part
                                                          : Split::Crease;
            total += mode[p] == Split::Part ? 1 : int(mine[p].size());
        }
        if (total > kAutoParts)
            for (Split &x : mode) if (x == Split::Crease) x = Split::Direction;
    }

    QVector<Part> out;
    for (int p = 0; p < np; ++p) {
        const QString own = m_mesh.parts[p].name;
        if (mode[p] == Split::Part) {
            Part q = m_mesh.parts[p];
            if (q.name.isEmpty()) q.name = I18n::tr("rmesh_room");
            out.push_back(q);
        } else if (mode[p] == Split::Crease) {
            for (int i = 0; i < mine[p].size(); ++i) {
                Part q = pieces.parts[mine[p][i]];
                q.name = !grouped ? I18n::tr("rmesh_face").arg(i + 1)
                       : mine[p].size() == 1 ? own
                       : own + QLatin1Char(' ') + QString::number(i + 1);
                out.push_back(q);
            }
        } else {
            for (int k = 0; k < 8; ++k) {              // 平らな面、曲面の順
                static const int kOrder[4] = { 4, 1, 2, 3 };
                const int role = kOrder[k % 4];
                Part q;
                for (int s : mine[p])
                    if (piece[s].role == role && piece[s].looksSmooth() == (k >= 4))
                        q.triangles += pieces.parts[s].triangles;
                if (q.triangles.isEmpty()) continue;
                q.name = I18n::tr(QLatin1String(roleKey(role)));
                if (k >= 4) q.name = I18n::tr("rmesh_curved").arg(q.name);
                if (grouped) q.name = own + QLatin1Char(' ') + q.name;
                out.push_back(q);
            }
        }
    }
    return out;
}

QVector<Model::Edge> Model::edges() const
{
    QVector<Edge> out;
    const std::vector<EdgeUse> e = sortedEdges(m_t);
    eachEdge(e, [&](std::size_t i, std::size_t j) {
        const int t = e[i].t, u = j - i == 2 ? e[i + 1].t : -1;
        const bool cut = u < 0 || m_part[std::size_t(t)] != m_part[std::size_t(u)];
        const double a = cut || m_thin[std::size_t(t)] || m_thin[std::size_t(u)]
            ? 0.0 : angle(t, u);
        if (!cut && a < 0.5) return;           // 平らな面の中の割り線
        out.push_back({ e[i].a, e[i].b, partOf(t), u < 0 ? -1 : partOf(u),
                        cut || a >= kFacetDeg });
    });
    return out;
}

// ── 取り込んだメッシュから室を作る ──────────────────────────────────────────
namespace {

struct VKey {
    qint64 x = 0, y = 0, z = 0;
    bool operator==(const VKey &o) const
    {
        return x == o.x && y == o.y && z == o.z;
    }
};
size_t qHash(const VKey &k, size_t seed = 0) noexcept
{
    return ::qHashMulti(seed, k.x, k.y, k.z);
}

// 頂点を溶接し (許容差は外接箱の対角の 1e-6)、潰れた三角形を捨てて、部品ごとの
// 部位にする。面積 0 でも 3 頂点が別なら残す (すき間を埋める三角形を捨てると
// 閉じた形が開いてしまう)
void weld(const ImportedMesh &src, Built &out)
{
    const int n = std::min(src.numTriangles, int(src.vertices.size() / 9));
    const float *p = src.vertices.constData();
    double lo[3], hi[3], diag = 0.0;
    for (int k = 0; k < 3; ++k) lo[k] = hi[k] = p[k];
    for (int i = 0; i < 3 * n; ++i)
        for (int k = 0; k < 3; ++k) {
            lo[k] = std::min(lo[k], double(p[3 * i + k]));
            hi[k] = std::max(hi[k], double(p[3 * i + k]));
        }
    for (int k = 0; k < 3; ++k) diag += (hi[k] - lo[k]) * (hi[k] - lo[k]);
    const double tol = std::max(1e-9, 1e-6 * std::sqrt(diag));

    const bool groups = src.hasGroups() && src.triGroup.size() >= n;
    out.mesh.parts.resize(groups ? src.groupNames.size() : 1);
    for (int g = 0; groups && g < src.groupNames.size(); ++g)
        out.mesh.parts[g].name = src.groupNames[g];

    QHash<VKey, int> seen;
    QSet<VKey> faces;
    seen.reserve(3 * n);
    faces.reserve(n);
    for (int t = 0; t < n; ++t) {
        int v[3];
        for (int k = 0; k < 3; ++k) {
            const float *q = p + 9 * std::size_t(t) + 3 * k;
            const VKey key{ qint64(std::llround(q[0] / tol)),
                            qint64(std::llround(q[1] / tol)),
                            qint64(std::llround(q[2] / tol)) };
            int found = seen.value(key, -1);
            for (int a = -1; a <= 1 && found < 0; ++a)
                for (int b = -1; b <= 1 && found < 0; ++b)
                    for (int c = -1; c <= 1 && found < 0; ++c)
                        found = seen.value({ key.x + a, key.y + b, key.z + c }, -1);
            if (found < 0) {
                found = out.mesh.vertices.size() / 3;
                seen.insert(key, found);
                // 単精度の端数を残さない (1 μm に丸める)
                for (int i = 0; i < 3; ++i)
                    out.mesh.vertices.push_back(
                        std::round(double(q[i]) * 1e6) / 1e6 + 0.0);
            }
            v[k] = found;
        }
        if (v[0] == v[1] || v[1] == v[2] || v[2] == v[0]) {
            ++out.removed;
            continue;
        }
        // 両面で書き出したモデルなど、同じ面が 2 枚あれば 1 枚にする (形は同じ)
        VKey tri{ v[0], v[1], v[2] };
        if (tri.x > tri.y) std::swap(tri.x, tri.y);
        if (tri.y > tri.z) std::swap(tri.y, tri.z);
        if (tri.x > tri.y) std::swap(tri.x, tri.y);
        if (faces.contains(tri)) {
            ++out.doubled;
            continue;
        }
        faces.insert(tri);
        const int g = groups ? src.triGroup[t] : 0;
        if (g < 0 || g >= out.mesh.parts.size()) continue;
        for (int i : v) out.mesh.parts[g].triangles.push_back(i);
    }
    for (int g = out.mesh.parts.size() - 1; g >= 0; --g)
        if (out.mesh.parts[g].triangles.isEmpty()) out.mesh.parts.removeAt(g);
}

// 辺を共有する 2 枚が逆向きにたどるように裏返し、つながった面ごとに外向きへ
// そろえる (ソルバーはどちら向きでも受け付けるが、そろっていることが条件)
void unify(Built &out)
{
    std::vector<int> t;
    for (const Part &q : out.mesh.parts)
        t.insert(t.end(), q.triangles.begin(), q.triangles.end());
    const std::size_t nt = t.size() / 3;
    std::vector<int> nb(3 * nt, -1);           // 隣の三角形 (同じ向きなら -2 - 番号)
    const std::vector<EdgeUse> e = sortedEdges(t);
    eachEdge(e, [&](std::size_t i, std::size_t j) {
        if (j - i != 2) return;
        const bool same = e[i].dir == e[i + 1].dir;
        for (int s = 0; s < 2; ++s) {
            const EdgeUse &a = e[i + std::size_t(s)], &b = e[i + std::size_t(1 - s)];
            nb[3 * std::size_t(a.t) + std::size_t(a.k)] = same ? -2 - b.t : b.t;
        }
    });
    std::vector<signed char> flip(nt, -1);
    std::vector<int> group;
    const double *v = out.mesh.vertices.constData();
    for (std::size_t s = 0; s < nt; ++s) {
        if (flip[s] >= 0) continue;
        flip[s] = 0;
        group.assign(1, int(s));
        double vol = 0.0;
        for (std::size_t i = 0; i < group.size(); ++i) {
            const std::size_t f = std::size_t(group[i]);
            const double *o = v + 3 * std::size_t(t[3 * s]);
            const V3 a = sub(v + 3 * std::size_t(t[3 * f]), o),
                     b = sub(v + 3 * std::size_t(t[3 * f + 1]), o),
                     c = sub(v + 3 * std::size_t(t[3 * f + 2]), o);
            const V3 bc = cross(b.data(), c.data());
            vol += (flip[f] ? -1.0 : 1.0) * dot(a.data(), bc.data());
            for (std::size_t k = 0; k < 3; ++k) {
                const int u = nb[3 * f + k];
                if (u == -1) continue;
                const std::size_t w = std::size_t(u < 0 ? -2 - u : u);
                if (flip[w] >= 0) continue;
                flip[w] = char(u < 0 ? !flip[f] : flip[f]);
                group.push_back(int(w));
            }
        }
        if (vol < 0.0) for (int f : group) flip[std::size_t(f)] ^= 1;
    }
    std::size_t i = 0;
    for (Part &q : out.mesh.parts)
        for (int k = 0; k + 2 < q.triangles.size(); k += 3, ++i)
            if (flip[i]) {
                std::swap(q.triangles[k + 1], q.triangles[k + 2]);
                ++out.flipped;
            }
}

} // namespace

Built build(const ImportedMesh &src, Split split)
{
    Built out;
    const int n = std::min(src.numTriangles, int(src.vertices.size() / 9));
    out.check.triangles = std::max(n, 0);
    if (n <= 0) return out;                                          // Empty
    if (n > kMaxTriangles) {
        out.check.status = Check::Status::TooLarge;
        return out;
    }
    for (int i = 0; i < 9 * n; ++i)
        if (!(std::abs(src.vertices[i]) < 1e6f)) {
            out.check.status = Check::Status::BadNumber;
            return out;
        }
    const bool grouped = src.hasGroups() && src.triGroup.size() >= n;
    weld(src, out);
    unify(out);
    for (Part &q : out.mesh.parts) q.role = 4;      // 点検のための仮の役割
    const Model whole(out.mesh);
    out.check = whole.check();
    if (!out.check.ok()) return out;

    out.mesh.parts = whole.divided(split, grouped);
    const QVector<PartInfo> info = Model(out.mesh).parts();
    for (int p = 0; p < out.mesh.parts.size(); ++p) {
        out.mesh.parts[p].role = info[p].role;
        out.mesh.parts[p].smooth = info[p].looksSmooth();
    }
    return out;
}

int carryOver(const Mesh &from, Mesh &to)
{
    // 三角形を、頂点番号の一番小さい所から書いた形で比べる (裏返しは同じとみなす)
    const auto tidy = [](const QVector<int> &t) {
        QVector<int> out(t.size() / 3 * 3);
        for (int i = 0; i + 2 < t.size(); i += 3) {
            int v[3] = { t[i], t[i + 1], t[i + 2] };
            std::sort(v, v + 3);
            for (int k = 0; k < 3; ++k) out[i + k] = v[k];
        }
        return out;
    };
    std::vector<QVector<int>> old;
    for (const Part &q : from.parts) old.push_back(tidy(q.triangles));
    int n = 0;
    std::vector<int> order;                    // 前の並びでの位置
    for (Part &q : to.parts) {
        const QVector<int> t = tidy(q.triangles);
        std::size_t i = 0;
        while (i < old.size() && old[i] != t) ++i;
        if (i == old.size()) continue;
        Part r = from.parts[int(i)];
        r.triangles = q.triangles;
        q = r;
        order.push_back(int(i));
        ++n;
    }
    // 全部そのままなら、並びも前と同じにする (面積の順は丸めで入れ替わる)
    if (n == to.parts.size() && n == from.parts.size()) {
        QVector<Part> sorted(to.parts.size());
        for (int i = 0; i < n; ++i) sorted[order[std::size_t(i)]] = to.parts[i];
        to.parts = sorted;
    }
    return n;
}

// ── 室を囲む格子 ────────────────────────────────────────────────────────────
Grid fitGrid(const double lo[3], const double hi[3], double cell)
{
    Grid g;
    if (!(cell > 0.0)) return g;
    for (int a = 0; a < 3; ++a) {
        const double span = (hi[a] - lo[a]) / cell;
        if (!(span >= 0.0) || span > 1e6) return Grid();
        // 室の下端を格子線に載せる。上端がちょうど格子線なら余分に足さない
        // (丸めの余裕は、ソルバーが 1 セルの判定に許す 1e-6 セルより小さく取る)
        g.n[a] = int(std::ceil(span - 1e-7)) + 2;
        g.lo[a] = lo[a] - cell;
        g.hi[a] = g.lo[a] + g.n[a] * cell;
    }
    g.cell = cell;
    return g;
}

double suggestCell(const double lo[3], const double hi[3])
{
    static const double kNice[] = { 0.001, 0.002, 0.0025, 0.005, 0.01, 0.02,
                                    0.025, 0.04, 0.05, 0.1, 0.125, 0.2, 0.25,
                                    0.4, 0.5, 1.0, 2.0, 5.0, 10.0 };
    for (double c : kNice) {
        const Grid g = fitGrid(lo, hi, c);
        if (g.cell > 0.0 && g.cells() <= 4000000LL) return c;
    }
    return kNice[sizeof(kNice) / sizeof(kNice[0]) - 1];
}

void applyGrid(Project &p, const Grid &g)
{
    if (!(g.cell > 0.0)) return;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { g.lo[a], g.hi[a] };
        p.mesh(a).divs = { g.n[a] };
    }
}

bool gridFits(const Project &p, const Check &c)
{
    double dx = std::numeric_limits<double>::max();
    for (int a = 0; a < 3; ++a) {
        if (!p.mesh(a).isValid()) return false;
        dx = std::min(dx, p.mesh(a).minSpacing());
    }
    for (int a = 0; a < 3; ++a)
        if (c.lo[a] < p.mesh(a).min() + dx * (1.0 - 1e-6)
            || c.hi[a] > p.mesh(a).max() - dx * (1.0 - 1e-6)) return false;
    return true;
}

// ── 利用者向けの文 ──────────────────────────────────────────────────────────
QString describe(const Check &c)
{
    switch (c.status) {
        case Check::Status::Ok:         return QString();
        case Check::Status::Empty:      return I18n::tr("rmesh_empty");
        case Check::Status::Unreadable: return I18n::tr("rmesh_unreadable");
        case Check::Status::TooLarge:
            return I18n::tr("rmesh_toolarge").arg(c.triangles).arg(kMaxTriangles);
        case Check::Status::BadNumber:  return I18n::tr("rmesh_badnumber");
        case Check::Status::BadIndex:   return I18n::tr("rmesh_badindex").arg(c.part);
        case Check::Status::BadRole:    return I18n::tr("rmesh_badrole").arg(c.part);
        case Check::Status::Open: {
            QString s = I18n::tr("rmesh_open").arg(QString::number(c.edges),
                                                   point(c.at[0]), point(c.at[1]));
            if (c.crowded > 0) s += I18n::tr("rmesh_crowded").arg(c.crowded);
            return s;
        }
        case Check::Status::Twisted:
            return I18n::tr("rmesh_twisted").arg(QString::number(c.edges),
                                                 point(c.at[0]), point(c.at[1]));
        case Check::Status::NoVolume:   return I18n::tr("rmesh_novolume");
    }
    return QString();
}

QStringList problems(const Project &p)
{
    if (p.acoustic().roomMesh.isEmpty()) return QStringList();
    return problems(p, Model(p.acoustic().roomMesh));
}

QStringList problems(const Project &p, const Model &m)
{
    QStringList out;
    const Check &c = m.check();
    int fills = 0;
    for (const AcousticOpts::RoomFill &f : p.acoustic().roomFills)
        if (f.extra.value("enabled").toBool(true)) ++fills;
    if (fills > 0) out << I18n::tr("rmesh_p_fill").arg(fills);
    if (!c.ok()) {
        out << I18n::tr("rmesh_p_head").arg(describe(c));
        return out;
    }
    if (!gridFits(p, c))
        out << I18n::tr("rmesh_p_range").arg(num(c.lo[0]), num(c.hi[0]),
                                             num(c.lo[1]), num(c.hi[1]),
                                             num(c.lo[2]), num(c.hi[2]));
    const auto look = [&](bool feed, int i, double x, double y, double z) {
        const char *key = nullptr;
        if (!m.contains(x, y, z)) key = feed ? "rmesh_p_feed" : "rmesh_p_point";
        else if (m.wallDistance(x, y, z) < kWallGap)
            key = feed ? "rmesh_p_feed_wall" : "rmesh_p_point_wall";
        if (key)
            out << I18n::tr(QLatin1String(key))
                       .arg(QString::number(i + 1), num(x), num(y), num(z));
    };
    // 発火しない feed (multi_source オフの #2 以降) はソルバーも位置を調べない
    const int nf = p.acoustic().multiSource ? p.feeds().size()
                                            : qMin(1, int(p.feeds().size()));
    for (int i = 0; i < nf; ++i)
        look(true, i, p.feeds().at(i).x, p.feeds().at(i).y, p.feeds().at(i).z);
    for (int i = 0; i < p.probes().size(); ++i)
        look(false, i, p.probes().at(i).x, p.probes().at(i).y, p.probes().at(i).z);
    return out;
}

QStringList warnings(const Model &m)
{
    QStringList out;
    if (!m.check().ok()) return out;
    const QVector<PartInfo> info = m.parts();
    for (int p = 0; p < info.size(); ++p) {
        const Part &q = m.mesh().parts[p];
        const QString name = q.name.isEmpty() ? QString::number(p + 1) : q.name;
        if (q.smooth && info[p].bend > kCoarseDeg + 0.05)   // 座標の丸めのぶん
            out << I18n::tr("rmesh_w_coarse")
                       .arg(name, QString::number(info[p].bend, 'f', 1));
        if (!q.smooth && info[p].curved())
            out << I18n::tr("rmesh_w_notsmooth")
                       .arg(name, QString::number(info[p].facets));
    }
    if (m.check().spaces > 1)
        out << I18n::tr("rmesh_w_spaces").arg(m.check().spaces);
    const Check &c = m.check();
    const double size[3] = { c.hi[0] - c.lo[0], c.hi[1] - c.lo[1], c.hi[2] - c.lo[2] };
    const double most = std::max(size[0], std::max(size[1], size[2]));
    if (most < 1.0 || most > 500.0)                // mm と m の取り違え
        out << I18n::tr("rmesh_w_size").arg(size[0], 0, 'g', 4)
                   .arg(size[1], 0, 'g', 4).arg(size[2], 0, 'g', 4);
    return out;
}

} // namespace roommesh
} // namespace ofd
