// test_pcb_peec.cpp — 基板から OpenPEEC の入力を直接作る経路 (io/PcbPeec)
//
//  1. 接続: パッドの組が、描いた銅のとおりに分かれるか
//  2. 直流抵抗: 出力した .peec の bar / wire を抵抗網として解き、解析解と比べる
//  3. 実カーネル (OFDX_PEEC_BIN があるとき): 往復回路のインダクタンス
//  KiCad 付属の基板 14 枚で KiCad の接続判定とも一致させてある (再配布できない
//  ので、ここには含めない)。
#include "io/CircuitIO.h"
#include "io/OfdIO.h"
#include "io/PcbPeec.h"

#include "I18n.h"
#include "core/LoadPlacement.h"
#include "core/Project.h"
#include "em/LumpedRlc.h"
#include "tabs/CircuitSolversTab.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHeaderView>
#include <QProcess>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <QEventLoop>

#include <array>
#include <cmath>
#include <complex>
#include <cstdio>
#include <map>

using namespace ofd;

static int g_checks = 0, g_fail = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (!ok) { ++g_fail; printf("FAIL: %s\n", qPrintable(what)); }
}
static void near(double v, double ref, double rel, const QString &what)
{
    check(std::fabs(v - ref) <= rel * std::fabs(ref),
          QStringLiteral("%1: %2 vs %3 (%4%)").arg(what).arg(v).arg(ref)
              .arg(100 * (v / ref - 1), 0, 'f', 2));
}

static const double kSig = 5.8e7, kT = 35e-6, kPi = 3.14159265358979323846;

static QString track(double x1, double y1, double x2, double y2, double w,
                     const char *layer = "F.Cu", int net = 1)
{
    return QStringLiteral("(segment (start %1 %2) (end %3 %4) (width %5) (layer \"%6\") (net %7))\n")
        .arg(x1).arg(y1).arg(x2).arg(y2).arg(w).arg(QLatin1String(layer)).arg(net);
}
static QString pad(const char *ref, double x, double y, double w = 0.2, double h = 0.2,
                   const char *layer = "F.Cu", int net = 1)
{
    return QStringLiteral("(footprint \"p\" (layer \"%6\") (at %1 %2) (fp_text reference \"%5\" (at 0 0)"
                          " (layer \"F.SilkS\")) (pad \"1\" smd rect (at 0 0) (size %3 %4)"
                          " (layers \"%6\") (net %7 \"N%7\")))\n")
        .arg(x).arg(y).arg(w).arg(h).arg(QLatin1String(ref), QLatin1String(layer)).arg(net);
}
static QString via(double x, double y, int net = 1)
{
    return QStringLiteral("(via (at %1 %2) (size 0.6) (drill 0.3) (layers \"F.Cu\" \"B.Cu\") (net %3))\n")
        .arg(x).arg(y).arg(net);
}
static QString zone(const QVector<QPointF> &p, const char *layer = "F.Cu", int net = 1)
{
    QString pts;
    for (const QPointF &q : p) pts += QStringLiteral("(xy %1 %2) ").arg(q.x()).arg(q.y());
    return QStringLiteral("(zone (net %1) (net_name \"N%1\") (layer \"%2\") (fill yes)"
                          " (polygon (pts %3)) (filled_polygon (layer \"%2\") (pts %3)))\n")
        .arg(net).arg(QLatin1String(layer), pts);
}
static PcbBoard board(const QString &body)
{
    PcbBoard b;
    QString err;
    const QString s = QStringLiteral(
        "(kicad_pcb (version 20221018) (generator t) (general (thickness 1.6))\n"
        "(layers (0 \"F.Cu\" signal) (31 \"B.Cu\" signal) (44 \"Edge.Cuts\" user))\n"
        "(net 0 \"\") (net 1 \"N1\") (net 2 \"N2\")\n%1)\n").arg(body);
    check(KicadPcb::parse(s.toUtf8(), b, &err), "parse: " + err);
    return b;
}

