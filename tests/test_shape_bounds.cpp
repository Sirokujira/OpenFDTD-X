// test_shape_bounds.cpp — 三角柱 (31〜33)・角錐台 (41〜43)・円錐台 (51〜53) の
// 外接範囲と、それを使う 4 か所 (メッシュのプレビュー・散乱の ka の半径・電極の寸法・
// 密度場の形状変換)。
//
// 以前は g[0..5] を X1 X2 Y1 Y2 Z1 Z2 とみなしていた。期待値は、下の表の g[] から
// 手で求めた範囲と、その範囲の直方体 (shape 1) を渡したときの表示から取る。
#include <QApplication>
#include <QFile>
#include <QImage>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <cmath>
#include <cstdio>

#include "I18n.h"
#include "core/Project.h"
#include "tabs/FamilySolverTab.h"
#include "tabs/OptimizeTab.h"
#include "tabs/ScatteringTab.h"
#include "widgets/MeshPreview.h"

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::fprintf(stderr, "FAIL: %s\n", qPrintable(what));
}

struct Case { int shape; double g[8]; double box[6]; };   // box = X1 X2 Y1 Y2 Z1 Z2
static const Case kCases[] = {
    {  1, { 2, 5, 9, 7, 11, 16 },               { 2, 5, 7, 9, 11, 16 } },
    {  2, { 5, 2, 7, 9, 11, 16 },               { 2, 5, 7, 9, 11, 16 } },
    { 11, { 2, 5, 7, 9, 16, 11 },               { 2, 5, 7, 9, 11, 16 } },
    { 12, { 2, 5, 7, 9, 11, 16 },               { 2, 5, 7, 9, 11, 16 } },
    { 13, { 2, 5, 7, 9, 11, 16 },               { 2, 5, 7, 9, 11, 16 } },
    // 柱軸の範囲 2 個、第 1 軸の座標 3 個、第 2 軸の座標 3 個
    { 31, { 2, 5, 8, 14, 11, 22, 26, 21 },      { 2, 5, 8, 14, 21, 26 } },
    { 32, { 5, 2, 8, 14, 11, 22, 26, 21 },      { 21, 26, 2, 5, 8, 14 } },
    { 33, { 2, 5, 14, 11, 8, 21, 22, 26 },      { 8, 14, 21, 26, 2, 5 } },
    // 軸の範囲 2 個、中心 2 個、g[0] 側の全幅 2 個、g[1] 側の全幅 2 個
    { 41, { 2, 5, 10, 20, 4, 2, 6, 8 },         { 2, 5, 7, 13, 16, 24 } },
    { 42, { 5, 2, 10, 20, 6, 8, 4, 2 },         { 16, 24, 2, 5, 7, 13 } },
    { 43, { 2, 5, 10, 20, 4, 8, 6, 2 },         { 7, 13, 16, 24, 2, 5 } },
    { 51, { 5, 2, 10, 20, 6, 2, 4, 8 },         { 2, 5, 7, 13, 16, 24 } },
    { 52, { 2, 5, 10, 20, 4, 2, 6, 8 },         { 16, 24, 2, 5, 7, 13 } },
    { 53, { 2, 5, 10, 20, 0, 8, 6, 0 },         { 7, 13, 16, 24, 2, 5 } },
};

static Geometry unit(int shape, const double *g, int n, const char *name,
                     double scale = 1.0, int material = 1)
{
    Geometry u;
    u.shape = shape;
    u.materialId = material;
    u.name = QString::fromLatin1(name);
    for (int i = 0; i < n; ++i) u.g[i] = g[i] * scale;
    return u;
}

static QImage preview(const Geometry &g, int plane)
{
    Project p;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { 0.0, 30.0 };
        p.mesh(a).divs = { 10 };
    }
    p.geometries() = { g };
    MeshPreview w(&p);
    w.resize(500, 400);
    w.setPlane(plane);
    return w.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

static QString electrodeText(const Geometry &g)
{
    Project p;
    p.geometries() = { g };
    FamilySolverTab tab(&p);
    for (const QTableWidget *t : tab.findChildren<QTableWidget *>())
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->columnCount() > 3 && t->item(r, 1) && t->item(r, 3)
                && t->item(r, 1)->text() == g.name)
                return t->item(r, 3)->text();
    return QString();
}

// 断面積のログがあるときに出る表の、電気サイズ ka
static double tableKa(const Geometry &g, const QString &ofd)
{
    Project p;
    p.geometries() = { g };
    p.setFilePath(ofd);
    ScatteringTab tab(&p);
    tab.refreshRcsResult();
    for (const QTableWidget *t : tab.findChildren<QTableWidget *>())
        if (t->columnCount() == 6 && t->rowCount() == 1 && t->item(0, 5)
            && t->horizontalHeaderItem(5)
            && t->horizontalHeaderItem(5)->text() == I18n::tr("sct_res_ka"))
            return t->item(0, 5)->text().toDouble();
    return -1;
}

