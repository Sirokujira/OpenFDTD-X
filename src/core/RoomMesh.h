// RoomMesh.h — 三角形メッシュの室 (.ofdx acoustic.room.mesh — ADR-0019)。
//
// 閉じた三角形メッシュを室の境界にする。.ofd のメッシュ範囲は室を囲む箱に
// なり、壁としては使われない。ここには
//   - 取り込んだ 3D モデルから室を作る計算 (頂点の溶接・向きの統一・部位分け)
//   - ソルバーが受け付ける形かの点検、容積・表面積、点が室の中にあるかの判定
//   - .ofd のメッシュ範囲の計算
// を置く。GUI (Widgets) に依存しない純関数。点検の規則は OpenAcoustics の
// ga_mesh.c / mesh.c に合わせてある (別のプログラムなので実装は共有しない)。
// 穴は塞がない — 塞ぎ方は一意でなく、形が変わるため。
#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

#include <vector>

#include "Project.h"

namespace ofd {

struct ImportedMesh;

namespace roommesh {

typedef AcousticOpts::RoomMesh     Mesh;
typedef AcousticOpts::RoomMeshPart Part;

// ソルバーと同じ値
constexpr int    kMaxTriangles = 200000;
constexpr double kCreaseDeg = 30.0;    // これを超える折れ目は角
constexpr double kCoarseDeg = 10.0;    // 曲面の 1 枚がこれを超えると粗すぎる
constexpr double kFacetDeg  = 15.0;    // これより浅く折れる面が続けば曲面らしい
constexpr int    kFacets    = 4;       // それが何枚以上で注意を出すか
constexpr double kWallGap   = 1e-3;    // 音源・受音点と壁の最小の距離 [m]

// 形の点検。Ok でなければソルバーは受け付けない
struct Check {
    enum class Status {
        Ok, Empty, Unreadable, TooLarge, BadNumber, BadIndex, BadRole,
        Open,        // 奇数枚の三角形が使う辺がある (穴・すき間)
        Twisted,     // 隣り合う三角形の回りの向きがそろっていない
        NoVolume
    };
    Status status = Status::Empty;
    int    part = 0;                  // BadIndex / BadRole : 部位 (1 起点)
    int    edges = 0;                 // Open / Twisted : 辺の数
    int    crowded = 0;               // Open のうち 3 枚以上の面が集まる辺の数
    double at[2][3] = {{0, 0, 0}, {0, 0, 0}};   // その最初の辺の両端 [m]
    int    triangles = 0;
    int    spaces = 0;                // 閉じた空間の数 (2 以上 = 音が行き来しない)
    double volume = 0.0;              // [m³]
    double surface = 0.0;             // [m²]
    double lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};     // 外接箱
    bool ok() const { return status == Status::Ok; }
};

// 部位ごとの形 (表に出す値と、役割・曲面の見当)
struct PartInfo {
    int    triangles = 0;
    double area = 0.0;                // [m²]
    double facing[3] = {0, 0, 0};     // 室の側を向く法線の平均。打ち消し合えば短い
    int    role = 0;                  // 向きからの見当 (1 天井 / 2 側壁 / 3 後壁 / 4 床)
    bool   mixed = false;             // 床と天井の両方の向きを含む
    int    facets = 0;                // 15 度未満で隣と折れる平らな面の数
    double bend = 0.0;                // 30 度以下で折れる隣どうしの角度の最大 [度]
    bool   curved() const { return facets >= kFacets; }        // 注意を出す
    // 「曲面」の印の見当。4〜7 枚は反射板の並びとも読めるので、利用者に任せる
    bool   looksSmooth() const { return facets >= 2 * kFacets; }
};

// 部位の分け方
enum class Split {
    Auto,        // 部品分けがあれば部品ごと (床と天井、曲面と平らな面が混じる部品は
                 // 折れ目ごと)、無ければ折れ目ごと。kAutoParts を超えるなら向きごと
    Part,        // 取り込んだ部品ごと
    Crease,      // 部品をさらに折れ目 (30 度) で分ける
    Direction    // 部品をさらに向き (床・天井・側壁・後壁) で分ける。曲面は別にする
};
constexpr int kAutoParts = 40;

// 室の位相と向き。作るときに 1 回だけ数え、点検・判定・表示で使い回す
class Model {
public:
    explicit Model(const Mesh &mesh);