// .peec の bar / wire を抵抗とみなして、最初の port から見た直流抵抗を解く
static double dcOhm(const QString &text)
{
    std::map<std::array<qint64, 3>, int> id;
    auto at = [&](const QStringList &t, int k) {
        std::array<qint64, 3> q;
        for (int i = 0; i < 3; ++i) q[i] = std::llround(t[k + i].toDouble() * 1e8);
        return id.emplace(q, int(id.size())).first->second;
    };
    struct R { int a, b; double g; };
    QVector<R> rs;
    QMap<int, int> named;
    int p1 = -1, p2 = -1;
    for (const QString &line : text.split('\n')) {
        const QStringList t = line.split(' ');
        auto num = [&](int k) { return t[k].toDouble(); };
        if (t[0] == "node") named[t[2].toInt()] = at(t, 3);
        if (t[0] == "bar" || t[0] == "wire") {
            const double l = std::sqrt(std::pow(num(5) - num(2), 2) + std::pow(num(6) - num(3), 2)
                                       + std::pow(num(7) - num(4), 2));
            const bool bar = t[0] == "bar";
            const double area = bar ? num(8) * num(9) : kPi * num(8) * num(8);
            rs.push_back({ at(t, 2), at(t, 5), num(bar ? 10 : 9) * area / l });
        }
        if (t[0] == "resistor") rs.push_back({ named[t[2].toInt()], named[t[3].toInt()], 1 / num(4) });
        if (t[0] == "port" && p1 < 0) { p1 = named[t[2].toInt()]; p2 = named[t[3].toInt()]; }
    }
    // 共役勾配 (p2 を 0 V に固定、孤立した節点は対角 0 なので飛ばす)
    const int n = int(id.size());
    QVector<double> x(n), r(n), d(n), q(n), diag(n);
    for (const R &e : rs) { diag[e.a] += e.g; diag[e.b] += e.g; }
    r[p1] = 1;
    auto z = [&](int i) { return i == p2 || diag[i] <= 0 ? 0 : r[i] / diag[i]; };
    double rz = 0;
    for (int i = 0; i < n; ++i) { d[i] = z(i); rz += r[i] * d[i]; }
    for (int it = 0; it < 20 * n + 100 && rz > 1e-24; ++it) {
        q.fill(0);
        for (const R &e : rs) {
            const double c = e.g * (d[e.a] - d[e.b]);
            q[e.a] += c;
            q[e.b] -= c;
        }
        q[p2] = 0;
        double dq = 0;
        for (int i = 0; i < n; ++i) dq += d[i] * q[i];
        const double al = rz / dq;
        double nz = 0;
        for (int i = 0; i < n; ++i) { x[i] += al * d[i]; r[i] -= al * q[i]; nz += r[i] * z(i); }
        for (int i = 0; i < n; ++i) d[i] = z(i) + nz / rz * d[i];
        rz = nz;
    }
    return x[p1];
}

static PcbPeecOptions opts(double mesh_mm = 1)
{
    PcbPeecOptions o;
    o.mesh_m = mesh_mm * 1e-3;
    o.sigma = kSig;
    o.maxCells = 20000;
    return o;
}
static double ohm(const PcbBoard &b, const char *p, const char *q, const PcbPeecOptions &o = opts())
{
    const PcbPeecInput in = pcbToPeec(b, { { PcbTerminalPair::Port, p, q, 50 } }, o);
    check(!in.text.isEmpty(), QStringLiteral("%1-%2: ").arg(p, q) + in.reason);
    return in.text.isEmpty() ? NAN : dcOhm(in.text);
}
static double strip(double len_mm, double w_mm) { return len_mm / (w_mm * kT * kSig); }

static void testTracks()
{
    // 直線: ρL/(wt)。重ね書き (同じ線が 2 本) でも並列にしない
    const QString line = track(100, 100, 120, 100, 0.5);
    const PcbBoard b = board(line + line + pad("A", 100, 100) + pad("B", 120, 100));
    near(ohm(b, "A.1", "B.1"), strip(20, 0.5), 1e-9, "track: straight");

    // T 字と交差: 中心線の途中でつながる
    const PcbBoard t = board(track(100, 100, 120, 100, 0.5) + track(110, 100.1, 110, 105.1, 0.25)
                             + track(105, 97, 105, 104, 0.25)
                             + pad("A", 100, 100) + pad("B", 120, 100) + pad("C", 110, 105.1)
                             + pad("D", 105, 104) + pad("E", 105, 97));
    near(ohm(t, "A.1", "B.1"), strip(20, 0.5), 1e-9, "track: T main");
    near(ohm(t, "A.1", "C.1"), strip(10, 0.5) + strip(5, 0.25), 0.01, "track: T branch");
    near(ohm(t, "A.1", "D.1"), strip(5, 0.5) + strip(4, 0.25), 1e-9, "track: crossing");
    near(ohm(t, "E.1", "D.1"), strip(7, 0.25), 1e-9, "track: across");

    // 縁だけが触れるパッド (中心線の先は 0.2 mm 手前で終わる) と、触れないパッド
    const PcbBoard e = board(track(100, 100, 109.3, 100, 0.5) + pad("A", 100, 100)
                             + pad("B", 110, 100, 1, 1) + pad("C", 105, 100.8, 1, 1)
                             + pad("D", 111, 100, 1, 1));
    check(pcbPadGroups(e, opts()) == QVector<QStringList>({ { "A.1", "B.1", "D.1" }, { "C.1" } }),
          "groups: edge contact");

    // ビア: 筒の断面 π(d+t)t。長さは導体の中心どうし (1.6 mm の内側)
    const PcbBoard v = board(track(100, 100, 110, 100, 0.5) + via(110, 100)
                             + track(110, 100, 120, 100, 0.5, "B.Cu") + pad("A", 100, 100)
                             + pad("B", 120, 100, 0.2, 0.2, "B.Cu"));
    const double zz = std::fabs(0.5 * (v.copper[0].z0_m + v.copper[0].z1_m)
                                - 0.5 * (v.copper[1].z0_m + v.copper[1].z1_m));
    check(zz > 1.4e-3 && zz < 1.61e-3, "via: length");
    near(ohm(v, "A.1", "B.1"), strip(20, 0.5) + zz / (kSig * kPi * 0.325e-3 * 25e-6), 1e-9,
         "via: barrel");
    // 別の層で交差しただけならつながらない
    const PcbBoard x = board(track(100, 100, 120, 100, 0.5) + track(110, 95, 110, 105, 0.5, "B.Cu")
                             + pad("A", 100, 100) + pad("B", 110, 95, 0.2, 0.2, "B.Cu"));
    check(pcbPadGroups(x, opts()).size() == 2, "groups: layers do not touch");
    // 裏の配線の真上にある表のパッドもつながらない
    const PcbBoard y = board(track(100, 100, 120, 100, 0.5) + track(110, 95, 110, 105, 0.5, "B.Cu")
                             + pad("A", 100, 100) + pad("B", 110, 95, 0.2, 0.2, "B.Cu")
                             + pad("C", 110, 105));
    check(pcbPadGroups(y, opts()).size() == 3, "groups: pad above a back track");
    // ランドの縁だけがパッドに重なるビア
    const QString far = pad("A", 100, 100, 1, 1) + track(100.7, 100, 110, 100, 0.2, "B.Cu")
                        + pad("B", 110, 100, 0.2, 0.2, "B.Cu");
    check(pcbPadGroups(board(far + via(100.7, 100)), opts()).size() == 1, "groups: via edge");
    // 別のネットのビアは、同じ場所にあっても層をつながない
    const QString cross = track(100, 100, 120, 100, 0.5) + track(100, 100, 120, 100, 0.5, "B.Cu")
                          + pad("A", 100, 100) + pad("B", 120, 100, 0.2, 0.2, "B.Cu");
    check(pcbPadGroups(board(cross + via(110, 100, 2)), opts()).size() == 2, "groups: other net");
    check(pcbPadGroups(board(cross + via(110, 100, 1)), opts()).size() == 1, "groups: same net");
}

