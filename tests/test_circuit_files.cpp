// test_circuit_files.cpp — 電子回路・光回路のファイルの取り込み
//
// 期待値は読み手と独立な道具の出力 (各データの隣の .py を参照):
//   layout/hier.gds       KLayout が書き、KLayout が面積を測った
//   pcb/board.kicad_pcb   KiCad 7.0.11 が書き、KiCad がネットごとの面積を測った
//   pcb/gerber/*          同じ基板を KiCad が Gerber / ドリルに書き出した
//   photonic/mzi.*        gdsfactory が書いた MZI のレイアウトとネットリスト
// SiEPIC の .spi だけは公開の書式に合わせた手書き (独立な書き手が無い)。
#include "I18n.h"
#include "core/Project.h"
#include "io/CircuitIO.h"
#include "io/GdsGeometry.h"
#include "io/GdsIO.h"
#include "io/PcbBoard.h"
#include "io/PhotonicNetlistIO.h"
#include "io/StrokePath.h"
#include "optics/PhotonicCircuit.h"
#include "tabs/CircuitSolversTab.h"
#include "tabs/LayoutGDSTab.h"
#include "tabs/SchematicTab.h"

#include <QApplication>
#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (!ok) { ++g_failures; std::printf("FAIL: %s\n", qPrintable(what)); }
}
static void near(double got, double want, double rel, const QString &what)
{
    check(std::fabs(got - want) <= rel * std::fabs(want),
          QStringLiteral("%1: got %2, want %3").arg(what).arg(got, 0, 'g', 9)
              .arg(want, 0, 'g', 9));
}

static QString data(const char *p)
{
    return QStringLiteral(OFDX_TEST_DATA "/") + QLatin1String(p);
}

// 直方体の平面形状の和集合の面積 [mm²] (重なりは 1 回だけ数える)
static double unionArea(const QVector<Geometry> &u, double z)
{
    struct R { double x0, x1, y0, y1; };
    QVector<R> r;
    QVector<double> xs;
    for (const Geometry &g : u) {
        if (g.materialId != 1 || z < g.g[4] || z > g.g[5]) continue;
        r << R{ g.g[0], g.g[1], g.g[2], g.g[3] };
        xs << g.g[0] << g.g[1];
    }
    std::sort(xs.begin(), xs.end());
    std::sort(r.begin(), r.end(), [](const R &a, const R &b) { return a.y0 < b.y0; });
    double area = 0;
    for (int i = 0; i + 1 < xs.size(); ++i) {
        const double w = xs[i + 1] - xs[i], xm = 0.5 * (xs[i] + xs[i + 1]);
        if (!(w > 0)) continue;
        double top = -1e9, len = 0;
        for (const R &q : r) {
            if (xm < q.x0 || xm > q.x1 || q.y1 <= top) continue;
            len += q.y1 - qMax(top, q.y0);
            top = q.y1;
        }
        area += w * len;
    }
    return area * 1e6;
}

static bool inside(const GdsPolygon &p, double x, double y)
{
    bool in = false;
    for (int i = 0, j = p.x_m.size() - 1; i < p.x_m.size(); j = i++)
        if ((p.y_m[i] > y) != (p.y_m[j] > y)
            && x < p.x_m[i] + (y - p.y_m[i]) * (p.x_m[j] - p.x_m[i])
                                  / (p.y_m[j] - p.y_m[i]))
            in = !in;
    return in;
}

static void testStroke()
{
    auto area = [](const QVector<QPointF> &p) {
        GdsPolygon g;
        for (const QPointF &q : p) { g.x_m << q.x(); g.y_m << q.y(); }
        return decomposePolygon(g).polygonArea;
    };
    const QVector<QPointF> l = { { 0, 0 }, { 10, 0 }, { 10, 5 } };
    near(area(strokePath(l, 0.5, StrokeCap::Flat)), 15, 1e-12, "stroke: L, flat ends");
    near(area(strokePath(l, 0.5, StrokeCap::Square)), 16, 1e-12, "stroke: square ends");
    near(area(strokePath(l, 0.5, StrokeCap::Flat, 2, 1)), 18, 1e-12, "stroke: extensions");
    near(area(strokePath(l, 0.5, StrokeCap::Round, 0, 0, 90)), 15 + 0.7853981634, 1e-4,
         "stroke: round ends");
    check(strokePath({ { 1, 1 }, { 1, 1 } }, 0.5, StrokeCap::Flat).isEmpty(),
          "stroke: a point has no outline");
}