    const Check &check() const { return m_check; }
    // 点が室の中にあるか (閉じていない形では常に false)。柱など内側の面の中は外
    bool   contains(double x, double y, double z) const;
    double wallDistance(double x, double y, double z) const;
    QVector<PartInfo> parts() const;
    // 部位の分け直し。grouped = 今の部位が取り込んだ部品のとき (名前を引き継ぐ)
    QVector<Part> divided(Split split, bool grouped) const;

    // 表示用の辺 (頂点番号と、両側の部位)。sharp = 折れ目 (15 度以上)・部位の境
    struct Edge { int a, b, part, other; bool sharp; };
    QVector<Edge> edges() const;
    int  triangleCount() const { return int(m_part.size()); }
    int  vertexOf(int tri, int k) const { return m_t[3 * std::size_t(tri) + k]; }
    int  partOf(int tri) const { return m_part[std::size_t(tri)]; }
    const Mesh &mesh() const { return m_mesh; }

private:
    const double *vert(int tri, int k) const;
    const double *normal(int tri) const { return &m_n[3 * std::size_t(tri)]; }
    double angle(int t, int u) const;            // 隣どうしの法線の角度 [度]
    // つながった面の組 : flat = 同じ平面 / でなければ 30 度以下の折れ目でつながる面。
    // 部位はまたがない
    std::vector<int> faces(bool flat, int *count) const;
    double winding(int comp, const double p[3]) const;
    void   topology();
    void   sides();

    Mesh m_mesh;
    Check m_check;
    std::vector<int>    m_t, m_part, m_nb, m_comp;
    std::vector<double> m_n, m_area;             // 書かれた回りの法線と面積
    std::vector<char>   m_thin;                  // 細すぎて法線を信用しない
    std::vector<double> m_box, m_side;           // 組ごとの外接箱・室の側 (±1)
    std::vector<std::vector<int>> m_tris;        // 組ごとの三角形
};

struct Built {
    Mesh  mesh;                 // 役割・曲面の印は形からの見当
    Check check;                // Ok でなければ室にしない
    int   removed = 0;          // 溶接で潰れて捨てた三角形
    int   doubled = 0;          // 同じ 3 頂点の面が重なっていて捨てた三角形
    int   flipped = 0;          // 裏返した三角形
};
// 取り込んだメッシュ (配置・変換のあと、単位 m) から室を作る
Built build(const ImportedMesh &src, Split split = Split::Auto);
// 同じモデルから作り直したとき、三角形が同じ部位の名前・役割・曲面の印・材質を
// from から引き継ぐ。戻り値は引き継いだ部位の数
int   carryOver(const Mesh &from, Mesh &to);

// 室を囲む格子 : 室の外接箱の各方向に 1 セル以上を足す。下端は格子線に合わせる
struct Grid {
    double lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
    int    n[3] = {0, 0, 0};
    double cell = 0.0;
    long long cells() const { return static_cast<long long>(n[0]) * n[1] * n[2]; }
    double fmaxHz() const { return cell > 0.0 ? 343.0 / (10.0 * cell) : 0.0; }
};
Grid   fitGrid(const double lo[3], const double hi[3], double cell);
// 400 万セル以下に収まる一番細かい、きりのよい大きさ [m]
double suggestCell(const double lo[3], const double hi[3]);
void   applyGrid(Project &p, const Grid &g);
// .ofd のメッシュ範囲が、室より各方向に 1 セル以上広いか (ソルバーと同じ条件)
bool   gridFits(const Project &p, const Check &c);

// 起動を止める問題 (利用者向けの文)。室のメッシュが無ければ空
QStringList problems(const Project &p);
QStringList problems(const Project &p, const Model &m);
// 計算はできるが結果に効く注意 (粗い曲面・曲面の印の付け忘れ)
QStringList warnings(const Model &m);
// 点検の結果の文 (Ok なら空)
QString describe(const Check &c);

} // namespace roommesh
} // namespace ofd