static void testPlanes()
{
    auto rect = [](double x0, double y0, double x1, double y1) {
        return QVector<QPointF>{ { x0, y0 }, { x1, y0 }, { x1, y1 }, { x0, y1 } };
    };
    // 帯: 端の広がりは同じなので、長さの差が ρΔL/(Wt)。格子の割り方に依らない
    auto band = [&](double len, double w, double mesh) {
        const PcbBoard b = board(zone(rect(100, 100, 110 + len, 100 + w))
                                 + pad("A", 105, 101.3) + pad("B", 105 + len, 101.3));
        return ohm(b, "A.1", "B.1", opts(mesh));
    };
    for (double mesh : { 0.4, 0.7, 1.0 })
        near(band(40, 3, mesh) - band(20, 3, mesh), strip(20, 3), 0.002,
             QStringLiteral("plane: band %1").arg(mesh));

    // 広い面の 2 点間: Rs/π·ln(d2/d1) (接点の大きさに依らない)
    auto two = [&](double d) {
        const PcbBoard b = board(zone(rect(100, 100, 180, 180))
                                 + pad("A", 140 - d / 2, 140) + pad("B", 140 + d / 2, 140));
        return ohm(b, "A.1", "B.1");
    };
    near(two(12) - two(4), std::log(3.0) / (kPi * kT * kSig), 0.05, "plane: spreading");

    // 分割幅より細いくびれ: 格子は通らないが、面はつながっている
    auto neck = [&](double len, double off) {
        const double y0 = 102.9 + off, y1 = y0 + 0.2, x = 105 + len;
        const PcbBoard b = board(zone({ { 100, 100 }, { 105, 100 }, { 105, y0 }, { x, y0 },
                                        { x, 100 }, { x + 5, 100 }, { x + 5, 106 }, { x, 106 },
                                        { x, y1 }, { 105, y1 }, { 105, 106 }, { 100, 106 } })
                                 + pad("A", 101, 101) + pad("B", x + 4, 105));
        return ohm(b, "A.1", "B.1");
    };
    for (double off : { 0.0, 0.13, 0.37 })
        near(neck(12, off) - neck(4, off), strip(8, 0.2), 0.03,
             QStringLiteral("plane: neck %1").arg(off));

    // 切れ目で分かれた 2 枚はつながらない。配線を渡せばつながる
    const QString halves = zone(rect(100, 100, 105, 106)) + zone(rect(105.2, 100, 110, 106))
                           + pad("A", 101, 101) + pad("B", 109, 105);
    check(pcbPadGroups(board(halves), opts()).size() == 2, "plane: split stays split");
    check(pcbPadGroups(board(halves + track(104, 103, 106, 103, 0.3)), opts()).size() == 1,
          "plane: track over the split");
    // 面に埋もれた配線は二重に数えない
    const double bare = ohm(board(zone(rect(100, 100, 120, 103)) + pad("A", 102, 101.5)
                                  + pad("B", 118, 101.5)), "A.1", "B.1");
    const double over = ohm(board(zone(rect(100, 100, 120, 103)) + pad("A", 102, 101.5)
                                  + pad("B", 118, 101.5) + track(102, 101.5, 118, 101.5, 0.5)),
                            "A.1", "B.1");
    near(over, bare, 1e-9, "plane: buried track");
}