// 「密度場を形状へ変換」を押した後の形状 (設計領域は既定の x, y = 0〜5 um, z = 0〜220 nm)
static QVector<Geometry> converted(const QVector<Geometry> &units)
{
    Project p;
    p.setActiveDomain(Domain::Optical);
    p.geometries() = units;
    OptimizeTab tab(&p);
    int pressed = 0;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("opz_topo_apply")) {
            b->setEnabled(true);          // 手法を「トポロジー」にする前は押せない
            b->click();
            ++pressed;
        }
    check(pressed == 1, "the conversion button is found");
    return p.geometries();
}

static int indexOf(const QVector<Geometry> &v, const char *name)
{
    for (int i = 0; i < v.size(); ++i)
        if (v[i].name == QLatin1String(name)) return i;
    return -1;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir dir;
    const QString ofd = dir.filePath("case.ofd");
    const double freq = 1e8, c0 = 299792458.0;
    {
        QFile log(dir.filePath("case.log"));
        check(log.open(QIODevice::WriteOnly), "the log can be written");
        log.write("=== cross section ===\n"
                  "  frequency[Hz] backward[m*m]  forward[m*m]\n"
                  "  1.00000e+08  1.0000e+00  2.0000e+00\n");
    }

    for (const Case &c : kCases) {
        const QString what = QString("shape %1: ").arg(c.shape);
        const Geometry g = unit(c.shape, c.g, 8, "u");
        const Geometry box = unit(1, c.box, 6, "u");
        double longest = 0;
        QStringList size;
        for (int a = 0; a < 3; ++a) {
            double lo = 0, hi = 0;
            g.bounds(a, &lo, &hi);
            check(lo == c.box[2 * a] && hi == c.box[2 * a + 1],
                  what + QString("range along axis %1").arg(a));
            const double len = c.box[2 * a + 1] - c.box[2 * a];
            longest = std::max(longest, len);
            size << QString::number(len);
        }
        for (int plane = 0; plane < 3; ++plane)
            check(preview(g, plane) == preview(box, plane),
                  what + QString("mesh preview, plane %1").arg(plane));
        check(electrodeText(g).endsWith(size.join(QString::fromUtf8(" × ")) + " m"),
              what + "electrode size: " + electrodeText(g));
        const double ka = 2 * std::acos(-1.0) * freq * (longest / 2) / c0;
        check(std::abs(tableKa(g, ofd) - ka) < 1e-3, what + "ka of the largest half size");
    }

    // メッシュのプレビューの見出し : 軸ごとの分割数と、その積
    {
        Project p;
        const int n[3] = { 10, 20, 30 };
        for (int a = 0; a < 3; ++a) {
            p.mesh(a).nodes = { 0.0, 1.0 };
            p.mesh(a).divs = { n[a] };
        }
        MeshPreview w(&p);
        const char *const want[3] = { "XY 平面メッシュ — X 10 × Y 20 = 200 cells",
                                      "YZ 平面メッシュ — Y 20 × Z 30 = 600 cells",
                                      "ZX 平面メッシュ — Z 30 × X 10 = 300 cells" };
        for (int plane = 0; plane < 3; ++plane) {
            w.setPlane(plane);
            check(w.title() == QString::fromUtf8(want[plane]), "heading: " + w.title());
        }
    }

    // 形状変換 (単位 um)
    const double slabG[6] = { 1, 4, 1, 4, 0, 0.22 };
    const double insideG[8] = { 0, 0.2, 2.5, 2.5, 1, 1, 1, 1 };        // 43 : 領域の中
    const double outsideG[8] = { 1, 2, 1, 2, 0.1, 0.05, 3, 4 };        // 33 : z が領域の外
    const Geometry slab = unit(1, slabG, 6, "slab", 1e-6, 2);
    const Geometry inside = unit(43, insideG, 8, "inside", 1e-6, 0);
    const Geometry outside = unit(33, outsideG, 8, "outside", 1e-6, 2);
    const QVector<Geometry> a = converted({ slab, inside, outside });
    check(a.size() > 2 && indexOf(a, "slab") < 0, "the box inside is replaced");
    check(indexOf(a, "outside") == 0, "a prism outside the region is not touched");
    check(indexOf(a, "inside") == a.size() - 1,
          "a frustum above the replaced box stays above the new boxes");
    const QVector<Geometry> b = converted({ inside, slab });
    check(b.size() > 1 && indexOf(b, "slab") < 0 && indexOf(b, "inside") == 0,
          "a frustum below the replaced box stays below");

    std::printf("shape_bounds: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