static void testGds()
{
    GdsLibrary lib;
    QString err, top;
    check(GdsIO::load(data("layout/hier.gds"), lib, &err), "gds: loads " + err);
    check(GdsIO::topCells(lib) == QStringList{ "TOP" }, "gds: one top cell");
    const QVector<GdsPolygon> flat = GdsIO::flatten(lib, QString(), &top, &err);
    check(err.isEmpty() && top == "TOP", "gds: picks the top cell " + err);
    struct { int layer, dt, n; double area, x0, y0, x1, y1; } want[] = {
        { 1, 0, 18, 143.995776, -3, 7, 77, 184.732 },
        { 1, 10, 18, 0.359574, -0.1, 9.9, 75.1, 180.273 },
        { 41, 0, 4, 69.167758, 0, -40.672, 110.672, -19.750 },
    };
    for (const auto &w : want) {
        int n = 0;
        double a = 0, x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (const GdsPolygon &p : flat) {
            if (p.layer != w.layer || p.datatype != w.dt) continue;
            ++n;
            a += decomposePolygon(p).polygonArea * 1e12;
            for (int i = 0; i < p.x_m.size(); ++i) {
                x0 = qMin(x0, p.x_m[i] * 1e6); x1 = qMax(x1, p.x_m[i] * 1e6);
                y0 = qMin(y0, p.y_m[i] * 1e6); y1 = qMax(y1, p.y_m[i] * 1e6);
            }
        }
        const QString id = QStringLiteral("gds %1/%2").arg(w.layer).arg(w.dt);
        check(n == w.n, id + ": polygon count");
        near(a, w.area, w.dt == 10 ? 2e-3 : w.layer == 41 ? 1e-3 : 1e-4, id + ": area vs KLayout");
        check(std::fabs(x0 - w.x0) < 2e-3 && std::fabs(x1 - w.x1) < 2e-3
                  && std::fabs(y0 - w.y0) < 2e-3 && std::fabs(y1 - w.y1) < 2e-3,
              id + QStringLiteral(": bbox %1 %2 %3 %4").arg(x0).arg(y0).arg(x1).arg(y1));
    }
    // 向き: 60 × 60 の格子点のうち図形に入る数が KLayout と同じ
    int hits = 0;
    for (int i = 0; i < 60; ++i)
        for (int j = 0; j < 60; ++j) {
            const double x = -3000 + (2 * i + 1) * 80000 / 120 + 0.5;
            const double y = 7000 + (2 * j + 1) * 177732 / 120 + 0.5;
            for (const GdsPolygon &p : flat)
                if (p.layer == 1 && p.datatype == 0 && inside(p, x * 1e-9, y * 1e-9)) {
                    ++hits;
                    break;
                }
        }
    check(hits == 34, QStringLiteral("gds: %1 probe points hit, KLayout 34").arg(hits));
    check(lib.skipped == 1, "gds: the text is counted as skipped");

    // 実際の設計ツールの出力: KLayout が書く内部用のセルを最上位と間違えない
    GdsLibrary real;
    check(GdsIO::load(data("photonic/mzi.gds"), real, &err), "gds: gdsfactory MZI");
    double realArea = 0;
    const QVector<GdsPolygon> mzi = GdsIO::flatten(real, QString(), &top, &err);
    for (const GdsPolygon &p : mzi) realArea += decomposePolygon(p).polygonArea * 1e12;
    check(top.startsWith("mzi_") && mzi.size() == 16,
          QStringLiteral("gds: MZI top %1, %2 polygons").arg(top).arg(mzi.size()));
    near(realArea, 148.148712, 1e-6, "gds: MZI area vs KLayout");

    // 階段の刻み: 45° の帯は細かくすると元の面積・形に近づく
    GdsPolygon d;
    d.x_m = { 0, 1, 11, 10 };
    d.y_m = { 0, 0, 10, 10 };
    const GdsDecompose c0 = decomposePolygon(d), c1 = decomposePolygon(d, 0.1);
    check(c0.rects.size() == 1 && c1.rects.size() == 100, "gds: slab step splits slants");
    near(c1.rectArea, 10, 1e-9, "gds: stairs keep the area");
    double worst = 0;
    for (const GdsRect &r : c1.rects)
        worst = qMax(worst, std::fabs(r.x0 - 0.5 * (r.y0 + r.y1)));
    check(worst < 1e-9, "gds: stairs follow the slope");

    // 閉路と未定義のセルは理由つきで断る
    GdsLibrary bad;
    bad.structures.resize(2);
    bad.structures[0].name = "A";
    bad.structures[1].name = "B";
    GdsRef r;
    r.name = "B";
    bad.structures[0].refs << r;
    r.name = "A";
    bad.structures[1].refs << r;
    err.clear();
    check(GdsIO::flatten(bad, QString(), nullptr, &err).isEmpty() && err.contains("itself"),
          "gds: a reference loop is refused: " + err);
    bad.structures[1].refs[0].name = "NONE";
    err.clear();
    check(GdsIO::flatten(bad, QString(), nullptr, &err).isEmpty() && err.contains("NONE"),
          "gds: a missing cell is refused");
    bad.structures[1].refs.clear();
    bad.structures[1].polygons << d;
    bad.structures[0].refs[0].cols = bad.structures[0].refs[0].rows = 30000;
    err.clear();
    check(GdsIO::flatten(bad, QString(), nullptr, &err).isEmpty() && err.contains("limit"),
          "gds: a huge array is refused");

    // タブ: 読んで、レイヤーを足し、形状にする
    Project p;
    LayoutGDSTab tab(&p);
    check(tab.loadLayout(data("layout/hier.gds")), "gds tab: loads");
    QTableWidget *t = nullptr;
    int row = -1;
    for (QTableWidget *w : tab.findChildren<QTableWidget *>())
        for (int i = 0; i < w->rowCount() && w->columnCount() == 8; ++i)
            if (w->item(i, 2) && w->item(i, 2)->text() == "1/10") { t = w; row = i; }
    check(t && t->item(row, 0)->checkState() == Qt::Unchecked,
          "gds tab: an unknown layer becomes an unchecked row");
    if (t) {
        for (int i = 0; i < t->rowCount(); ++i)
            t->item(i, 0)->setCheckState(t->item(i, 2)->text() == "1/0" ? Qt::Checked
                                                                       : Qt::Unchecked);
        const int before = p.geometries().size();
        for (QPushButton *b : tab.findChildren<QPushButton *>())
            if (b->text() == I18n::tr("gds_convert")) b->click();
        double a = 0;
        for (int i = before; i < p.geometries().size(); ++i) {
            const Geometry &g = p.geometries()[i];
            a += (g.g[1] - g.g[0]) * (g.g[3] - g.g[2]) * 1e12;
        }
        near(a, 143.995776, 1e-3, "gds tab: 1/0 only, not 1/10, becomes boxes");
    }
    check(!tab.loadLayout(data("pcb/board.kicad_pcb")), "gds tab: refuses another format");
}