static void testRefusals()
{
    const PcbBoard b = board(track(100, 100, 120, 100, 0.5) + track(100, 105, 120, 105, 0.5, "F.Cu", 2)
                             + pad("A", 100, 100) + pad("B", 120, 100)
                             + pad("C", 100, 105, 0.2, 0.2, "F.Cu", 2)
                             + pad("D", 120, 105, 0.2, 0.2, "F.Cu", 2));
    using P = PcbTerminalPair;
    PcbPeecOptions o = opts();
    auto bad = [&](const QVector<P> &p, const char *what) {
        const PcbPeecInput r = pcbToPeec(b, p, o);
        check(r.text.isEmpty() && !r.reason.isEmpty(), QStringLiteral("refuse: %1").arg(what));
    };
    bad({}, "no port");
    bad({ { P::Port, "A.1", "X.9", 50 } }, "unknown pad");
    bad({ { P::Port, "A.1", "A.1", 50 } }, "same pad");
    bad({ { P::Port, "A.1", "C.1", 50 } }, "open loop");
    bad({ { P::Resistor, "B.1", "D.1", 0 } }, "resistor only");
    // 先を短絡すれば往復の回路になる
    const QVector<P> loop{ { P::Port, "A.1", "C.1", 50 }, { P::Resistor, "B.1", "D.1", 3 } };
    const PcbPeecInput r = pcbToPeec(b, loop, o);
    near(dcOhm(r.text), 2 * strip(20, 0.5) + 3, 1e-9, "loop: with resistor");
    check(r.ports == 1 && r.bars == 2 && r.cells == 40, "loop: counts");
    // 容量を解くなら開放でもよい。端子につながらない銅も残す
    o.capacitance = true;
    check(pcbToPeec(b, { loop[0] }, o).text.contains("capacitance = 1\n"), "cap: open allowed");
    o.capacitance = false;
    const PcbPeecInput one = pcbToPeec(b, { { P::Port, "A.1", "B.1", 50 } }, o);
    check(one.bars == 1 && one.warnings.size() == 1, "unused copper dropped with a note");
    o.nets = QStringList{ "N1" };
    bad(loop, "pad outside the chosen nets");
    o = opts();
    o.maxCells = 30;
    bad(loop, "too many cells");
}

// 往復 2 本の平行な帯 (同じ層): L' = (μ0/π)[ln(d/w) + 3/2] (t << w << d)
static void testKernel()
{
    const QString bin = qEnvironmentVariable("OFDX_PEEC_BIN");
    if (bin.isEmpty()) {
        printf("SKIP: kernel runs (set OFDX_PEEC_BIN)\n");
        return;
    }
    using P = PcbTerminalPair;
    auto run = [&](const PcbBoard &b, const QVector<P> &p, PcbPeecOptions o) {
        QTemporaryDir dir;
        o.fmin_Hz = o.fmax_Hz = 1e6;
        o.fdiv = 0;
        const PcbPeecInput in = pcbToPeec(b, p, o);
        check(!in.text.isEmpty(), "kernel input: " + in.reason);
        QFile f(dir.filePath("a.peec"));
        if (!f.open(QIODevice::WriteOnly)) return qMakePair(double(NAN), double(NAN));
        f.write(in.text.toUtf8());
        f.close();
        QProcess pr;
        pr.setWorkingDirectory(dir.path());
        pr.start(bin, { "a.peec" });
        pr.waitForFinished(60000);
        check(pr.exitCode() == 0, "kernel exit " + QString::fromLocal8Bit(pr.readAll()).right(200));
        QFile c(dir.filePath("zin.csv"));
        QStringList t;
        if (c.open(QIODevice::ReadOnly))
            t = QString::fromUtf8(c.readAll()).trimmed().split('\n').last().split(',');
        if (t.size() < 4) return qMakePair(double(NAN), double(NAN));
        return qMakePair(t[2].toDouble(), t[3].toDouble() / (2 * kPi * 1e6));
    };
    PcbPeecOptions o = opts(5);
    o.skinEffect = false;
    auto pair = [&](double len) {
        const double x = 100 + len;
        return run(board(track(100, 100, x, 100, 0.5) + track(100, 105, x, 105, 0.5, "F.Cu", 2)
                         + pad("A", 100, 100) + pad("B", x, 100)
                         + pad("C", 100, 105, 0.2, 0.2, "F.Cu", 2)
                         + pad("D", x, 105, 0.2, 0.2, "F.Cu", 2)),
                   { { P::Port, "A.1", "C.1", 50 }, { P::Resistor, "B.1", "D.1", 0 } }, o);
    };
    const auto a = pair(150), b = pair(250);
    near(b.first - a.first, 2 * strip(100, 0.5), 1e-3, "kernel: R per length");
    near((b.second - a.second) / 0.1, 4e-7 * (std::log(5 / 0.5) + 1.5), 0.02, "kernel: L per length");

    // 面の上の配線 (帰路は裏面のベタ)。無限の面なら L' = (μ0/2π) ln(…) だが、
    // 1 MHz・直流抵抗だけの面では電流が広がるので、上下の限界で挟む:
    // 鏡像の値 (空気の microstrip) より大きく、離れた往復 2 本より小さい
    auto ms = [&](double len) {
        const double x = 100 + len;
        return run(board(track(100, 110, x, 110, 1) + pad("A", 100, 110, 0.6, 0.6)
                         + via(x, 110) + zone({ { 98, 100 }, { x + 2, 100 }, { x + 2, 120 },
                                               { 98, 120 } }, "B.Cu")
                         + pad("G", 100, 110, 0.6, 0.6, "B.Cu")),
                   { { P::Port, "A.1", "G.1", 50 } }, opts(2));
    };
    const auto c = ms(20), d = ms(40);
    const double h = 1.53e-3 + kT, w = 1e-3;     // Hammerstad (εr = 1): L' = Z0/c
    const double image = 60 * std::log(8 * h / w + 0.25 * w / h) / 2.998e8;
    const double got = (d.second - c.second) / 0.02;
    printf("  microstrip L' %.1f nH/m, image %.1f nH/m (%+.1f%%)\n", got * 1e9, image * 1e9,
           100 * (got / image - 1));
    check(got > image * 0.99 && got < image * 1.25, "kernel: microstrip L between the limits");
}

// 新規・読み込みで前のプロジェクトの設定が残らないこと、既定なら書かないこと
static void testProject()
{
    Project a;
    const QByteArray fresh = OfdxIO::serialize(a);
    check(!fresh.contains("\"board\"") && !fresh.contains("peec_spice"), "project: nothing by default");
    // 画面は「対数掃引」。形状から作る入力もそのとおりに書く
    {
        Project g;
        Geometry u;
        u.materialId = 1;
        u.shape = 1;
        u.g[0] = 0; u.g[1] = 0.1; u.g[2] = 0; u.g[3] = 1e-3; u.g[4] = 0; u.g[5] = 1e-4;
        g.geometries().push_back(u);
        g.circuitPorts()[0].x2_m = 0.1;
        g.circuit().peecSpice = true;
        const QString t = CircuitIO::peecText(g).text;
        check(t.contains("frequency = 1000000 1000000000 40 log\n") && t.contains("spice = 1\n"),
              "shapes: log sweep and spice: " + CircuitIO::peecText(g).reason);
        g.circuit().fdiv = 0;
        check(!CircuitIO::peecText(g).text.contains("log"), "shapes: single frequency");
    }
    a.circuit().peecMesh_mm = 0.25;
    a.circuit().peecSpice = true;
    a.circuitBoard().files << "/x/a.kicad_pcb";
    a.scattering().sweepEnabled = true;
    a.monitors().clear();
    a.analysisGroups().clear();
    check(OfdxIO::serialize(a) != fresh, "project: changes are written");
    a.clear();
    check(OfdxIO::serialize(a) == fresh, "project: clear() resets everything written");
}

// 直列 RLC の当てはめ
static void testFit()
{
    using namespace ofd::em;
    auto sample = [](RlcModel m, double f0, double f1, int n) {
        std::vector<ZSample> z;
        for (int i = 0; i < n; ++i) {
            const double f = f0 * std::pow(f1 / f0, n > 1 ? double(i) / (n - 1) : 0);
            const RlcImpedance q = rlcImpedance(m, f);
            z.push_back({ f, q.resistance_ohm, q.reactance_ohm });
        }
        return z;
    };
    const RlcFit rl = fitSeriesRlc(sample({ 0.04, 28e-9, 0 }, 1e6, 1e9, 13));
    near(rl.model.r_ohm, 0.04, 1e-9, "fit: R");
    near(rl.model.l_H, 28e-9, 1e-9, "fit: L");
    check(rl.valid && rl.model.c_F == 0 && rl.maxRelError < 1e-9, "fit: RL needs no C");
    // L が周波数で少し変わるだけなら、実在しない C を足さない
    std::vector<ZSample> drift = sample({ 0.04, 28e-9, 0 }, 1e8, 1e9, 13);
    for (size_t i = 0; i < drift.size(); ++i) drift[i].x_ohm *= 1 + (i % 4 == 0 ? -0.01 : 0.01);
    const RlcFit dr = fitSeriesRlc(drift);
    check(dr.model.c_F == 0 && dr.maxRelError > 0.005 && dr.maxRelError < 0.03,
          "fit: small drift stays RL");
    const RlcFit rc = fitSeriesRlc(sample({ 3, 0, 2e-12 }, 1e8, 3e9, 9));
    near(rc.model.c_F, 2e-12, 1e-9, "fit: C");
    check(rc.model.l_H == 0, "fit: RC needs no L");
    const RlcFit all = fitSeriesRlc(sample({ 5, 30e-9, 3e-12 }, 1e8, 3e9, 15));
    near(all.model.r_ohm, 5, 1e-9, "fit: RLC R");
    near(all.model.l_H, 30e-9, 1e-9, "fit: RLC L");
    near(all.model.c_F, 3e-12, 1e-9, "fit: RLC C");
    near(fitSeriesRlc(sample({ 1, 5e-9, 0 }, 1e8, 1e8, 1)).model.l_H, 5e-9, 1e-9, "fit: one point");
    // 並列共振は直列では表せない。誤差がそれを言うこと
    check(fitSeriesRlc(sample({ 1e3, 10e-9, 1e-12, RlcTopology::Parallel }, 1e8, 1e10, 30))
              .maxRelError > 0.5, "fit: parallel resonance is reported");
    check(!fitSeriesRlc({}).valid && !fitSeriesRlc({ { 0, 1, 1 } }).valid, "fit: nothing to fit");
}