struct NetArea { const char *net; double a[4]; };
static const NetArea kKicad[] = {        // mm²。F, In1, In2, B (KiCad が測った値)
    { "",    { 9.06629, 475.97401, 2.8553, 3.95357 } },
    { "GND", { 2.29109, 475.40979, 2.29109, 2.29109 } },
    { "SIG", { 5.22784, 0.28211, 0.28211, 0.28211 } },
    { "VCC", { 1.54736, 0.28211, 0.28211, 1.38038 } },
};

static void checkBoard(const PcbBoard &b, const QString &id)
{
    check(b.copper.size() == 4, id + ": four copper layers");
    if (b.copper.size() != 4) return;
    for (const NetArea &w : kKicad) {
        PcbConvertOptions o;
        if (*w.net) o.nets = QStringList{ w.net };
        o.step_m = 1e-5;
        o.dielectric = o.vias = false;
        const PcbGeometry g = pcbToGeometry(b, o);
        for (int l = 0; l < 4; ++l)
            near(unionArea(g.units, 0.5 * (b.copper[l].z0_m + b.copper[l].z1_m)), w.a[l],
                 5e-3, QStringLiteral("%1 net '%2' layer %3").arg(id).arg(w.net).arg(l));
    }
    PcbConvertOptions o;
    o.step_m = 2e-5;
    o.nets = QStringList{ "VCC" };
    const PcbGeometry g = pcbToGeometry(b, o);
    // 外形: 丸い角と切り抜きを含めて KiCad の 578.63238 mm² (誘電体は 3 枚)
    double diel = 0;
    for (const Geometry &u : g.units)
        if (u.materialId == 2)
            diel += (u.g[1] - u.g[0]) * (u.g[3] - u.g[2]) * 1e6;
    near(diel, 3 * 578.63238, 1e-3, id + ": outline with a cutout");
    // 切り抜きへの橋で細切れにしない: 階段は丸い角 (5 mm) の分だけ
    check(g.dielectricBoxes < 3 * (5000 / 20 + 8),
          id + QStringLiteral(": %1 dielectric boxes").arg(g.dielectricBoxes));
    // 埋め込みビア (F.Cu 〜 In2.Cu) は裏面まで届かない
    int posts = 0;
    for (const Geometry &u : g.units)
        if (u.name.startsWith("via")) {
            ++posts;
            check(std::fabs(u.g[4] - b.copper[2].z0_m) < 1e-12
                      && std::fabs(u.g[5] - b.copper[0].z1_m) < 1e-12,
                  id + ": the blind via stops at In2");
            near((u.g[1] - u.g[0]) * (u.g[3] - u.g[2]), 3.14159265 * 0.15e-3 * 0.15e-3,
                 1e-6, id + ": via cross-section");
            check(std::fabs(0.5 * (u.g[0] + u.g[1]) - 0.108) < 1e-9
                      && std::fabs(0.5 * (u.g[2] + u.g[3]) + 0.116) < 1e-9,
                  id + ": via position (y up)");
        }
    check(posts == 1, id + ": one VCC via");
    check(g.materials.size() == 1, id + ": equal dielectrics share a material");
    if (g.materials.size() == 1)
        near(g.materials[0].esgm, 6.283185307 * 1e9 * 8.8541878e-12 * 4.5 * 0.02, 1e-6,
             id + ": loss as conductivity");
}