static void makeLoop(Project &p)
{
    // 一辺 10 mm のループ (xz 面)
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { -0.010, 0.010 };
        p.mesh(a).divs = { 20 };
    }
    const double g[4][6] = { { -5, -5, 0, 0, -5, 5 }, { 5, 5, 0, 0, -5, 5 },
                             { -5, 5, 0, 0, -5, -5 }, { -5, 5, 0, 0, 5, 5 } };
    for (const auto &r : g) {
        Geometry u;
        u.materialId = 1;
        for (int i = 0; i < 6; ++i) u.g[i] = r[i] * 1e-3;
        p.geometries().push_back(u);
    }
    Feed f;
    f.x = -5e-3;
    f.z = 0.5e-3;
    p.feeds().push_back(f);
}

// 格子への置き方
static void testPlacement()
{
    Project p;
    p.mesh(0).nodes = { 0, 1e-3, 3e-3 };    // x は 0.25 mm x 4、0.5 mm x 4
    p.mesh(0).divs = { 4, 4 };
    p.mesh(1).nodes = { 0, 4e-3 };
    p.mesh(1).divs = { 4 };
    p.mesh(2).nodes = { 0, 4e-3 };
    p.mesh(2).divs = { 4 };
    const SeriesLoadPlacement s = placeSeriesLoads(p, 'x', 0.8e-3, 1.1e-3, 2.4e-3, 5, 30e-9, 3e-12);
    check(s.loads.size() == 3, "place: three cells " + s.reason);
    if (s.loads.size() == 3) {
        const double x[3] = { 0.875e-3, 1.25e-3, 1.75e-3 }, v[3] = { 5, 30e-9, 3e-12 };
        for (int i = 0; i < 3; ++i) {
            near(s.loads[i].x, x[i], 1e-12, "place: along");
            near(s.loads[i].y, 1e-3, 1e-12, "place: node y");
            near(s.loads[i].z, 2e-3, 1e-12, "place: node z");
            check(s.loads[i].kind == QChar("RLC"[i]) && s.loads[i].value == v[i]
                      && s.loads[i].dir == QChar('X'), "place: kind and value");
        }
    }
    auto why = [&](QChar d, double x, double y, double z, double r, double l, double c) {
        const SeriesLoadPlacement q = placeSeriesLoads(p, d, x, y, z, r, l, c);
        return q.loads.isEmpty() ? q.reason : QStringLiteral("placed");
    };
    check(why('X', 5e-3, 1e-3, 1e-3, 1, 0, 0).contains("領域の外"), "place: outside");
    check(why('X', 1e-3, 0.1e-3, 1e-3, 1, 0, 0).contains("境界"), "place: boundary");
    check(why('X', 2.9e-3, 1e-3, 1e-3, 1, 30e-9, 0).contains("はみ出"), "place: too long");
    check(why('X', 2.9e-3, 1e-3, 1e-3, 1, 0, 0) == "placed", "place: last cell");
    check(why('X', 1e-3, 1e-3, 1e-3, 0, 0, 0).contains("0 です"), "place: nothing");
    check(why('X', 1e-3, 1e-3, 1e-3, -1, 0, 0).contains("R"), "place: negative");
    p.loads() = s.loads;
    check(why('X', 0.6e-3, 1e-3, 2e-3, 1, 30e-9, 0).contains("既に"), "place: overlaps a load");
    check(why('Z', 0.75e-3, 1e-3, 2.4e-3, 1, 0, 0) == "placed", "place: other direction");
    check(why('X', 0.6e-3, 2e-3, 2e-3, 1, 30e-9, 0) == "placed", "place: other line");
    Feed f;
    f.dir = 'X';
    f.x = 2.6e-3; f.y = 2e-3; f.z = 2e-3;
    p.feeds().push_back(f);
    check(why('X', 2.3e-3, 2e-3, 2e-3, 1, 30e-9, 0).contains("給電"), "place: overlaps a feed");
    // 1 mm の立方体セル: dt²/C0 = μ0·d/3 = 0.419 nH、その 1.5 倍が下限
    Project q;
    makeLoop(q);
    check(placeSeriesLoads(q, 'Z', 5e-3, 0, 0, 0, 0.62e-9, 0).reason.contains("発散"), "place: small L");
    check(placeSeriesLoads(q, 'Z', 5e-3, 0, 0, 0, 0.64e-9, 0).loads.size() == 1, "place: L limit");
    q.general().dt = 0.5 * q.courantDt();   // 1/(4(1−1/4)) = 1/3 倍、dt² も 1/4
    check(placeSeriesLoads(q, 'Z', 5e-3, 0, 0, 0, 0.036e-9, 0).loads.size() == 1, "place: smaller dt");
    check(placeSeriesLoads(q, 'Z', 5e-3, 0, 0, 0, 0.034e-9, 0).loads.isEmpty(), "place: dt limit");
}

// 実カーネル (OpenFDTD): 置いた負荷のぶんだけ、ループの入力インピーダンスが増える
static void testFdtd()
{
    const QString bin = qEnvironmentVariable("OFDX_OFD_BIN");
    if (bin.isEmpty()) {
        printf("SKIP: FDTD runs (set OFDX_OFD_BIN)\n");
        return;
    }
    const double f0 = 2e8;
    auto zin = [&](double r, double l, double c) {
        Project p;
        makeLoop(p);
        p.feeds()[0].z0 = 50;
        if (r + l + c > 0) p.loads() = placeSeriesLoads(p, 'Z', 5e-3, 0, 0, r, l, c).loads;
        p.extraLines() = QStringList{ "rfeed = 50" };
        p.general().f1min = f0; p.general().f1max = 2 * f0; p.general().f1div = 1;
        p.general().hasF1 = true; p.general().hasF2 = false;
        p.general().maxiter = 6000; p.general().converg = 1e-6;
        QTemporaryDir dir;
        QString err;
        p.save(dir.filePath("a.ofd"), &err);
        QProcess k;
        k.setWorkingDirectory(dir.path());
        k.start(bin, { "-n", "2", "a.ofd" });
        k.waitForFinished(60000);
        QFile log(dir.filePath("ofd.log"));
        std::complex<double> z(0, 0);
        if (log.open(QIODevice::ReadOnly))
            for (const QString &line : QString::fromUtf8(log.readAll()).split('\n')) {
                const QStringList t = line.simplified().split(' ');
                if (t.size() > 3 && std::fabs(t[0].toDouble() - f0) < 1) {
                    z = { t[1].toDouble(), t[2].toDouble() };
                    break;
                }
            }
        return z;
    };
    const auto z0 = zin(0, 0, 0), z1 = zin(5, 30e-9, 0) - z0, z2 = zin(0, 0, 30e-12) - z0;
    const double w = 2 * kPi * f0;
    printf("  loop + RL: %.3f %+.3fj, + C: %.3f %+.3fj\n", z1.real(), z1.imag(), z2.real(), z2.imag());
    near(z1.real(), 5, 0.05, "fdtd: R");
    near(z1.imag(), w * 30e-9, 0.03, "fdtd: L");
    // C を小さくすると、ループの浮遊容量 (約 0.16 pF) のぶんずれる
    near(z2.imag(), -1 / (w * 30e-12), 0.02, "fdtd: C");
}