static void testBoards()
{
    PcbBoard b;
    QString err;
    check(KicadPcb::load(data("pcb/board.kicad_pcb"), b, &err), "kicad: loads " + err);
    near(b.totalThickness(), 1.6e-3, 1e-9, "kicad: board thickness");
    check(b.vias.size() == 4, "kicad: three vias and one through hole");
    checkBoard(b, "kicad");

    // 層構成つき・塗りなしのゾーン・壊れたファイル
    const QByteArray head =
        "(kicad_pcb (version 20221018) (layers (0 \"F.Cu\" signal) (31 \"B.Cu\" signal))"
        " (setup (stackup (layer \"F.Cu\" (type \"copper\") (thickness 0.07))"
        " (layer \"dielectric 1\" (type \"core\") (thickness 0.8) (material \"RO4350B\")"
        " (epsilon_r 3.66) (loss_tangent 0.0037))"
        " (layer \"B.Cu\" (type \"copper\") (thickness 0.035))))"
        " (net 0 \"\") (net 1 \"A \\\"q\\\" (x)\")";
    check(KicadPcb::parse(head + " (segment (start 0 0) (end 4 0) (width 1) (layer \"B.Cu\")"
                          " (net 1)) (zone (net 1) (net_name \"Z\") (layer \"F.Cu\")))",
                          b, &err), "kicad: parses a stackup");
    check(b.stackupFromFile && b.dielectric.size() == 1, "kicad: stackup used");
    near(b.dielectric.value(0).epsr, 3.66, 1e-12, "kicad: epsilon_r");
    near(b.dielectric.value(0).tand, 0.0037, 1e-12, "kicad: loss tangent");
    near(b.totalThickness(), 0.905e-3, 1e-9, "kicad: stackup thickness");
    check(b.shapes.size() == 1 && b.shapes[0].net == "A \"q\" (x)" && b.shapes[0].layer == 1,
          "kicad: quoted net name");
    check(b.warnings.join('\n').contains(QStringLiteral("塗りつぶし")),
          "kicad: an unfilled zone is reported");
    check(!KicadPcb::parse(head, b, &err), "kicad: a truncated file is refused");
    check(!KicadPcb::parse("(module x)", b, &err), "kicad: another file is refused");

    // パッドの形: 座標と面積は KiCad の GetEffectivePolygon の値
    auto pads = [&](const QByteArray &pad) {
        return KicadPcb::parse(head + " (footprint \"X\" (at 10 0 40) (pad \"1\" smd " + pad
                               + " (layers \"F.Cu\") (net 1 \"A\"))))", b, &err)
                   && b.shapes.size() == 1 ? b.shapes[0].poly : GdsPolygon();
    };
    auto hasPoint = [](const GdsPolygon &q, double x, double y) {
        for (int i = 0; i < q.x_m.size(); ++i)
            if (std::hypot(q.x_m[i] * 1e3 - x, q.y_m[i] * 1e3 - y) < 2e-3) return true;
        return false;
    };
    GdsPolygon q = pads("trapezoid (at 0 0 40) (size 3 2) (rect_delta 0 1)");
    check(hasPoint(q, 8.591, 0.123) && hasPoint(q, 10.123, 1.409)
              && hasPoint(q, 12.175, 0.52) && hasPoint(q, 9.111, -2.052),
          "kicad: rotated trapezoid pad");
    q = pads("trapezoid (at 0 0 0) (size 3 2) (rect_delta 1 0)");
    check(hasPoint(q, 8.5, 1.5) && hasPoint(q, 11.5, 0.5), "kicad: trapezoid pad");
    q = pads("roundrect (at 0 0 40) (size 3 2) (roundrect_rratio 0.3)");
    near(decomposePolygon(q).polygonArea * 1e6, 5.6898, 1e-3, "kicad: rounded pad");

    // 厚さ 0 の面は誘電体と接する高さに置く
    check(KicadPcb::parse(head + " (segment (start 0 0) (end 4 0) (width 1) (layer \"F.Cu\")"
                          " (net 1)))", b, &err), "kicad: one track");
    PcbConvertOptions o;
    o.flatCopper = true;
    PcbGeometry g = pcbToGeometry(b, o);
    check(g.units.size() == 1 && g.units[0].g[4] == g.units[0].g[5]
              && std::fabs(g.units[0].g[4] - 0.835e-3) < 1e-12,
          "board: a flat sheet lies on the dielectric");

    // Gerber + ドリル
    QStringList files;
    const QDir dir(data("pcb/gerber"));
    for (const QString &f : dir.entryList(QDir::Files)) files << dir.filePath(f);
    check(GerberIO::loadSet(files, 1.6e-3, 35e-6, 4.5, 0.02, b, &err),
          "gerber: loads the set " + err);
    check(b.warnings.isEmpty(), "gerber: every file is used " + b.warnings.join(' '));
    // Gerber のドリルにネット名は無いので、ビアは名前なし
    for (PcbVia &v : b.vias)
        if (v.bottom == 2) v.net = "VCC";
    checkBoard(b, "gerber");

    auto gerber = [&](const QByteArray &t, GerberIO::Layer *l) {
        *l = GerberIO::Layer();
        err.clear();
        return GerberIO::parseGerber(t, *l, &err);
    };
    GerberIO::Layer l;
    auto areaOf = [&](const GerberIO::Layer &x) {
        double a = 0;
        for (const PcbShape &s : x.shapes) a += decomposePolygon(s.poly).polygonArea * 1e6;
        return a;
    };
    // インチ・末尾ゼロ省略・単位と桁
    check(gerber("%FSTAX23Y23*%%MOIN*%%ADD10R,0.1X0.05*%D10*X01Y005D03*M02*", &l),
          "gerber: inch, trailing zeros omitted " + err);
    near(areaOf(l), 2.54 * 1.27, 1e-9, "gerber: inch flash");
    check(l.shapes.size() == 1
              && std::fabs(l.shapes[0].poly.x_m[0] - (1.0 - 0.05) * 25.4e-3) < 1e-9
              && std::fabs(l.shapes[0].poly.y_m[0] - (0.5 - 0.025) * 25.4e-3) < 1e-9,
          "gerber: inch position");
    // 円弧の領域 (半径 1 の半円)、マクロの式
    check(gerber("%FSLAX46Y46*%%MOMM*%%ADD10C,0.1*%D10*G75*G36*X1000000Y0D02*"
                 "G03*X-1000000Y0I-1000000J0D01*G01*X1000000Y0D01*G37*M02*", &l),
          "gerber: arc region " + err);
    near(areaOf(l), 1.5707963, 1e-3, "gerber: half disc");
    double top = 0;
    for (double y : l.shapes.value(0).poly.y_m) top = qMax(top, y);
    near(top, 1e-3, 1e-3, "gerber: counterclockwise arc goes over the top");
    check(gerber("%FSLAX46Y46*%%MOMM*%%AMT*$3=$1x2*21,1,$3-$2,$1/2,0,0,90*%"
                 "%ADD10T,2X1*%D10*X0Y0D03*M02*", &l), "gerber: macro " + err);
    near(areaOf(l), 3, 1e-9, "gerber: macro arithmetic");
    // 読めないものは黙って飛ばさず断る
    const char *refuse[] = {
        "%FSLAX46Y46*%%MOMM*%%ADD10C,1*%D10*X0Y0D03*%LPC*%X0Y0D03*M02*",
        "%FSLAX46Y46*%%MOMM*%%SRX2Y1I3J0*%%ADD10C,1*%D10*X0Y0D03*M02*",
        "%FSLAX46Y46*%%MOMM*%%AMT*1,0,1,0,0*%%ADD10T,2*%D10*X0Y0D03*M02*",
        "%FSLAX46Y46*%%MOMM*%%ADD10Q,2*%D10*X0Y0D03*M02*",
        "hello" };
    for (const char *t : refuse)
        check(!gerber(t, &l) && !err.isEmpty(), QStringLiteral("gerber: refuses %1").arg(t));

    // ドリル: 桁とゼロ省略、めっきなしの工具
    auto drill = [&](const QByteArray &t) {
        l = GerberIO::Layer();
        return GerberIO::parseDrill(t, l, &err);
    };
    check(drill("M48\nINCH,LZ\nT1C0.0400\n%\nT1\nX01Y005\nX02\nM30\n") && l.holes.size() == 2,
          "drill: leading zeros kept");
    check(l.holes.size() == 2 && std::fabs(l.holes[1].x_m - 2 * 25.4e-3) < 1e-9
              && std::fabs(l.holes[1].y_m - 0.5 * 25.4e-3) < 1e-9
              && std::fabs(l.holes[1].drill_m - 1.016e-3) < 1e-9, "drill: position and size");
    check(drill("M48\nMETRIC,TZ\nT1C0.3\nT2C3.2\n%\nT1\nX1500Y-2500\nM30\n")
              && l.holes.size() == 1 && std::fabs(l.holes[0].x_m - 1.5e-3) < 1e-12
              && std::fabs(l.holes[0].y_m + 2.5e-3) < 1e-12, "drill: metric");
    check(drill("M48\n; #@! TA.AperFunction,Plated,PTH,ViaDrill\nT1C0.3\n"
                "; #@! TA.AperFunction,NonPlated,NPTH,ComponentDrill\nT2C3.2\nMETRIC\n%\n"
                "T1\nX1.0Y1.0\nT2\nX2.0Y2.0\nM30\n")
              && l.holes.size() == 1 && l.unplatedHoles == 1,
          "drill: unplated tools make no via");
    check(!drill("X1Y1\n"), "drill: not a drill file");

    // タブ: ネットを選んで追加。損失のある基板材は PEEC の導体にしない
    Project p;
    CircuitSolversTab tab(&p);
    check(tab.loadBoard({ data("pcb/board.kicad_pcb") }), "board tab: loads");
    QListWidget *nets = tab.findChild<QListWidget *>();
    check(nets && nets->count() == 3, "board tab: lists the nets");
    if (nets)
        for (int i = 0; i < nets->count(); ++i)
            nets->item(i)->setCheckState(
                nets->item(i)->data(Qt::UserRole).toString() == "SIG" ? Qt::Checked
                                                                      : Qt::Unchecked);
    const int g0 = p.geometries().size(), m0 = p.materials().size();
    for (QPushButton *k : tab.findChildren<QPushButton *>())
        if (k->text() == I18n::tr("cir_board_add")) k->click();
    int copper = 0, diel = 0, other = 0;
    for (int i = g0; i < p.geometries().size(); ++i) {
        const Geometry &u = p.geometries()[i];
        if (u.materialId == 1) { ++copper; other += !u.name.contains("SIG"); }
        else if (u.materialId == 2 + m0) ++diel;
        else ++other;
    }
    check(copper > 0 && diel > 0 && other == 0, "board tab: only the checked net is added");
    check(p.materials().size() == m0 + 1 && p.materials().last().esgm > 0,
          "board tab: the board material has loss");
    p.geometries().remove(0, g0);
    CircuitPortRow port;
    port.x2_m = 1e-3;
    p.circuitPorts() = { port };
    const CircuitInput in = CircuitIO::peecText(p);
    check(in.text.count("\nbar = ") == copper,
          QStringLiteral("board tab: %1 PEEC bars for %2 copper boxes")
              .arg(in.text.count("\nbar = ")).arg(copper));
    check(!tab.loadBoard({ data("photonic/mzi.yml") }), "board tab: refuses another file");
}

static void testPhotonic()
{
    PhotonicNetlist n;
    QString err;
    check(PhotonicNetlistIO::load(data("photonic/mzi.yml"), n, &err), "mzi: loads " + err);
    check(n.instances == 16, QStringLiteral("mzi: %1 instances").arg(n.instances));
    check(n.warnings.isEmpty(), "mzi: nothing skipped");
    QStringList rows;
    for (const PhotonicNetRow &r : n.rows) rows << r.from + '>' + r.to;
    check(n.input == "o1" && rows.value(0) == "o1>cp1.o1", "mzi: starts at port o1");
    check(rows.contains("cp1.o2>b1.o1") && rows.contains("b1.o2>sytl.o1"),
          "mzi: links run away from the input");
    check(rows.last() == "cp2.o1>o2", "mzi: ends at port o2: " + rows.last());
    // どの素子も入力から出力へ: 始点は 1 つだけ
    std::vector<optics::NetLink> links;
    for (const PhotonicNetRow &r : n.rows)
        links.push_back(optics::parseLink(r.from.toStdString(), r.to.toStdString()));
    const auto src = optics::sourceNodes(links);
    check(src.size() == 1 && src[0] == "o1", "mzi: one source node");

    // JSON と旧書式、階層
    const QByteArray json =
        "{\"top\":{\"instances\":{\"a.1\":{\"component\":\"sub\"},\"b\":{}},"
        "\"connections\":{\"b,o1\":\"a.1,o2\"},\"ports\":{\"in\":\"a.1,o1\",\"x\":\"b,o2\"}},"
        "\"sub\":{\"instances\":{\"q\":{}},\"nets\":[]}}";
    check(PhotonicNetlistIO::parse(json, n, &err) && n.cell == "top" && n.rows.size() == 3,
          "json: recursive netlist with connections " + err);
    check(n.rows.size() == 3 && n.rows[1].from == "a_1.o2" && n.rows[1].to == "b.o1",
          "json: a dot in the name does not break the port");

    const QByteArray spi =
        "* SiEPIC\n.subckt MZI det2 laser1\n"
        " gc1 laser1 N$0 ebeam_gc library=\"Design kits/ebeam\" sch_x=-1.2\n"
        " y1 N$0 N$1 N$2 ebeam_y\n wg1 N$1 N$3 ebeam_wg wg_length=1e-4\n"
        "+ points=\"[[0, 1],[2, 3]]\"\n wg2 N$2 N$4 ebeam_wg\n y2 N$5 N$3 N$4 ebeam_y\n"
        " gc2 det2 N$5 ebeam_gc\n t1 N$9 ebeam_term\n.ends MZI\n";
    check(PhotonicNetlistIO::parse(spi, n, &err), "spi: loads " + err);
    rows.clear();
    for (const PhotonicNetRow &r : n.rows) rows << r.from + '>' + r.to;
    check(n.instances == 7 && n.input == "laser1" && n.cell == "MZI", "spi: input is laser1");
    check(rows == QStringList({ "laser1>gc1.1", "gc1.2>y1.1", "y1.2>wg1.1", "y1.3>wg2.1",
                                "wg1.2>y2.2", "wg2.2>y2.3", "y2.1>gc2.2", "gc2.1>det2" }),
          "spi: connections " + rows.join(' '));
    check(n.warnings.join(' ').contains(QStringLiteral("1 個")), "spi: open pin reported");

    QVariant v;
    check(PhotonicNetlistIO::parseYaml("a: {x: 1, y: [2, 'b: c']}  # n\nl:\n- k: v\n  m: w\n"
                                       "- z\n", v, &err)
              && v.toMap()["a"].toMap()["y"].toList().value(1).toString() == "b: c"
              && v.toMap()["l"].toList().value(0).toMap()["m"].toString() == "w"
              && v.toMap()["l"].toList().value(1).toString() == "z", "yaml: subset");
    check(!PhotonicNetlistIO::parseYaml("a: &x 1\n", v, &err), "yaml: anchors are refused");
    check(!PhotonicNetlistIO::parseYaml("a:\n    b: 1\n  c: 2\n", v, &err),
          "yaml: bad indentation is refused");
    check(!PhotonicNetlistIO::parse("instances:\n  a:\n    component: b\n", n, &err),
          "netlist without connections is refused");

    Project p;
    SchematicTab tab(&p);
    check(tab.loadNetlistFile(data("photonic/mzi.yml"))
              && p.photonicNetlist().size() == 18, "schematic tab: replaces the table");
    check(!tab.loadNetlistFile(data("layout/hier.gds"))
              && p.photonicNetlist().size() == 18, "schematic tab: a bad file changes nothing");
}

// 引数があるとき: 1 枚の基板のレイヤーごとの面積を出す (KiCad との突き合わせ用)
static int report(const QString &path)
{
    PcbBoard b;
    QString err;
    if (!KicadPcb::load(path, b, &err)) { std::printf("%s\n", qPrintable(err)); return 1; }
    PcbConvertOptions o;
    o.step_m = 2e-5;
    o.dielectric = o.vias = false;
    const PcbGeometry g = pcbToGeometry(b, o);
    for (const PcbCopperLayer &c : b.copper)
        std::printf("%s %.5f  ", qPrintable(c.name),
                    unionArea(g.units, 0.5 * (c.z0_m + c.z1_m)));
    std::printf("\n%s%s\n", qPrintable(b.warnings.join('\n')), qPrintable(g.error));
    return 0;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc > 1) return report(QString::fromLocal8Bit(argv[1]));
    testStroke();
    testGds();
    testBoards();
    testPhotonic();
    std::printf("circuit_files: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