// 画面: 基板を読み、表の端子から入力ができ、結果の表まで届くか
static void testTab()
{
    QTemporaryDir dir;
    const QString path = dir.filePath("b.kicad_pcb");
    {
        QFile f(path);
        check(f.open(QIODevice::WriteOnly), "tab: write");
        f.write(QStringLiteral(
            "(kicad_pcb (version 20221018) (generator t) (general (thickness 1.6))\n"
            "(layers (0 \"F.Cu\" signal) (31 \"B.Cu\" signal))\n(net 0 \"\") (net 1 \"N1\")"
            " (net 2 \"N2\")\n%1)\n").arg(
                track(100, 100, 120, 100, 0.5) + track(100, 105, 120, 105, 0.5, "F.Cu", 2)
                + pad("A", 100, 100) + pad("B", 120, 100) + pad("C", 100, 105, 0.2, 0.2, "F.Cu", 2)
                + pad("D", 120, 105, 0.2, 0.2, "F.Cu", 2)).toUtf8());
    }
    Project p;
    p.circuit().peecCapacitance = false;
    p.circuit().peecSkinEffect = false;
    p.circuit().peecMesh_mm = 5;
    p.circuit().fmin_Hz = p.circuit().fmax_Hz = 1e6;
    p.circuit().fdiv = 0;
    CircuitSolversTab tab(&p);
    check(tab.loadBoard({ path }), "tab: board");
    check(tab.boardPeecInput().text.isEmpty(), "tab: unset terminals are refused");
    check(tab.loadBoard({ path }), "tab: reload clears the table");
    auto *del = [&]() -> QPushButton * {
        for (QPushButton *b : tab.findChildren<QPushButton *>())
            if (b->text() == I18n::tr("cir_bp_del")) return b;
        return nullptr;
    }();
    check(del != nullptr, "tab: remove button");
    if (del) del->click();
    tab.addBoardTerminal(PcbTerminalPair::Port, "A.1", "C.1", 75);
    tab.addBoardTerminal(PcbTerminalPair::Resistor, "B.1", "D.1", 0);
    const PcbPeecInput in = tab.boardPeecInput();
    near(dcOhm(in.text), 2 * strip(20, 0.5) + 1e-6, 1e-6, "tab: loop resistance");
    check(in.cells == 8 && in.text.contains("port = 1 2 75\n")
              && in.text.contains("frequency = 1000000 1000000 0"), "tab: settings are used");

    // 保存して開き直すと、基板と端子が戻る。フォルダごと移しても開ける
    p.circuit().solver = 1;
    p.circuit().peecSpice = true;
    QDir(dir.path()).mkpath("one");
    QDir(dir.path()).mkpath("two");
    const QString one = dir.filePath("one/b.kicad_pcb"), two = dir.filePath("two/b.kicad_pcb");
    check(QFile::copy(path, one) && QFile::copy(path, two), "tab: copies");
    check(tab.loadBoard({ one }) && p.circuitBoard().terminals.size() == 2,
          "tab: the same board keeps its terminals");
    QString err;
    check(p.save(dir.filePath("one/p.ofd"), &err), "tab: save " + err);
    for (const char *n : { "p.ofd", "p.ofdx" })
        QFile::copy(dir.filePath("one/") + n, dir.filePath("two/") + n);
    QFile::remove(one);
    {
        Project q;
        CircuitSolversTab t2(&q);
        t2.show();
        check(q.load(dir.filePath("two/p.ofd"), &err), "tab: load " + err);
        check(q.circuitBoard().files == QStringList{ two }, "tab: relative path");
        check(t2.boardPeecInput().text.remove("spice = 1\n") == in.text, "tab: reopened board gives the same input");
        check(q.circuit().peecSpice, "tab: spice option is saved");
        check(q.circuit().solver == 1 && !q.isModified(), "tab: reopening changes nothing");
        bool solver = false;
        for (QComboBox *c : t2.findChildren<QComboBox *>())
            solver = solver || (c->count() == 3 && c->currentText() == I18n::tr("cir_solver_femq"));
        check(solver, "tab: the solver choice is restored");
        QFile f(dir.filePath("two/p.ofdx")), g(dir.filePath("two/again.ofdx"));
        check(OfdxIO::save(g.fileName(), q) && f.open(QIODevice::ReadOnly)
                  && g.open(QIODevice::ReadOnly) && f.readAll() == g.readAll(),
              "tab: resaving is byte-identical");
        // 別のプロジェクトを開いたら、前の基板は消える
        q.clear();
        emit q.loaded();
        check(!t2.boardPeecInput().text.contains("bar"), "tab: new project has no board");
        // 基板のファイルが無くても、記録は消さない
        check(q.load(dir.filePath("one/p.ofd"), &err) && q.circuitBoard().terminals.size() == 2
                  && t2.boardPeecInput().text.isEmpty(), "tab: a missing board keeps the record");
        // 端子が無くなった基板: 別のパッドへすり替えない
        QFile e(one);
        check(e.open(QIODevice::WriteOnly), "tab: edited board");
        QFile src(two);
        check(src.open(QIODevice::ReadOnly), "tab: source board");
        e.write(src.readAll().replace("\"D\"", "\"E\""));
        e.close();
        check(t2.loadBoard({ one }) && q.circuitBoard().terminals.value(1).b == "D.1"
                  && t2.boardPeecInput().reason.contains("D.1"), "tab: vanished pad is reported");
    }
    // 掃引は対数、SPICE は分割が多いと断る
    p.circuit().solver = 0;
    p.circuit().fmax_Hz = 1e8;
    p.circuit().fdiv = 4;
    p.circuit().peecSpice = true;
    check(tab.loadBoard({ path }), "tab: back to the first copy");
    check(tab.boardPeecInput().text.contains("spice = 1\n")
              && tab.boardPeecInput().text.contains("frequency = 1000000 100000000 4 log\n"),
          "tab: sweep and spice");
    p.circuit().peecMesh_mm = 0.05;
    check(tab.boardPeecInput().reason.contains("SPICE"), "tab: too large for spice");
    p.circuit().peecMesh_mm = 5;

    const QString bin = qEnvironmentVariable("OFDX_PEEC_BIN");
    if (bin.isEmpty()) return;
    qputenv("OPENPEEC_HOME", QFileInfo(bin).absolutePath().toUtf8());
    p.setFilePath(dir.filePath("x.ofd"));
    QPushButton *run = nullptr;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("cir_bp_run")) run = b;
    check(run != nullptr, "tab: run button");
    if (!run) return;
    run->click();
    const QString want = QString::number(2 * strip(20, 0.5) + 1e-6, 'g', 4);
    QString got;
    for (int i = 0; i < 200 && got.isEmpty(); ++i) {
        QEventLoop wait;
        QTimer::singleShot(50, &wait, &QEventLoop::quit);
        wait.exec();
        for (QTableWidget *t : tab.findChildren<QTableWidget *>())
            if (t->columnCount() == 4 && t->rowCount() == 5 && t->item(0, 2)
                && t->horizontalHeaderItem(2)->text() == I18n::tr("cir_ex_r"))
                got = t->item(0, 2)->text();
    }
    near(got.toDouble(), want.toDouble(), 1e-3, "tab: result table");
    const QStringList out = QDir(dir.filePath("circuit_run")).entryList(QDir::Files);
    check(out.contains("peec.s1p") && out.contains("peec.cir"), "tab: result files");
    QStringList shown;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (!b->isHidden()) shown << b->text();
    check(shown.contains(I18n::tr("cir_ex_snp")) && shown.contains(I18n::tr("cir_ex_cir")),
          "tab: save buttons");
    // 抽出結果を FDTD の負荷へ
    p.loads().clear();
    QPushButton *place = nullptr;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("cir_ld_place")) place = b;
    check(place != nullptr, "tab: place button");
    if (!place) return;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { -0.05, 0.05 };
        p.mesh(a).divs = { 20 };
    }
    place->click();
    check(p.loads().size() == 2 && p.loads()[0].kind == 'R' && p.loads()[1].kind == 'L',
          "tab: extracted R and L become loads");
    if (p.loads().size() == 2) {
        near(p.loads()[0].value, got.toDouble(), 1e-3, "tab: load R");
        near(p.loads()[1].value, 28.04e-9, 1e-3, "tab: load L");
    }
    place->click();
    check(p.loads().size() == 2, "tab: the same cells are not used twice");
    if (qEnvironmentVariableIsSet("OFDX_SHOT")) {
        tab.resize(1000, 1400);
        tab.show();
        tab.ensureWidgetVisible(place, 50, 400);
        tab.grab().save(qEnvironmentVariable("OFDX_SHOT"));
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    testTracks();
    testPlanes();
    testRefusals();
    testKernel();
    testProject();
    testFit();
    testPlacement();
    testFdtd();
    testTab();
    printf("pcb_peec: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
