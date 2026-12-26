// test_spice_deck.cpp — 利用者の回路へ PEEC の等価回路を挿して ngspice で解く
//
// 入力の組み立ては単体で、値は ngspice の結果と閉形式 (分圧・RL の過渡) で確かめる。
// ngspice が PATH に無ければ実行の部分だけ飛ばす。OFDX_PEEC_BIN があれば
// 実際の抽出結果 (zin.csv) とも比べる。
#include "io/CircuitIO.h"
#include "io/OfdIO.h"
#include "io/SpiceDeck.h"

#include "I18n.h"
#include "core/Project.h"
#include "tabs/CircuitSolversTab.h"

#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEventLoop>
#include <QFile>
#include <QLabel>
#include <QLineEdit>
#include <QProcess>
#include <QPushButton>
#include <QStandardPaths>
#include <QTabWidget>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>

#include <cmath>
#include <complex>
#include <cstdio>
#include <functional>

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
          QStringLiteral("%1: %2 vs %3").arg(what).arg(v, 0, 'g', 10).arg(ref, 0, 'g', 10));
}
static void put(const QString &path, const QString &text)
{
    QFile f(path);
    check(f.open(QIODevice::WriteOnly) && f.write(text.toUtf8()) >= 0, "write " + path);
}
static QString get(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
}

static const double kPi = 3.14159265358979323846;

// 2 本の結合したセル。ポートは N1-0 と N2-0 (0 は回路の接地ではない)
static const char *kPeec =
    "* OpenPEEC quasi-static PEEC equivalent circuit\n"
    "* reference node 0 = circuit ground\n"
    "* port 1 : N1 0 (z0 = 50 ohm)\n"
    "* port 2 : N2 0 (z0 = 50 ohm)\n"
    "RS1 N1 X1 5.0e-01\n"
    "LS1 X1 0 1.0e-08\n"
    "RS2 N2 X2 1.0e+00\n"
    "LS2 X2 0 4.0e-08\n"
    "KS1_2 LS1 LS2 5.0e-01\n"
    ".end\n";

static const char *kNet =
    "driver\n"
    "* comment\n"
    "V1 in 0 AC 1 PULSE(0 1 0 1p 1p 1 2)\n"
    "R1 in a\n"
    "+ 50\n"
    "Ra a2 0 1meg\n"
    "R2 b c 50 ; tail\n"
    "Xq c d MYR scale=2\n"
    ".subckt MYR p q scale=1\n"
    "Rz p inner 1\n"
    "Ry inner q 1\n"
    ".ends\n"
    "Rg d 0 1\n"
    ".tran 10p 2n\n"
    ".ac dec 5 1meg 1g\n"
    ".print tran v(a)\n"
    "+ v(b)\n"
    ".end\n"
    "Rnot x y 1\n";

static SpiceRunOptions options(const QStringList &probes)
{
    SpiceRunOptions o;
    o.tstep = "10p"; o.tstop = "2n"; o.acPoints = "5"; o.f0 = "1meg"; o.f1 = "1g";
    o.probes = probes;
    return o;
}

static void testParse()
{
    const SpiceCircuitInfo i = SpiceDeckIO::inspect(kNet);
    check(i.nodes == QStringList({ "in", "a", "a2", "b", "c", "d" }), "inspect: nodes " + i.nodes.join(' '));
    check(i.cards.tran && i.cards.tstep == "10p" && i.cards.tstop == "2n", "inspect: tran");
    check(i.cards.ac && i.cards.acPoints == "5" && i.cards.f0 == "1meg" && i.cards.f1 == "1g",
          "inspect: ac");
    const SpiceCircuitInfo m = SpiceDeckIO::inspect("t\nM1 d g s b NM\nQ1 c b2 e QN\nD1 k 0 DX\n");
    check(m.nodes == QStringList({ "d", "g", "s", "b", "c", "b2", "e", "k" }) && !m.cards.tran,
          "inspect: semiconductors " + m.nodes.join(' '));

    const PeecCircuit p = SpiceDeckIO::parsePeec(kPeec);
    check(p.ports.size() == 2 && p.ports[1] == SpiceConnection("N2", "0") && p.floating, "peec: ports");
    check(p.body.count('\n') == 5 && !p.body.contains(".end"), "peec: body");
    check(!SpiceDeckIO::parsePeec(QString(kPeec).replace("circuit ground", "infinity (capacitive PEEC)"))
               .floating, "peec: capacitive keeps node 0");
    check(!SpiceDeckIO::parsePeec("").valid(), "peec: empty");
}

static void testBuild(const QString &dir)
{
    const PeecCircuit pc = SpiceDeckIO::parsePeec(kPeec);
    const QVector<SpiceConnection> con{ { "a", "a2" }, { "", "" } };
    auto build = [&](const QString &net, PeecInsert in = PeecInsert::None,
                     const QVector<SpiceConnection> &c = {}, const SpiceRunOptions &o = options({ "a" })) {
        return SpiceDeckIO::build(net, dir, pc, c, in, o, "out");
    };
    const QString t = build(kNet, PeecInsert::Extracted, con).text;
    check(t.startsWith("OpenFDTD-X: driver\n"), "build: title");
    check(t.contains("R1 in a\n+ 50\n"), "build: continuation kept");
    check(!t.contains(".print") && !t.contains("+ v(b)") && !t.contains(".tran 10p 2n\n.ac"),
          "build: analyses replaced");
    check(!t.contains("Rnot"), "build: stops at .end");
    check(t.contains(".subckt OFDX_PEEC p1 m1 p2 m2\n") && t.contains("LS1 X1 OFDXREF 1.0e-08\n")
              && t.contains("KS1_2 LS1 LS2 5.0e-01\n"), "build: subckt");
    check(t.contains("XOFDX_PEEC a a2 ofdx_nc2p ofdx_nc2m OFDX_PEEC\n"), "build: instance");
    check(t.contains("tran 10p 2n 0 10p\nwrdata out_tran.dat v(a)\n"
                     "ac dec 5 1meg 1g\nwrdata out_ac.dat v(a)\n"), "build: control");
    const QString ideal = build(kNet, PeecInsert::Ideal, con).text;
    check(ideal.contains("ROFDXIDEAL1 a a2 1e-6\n") && !ideal.contains("OFDX_PEEC"), "build: ideal");

    // コマンドを実行させない
    const SpiceDeck bad = build("t\nR1 a 0 1\n*# shell touch PWNED\n  *# shell touch PWNED\n"
                                ".CONTROL\nshell touch PWNED\n.ENDC\nR2 a 0 2\n.end\n");
    check(!bad.text.contains("PWNED") && bad.text.contains("R2 a 0 2") && bad.warnings.size() == 1,
          "safe: commands removed");
    put(dir + "/bad.lib", ".model D1 D\n.control\nshell touch PWNED\n.endc\n");
    put(dir + "/star.lib", ".model D1 D\n *# shell touch PWNED\n");
    put(dir + "/good.lib", ".lib tt\n.model D1 D\n.endl\n");
    put(dir + "/nest.lib", ".incl \"bad.lib\"\n");
    for (const char *f : { "bad.lib", "star.lib", "nest.lib" })
        for (const char *c : { ".include ", ".INC ", ".lib " })
            check(build(QString("t\nR1 a 0 1\n") + c + f + " tt\n").reason.contains("コマンド"),
                  QString("safe: %1%2").arg(c, f));
    const SpiceDeck ok = build("t\nR1 a 0 1\n.lib 'good.lib' tt\n");
    check(ok.text.contains("\"" + QDir::cleanPath(dir + "/good.lib") + "\" tt\n"), "build: lib path " + ok.reason);
    check(build("t\nR1 a 0 1\n.include none.lib\n").reason.contains("開けません"), "build: missing include");
    check(build("t\nR1 a 0 1\n.include\"bad.lib\"\n").text.isEmpty(), "safe: glued include");
    check(build("t\nR1 a 0 1\n.model x d_process(file=\"sh\")\n").text.isEmpty(), "safe: d_process");
    check(build(kNet, PeecInsert::None, {}, options({ "a)", "a" })).reason.contains("使えない"), "safe: probe");
    check(build(kNet, PeecInsert::Extracted, { { "a\nshell", "b" } }).text.isEmpty(), "safe: connection");
    SpiceRunOptions evil = options({ "a" });
    evil.tstop = "2n;shell";
    check(build(kNet, PeecInsert::None, {}, evil).text.isEmpty(), "safe: numbers");

    check(build(kNet, PeecInsert::None, {}, options({ "zz" })).reason.contains("無い節点"), "build: unknown probe");
    check(build(kNet, PeecInsert::None, {}, options({})).reason.contains("節点を"), "build: no probe");
    check(build(kNet, PeecInsert::Extracted, { { "a", "" } }).reason.contains("両方"), "build: half");
    check(build(kNet, PeecInsert::Extracted, { { "a", "A" } }).reason.contains("同じ"), "build: same node");
    check(build(kNet, PeecInsert::Extracted, {}).reason.contains("どこにも"), "build: unconnected");
    check(build(kNet, PeecInsert::Extracted, { { "a", "zz" } }).reason.contains("無い節点"), "build: typo");
    check(build("only a title\n").reason.contains("素子"), "build: empty");
    SpiceRunOptions rev = options({ "a" });
    rev.f0 = "2g";
    check(build(kNet, PeecInsert::None, {}, rev).reason.contains("AC"), "build: reversed range");
    rev = options({ "a" });
    rev.tstep = "1f"; rev.tstop = "1";
    check(build(kNet, PeecInsert::None, {}, rev).reason.contains("多すぎ"), "build: too many points");

    const auto table = SpiceDeckIO::readTable(" 1e3  2 -3 \nx y z\n 2e3 4 5\n1 2\n", 3);
    check(table.size() == 2 && table[1][2] == 5 && table[0][2] == -3, "table");
}

static void wait(int ms, const std::function<bool()> &done)
{
    for (int i = 0; i < ms / 20 && !done(); ++i) {
        QEventLoop l;
        QTimer::singleShot(20, &l, &QEventLoop::quit);
        l.exec();
    }
}

static void testTab(const QString &dir, bool run)
{
    Project p;
    const QByteArray fresh = OfdxIO::serialize(p);
    check(!fresh.contains("\"spice\""), "tab: nothing by default");
    QDir(dir).mkpath("one/circuit_run");
    put(dir + "/one/n.cir", kNet);
    put(dir + "/one/circuit_run/peec.cir", kPeec);
    p.setFilePath(dir + "/one/p.ofd");
    CircuitSolversTab tab(&p);
    emit p.loaded();
    QLineEdit *file = nullptr;
    for (QLineEdit *e : tab.findChildren<QLineEdit *>())
        if (e->placeholderText() == "circuit.cir") file = e;
    check(file != nullptr, "tab: netlist field");
    if (!file) return;
    file->setText(dir + "/one/n.cir");
    CircuitSpice &c = p.circuitSpice();
    check(c.netlist == QFileInfo(dir + "/one/n.cir").absoluteFilePath() && c.tstep == "10p"
              && c.f1 == "1g" && c.probes == "in a a2 b", "tab: values come from the netlist " + c.probes);
    // 1 mm ... ポート 1 を a - a2 へ。b 側の 2 本目はつながない
    c.connections = { { "a", "a2" }, { "", "" } };
    c.probes = "a a2";
    emit p.loaded();
    const SpiceDeck d = tab.spiceDeck(PeecInsert::Extracted, "spice_with");
    check(d.text.contains("XOFDX_PEEC a a2 "), "tab: deck " + d.reason);

    QString err;
    check(p.save(dir + "/one/p.ofd", &err), "tab: save");
    check(get(dir + "/one/p.ofdx").contains("\"netlist\": \"n.cir\""), "tab: relative path");
    {
        Project q;
        CircuitSolversTab t2(&q);
        check(q.load(dir + "/one/p.ofd", &err) && !q.isModified(), "tab: loading changes nothing");
        check(q.circuitSpice().connections == c.connections && q.circuitSpice().probes == "a a2"
                  && q.circuitSpice().netlist == c.netlist, "tab: restored");
        check(t2.spiceDeck(PeecInsert::Extracted, "spice_with").text == d.text, "tab: same deck");
        check(OfdxIO::save(dir + "/one/again.ofdx", q)
                  && get(dir + "/one/again.ofdx") == get(dir + "/one/p.ofdx"), "tab: byte-identical");
        q.clear();
        check(OfdxIO::serialize(q) == fresh, "tab: clear");
    }
    if (!run) return;

    QPushButton *go = nullptr;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("cir_run_spice")) go = b;
    check(go && go->isEnabled(), "tab: run button");
    if (!go) return;
    QTableWidget *res = nullptr;
    for (QTableWidget *t : tab.findChildren<QTableWidget *>())
        if (t->columnCount() == 6 && t->horizontalHeaderItem(2)
            && t->horizontalHeaderItem(2)->text() == I18n::tr("cir_sp_c_max")) res = t;
    check(res != nullptr, "tab: result table");
    if (!res) return;
    go->click();
    check(!go->isEnabled(), "tab: running");
    wait(20000, [&] { return go->isEnabled(); });
    check(res->rowCount() == 4, "tab: 2 nodes x 2 cases");

    // 閉形式: a - a2 の間は R + jωL (結合した相手は開放)、a2 は 1 MΩ で接地
    const QString run1 = dir + "/one/circuit_run/spice_with";
    const auto ac = SpiceDeckIO::readTable(get(run1 + "_ac.dat"), 5);
    const auto id = SpiceDeckIO::readTable(get(dir + "/one/circuit_run/spice_without_ac.dat"), 5);
    check(ac.size() == 16 && id.size() == 16, "ngspice: AC points");
    if (ac.isEmpty() || id.isEmpty()) return;
    const auto &r = ac.last();
    const std::complex<double> z(0.5, 2 * kPi * r[0] * 10e-9);
    const auto diff = (std::complex<double>(r[1], r[2]) - std::complex<double>(r[3], r[4]));
    const auto want = z / (50.0 + z + 1e6);
    near(diff.real(), want.real(), 1e-3, "ngspice: AC real");
    near(diff.imag(), want.imag(), 1e-3, "ngspice: AC imag");
    near(id.last()[1], id.last()[3], 1e-9, "ngspice: ideal is a short");

    // 接地へ直に落とすと RL の過渡: v(a) = V·(Rp + R·e^{-t/τ})/(R + Rp)、τ = L/(R + Rp)
    put(dir + "/one/n.cir", "t\nV1 in 0 AC 1 PULSE(0 1 0 1p 1p 1 2)\nR1 in a 50\n");
    c.connections = { { "a", "0" }, { "", "" } };
    c.probes = "a";
    c.tstep = "1p"; c.tstop = "1n";
    emit p.loaded();
    go->click();
    wait(20000, [&] { return go->isEnabled(); });
    const auto tr = SpiceDeckIO::readTable(get(run1 + "_tran.dat"), 2);
    check(tr.size() > 900, "ngspice: transient points");
    for (const double at : { 0.1e-9, 0.2e-9, 0.6e-9 })
        for (int i = 1; i < tr.size(); ++i)
            if (tr[i][0] >= at) {
                const double tau = 10e-9 / 50.5, t = tr[i][0] - 0.5e-12;
                near(tr[i][1], (0.5 + 50 * std::exp(-t / tau)) / 50.5, 3e-3, "ngspice: RL step");
                break;
            }

    // 失敗は理由を出す (前回の結果を見せない)
    put(dir + "/one/n.cir", "t\nV1 a 0 1\nD1 a 0 NOMODEL\n");
    emit p.loaded();
    go->click();
    wait(20000, [&] { return go->isEnabled(); });
    check(res->isHidden() && !QFileInfo::exists(run1 + "_ac.dat"), "ngspice: failure is not a result");
    bool said = false;
    for (QLabel *l : tab.findChildren<QLabel *>()) said = said || l->text().contains("nomodel", Qt::CaseInsensitive);
    check(said, "ngspice: the reason is shown");

    // 実カーネルの抽出結果: 等価回路を挿した分圧が zin.csv の Zin から決まる値になる
    const QString peec = qEnvironmentVariable("OFDX_PEEC_BIN");
    if (peec.isEmpty()) {
        printf("SKIP: PEEC run (set OFDX_PEEC_BIN)\n");
        return;
    }
    Project g;
    Geometry u;
    u.materialId = 1;
    u.g[0] = 0; u.g[1] = 0.05; u.g[2] = 0; u.g[3] = 1e-3; u.g[4] = 0; u.g[5] = 1e-4;
    g.geometries().push_back(u);
    CircuitPortRow &pr = g.circuitPorts()[0];
    pr.x2_m = 0.05;
    pr.y1_m = pr.y2_m = 0.5e-3;
    pr.z1_m = pr.z2_m = 0.05e-3;
    g.circuit().peecSpice = true;
    g.circuit().peecMesh_mm = 10;
    g.circuit().peecSkinEffect = false;
    g.circuit().peecCapacitance = false;
    g.circuit().fmin_Hz = 1e8; g.circuit().fmax_Hz = 1e8; g.circuit().fdiv = 0;
    const QString rd = dir + "/one/circuit_run";
    put(rd + "/x.peec", CircuitIO::peecText(g).text);
    QProcess k;
    k.setWorkingDirectory(rd);
    k.start(peec, { "x.peec" });
    k.waitForFinished(30000);
    std::complex<double> zin;
    for (const QString &l : get(rd + "/zin.csv").split('\n')) {
        const QStringList t = l.split(',');
        if (t.size() > 3 && t[1].toDouble() > 0) zin = { t[2].toDouble(), t[3].toDouble() };
    }
    check(std::abs(zin) > 1, "peec: Zin");
    put(dir + "/one/n.cir", "t\nV1 in 0 AC 1\nR1 in a 50\n");
    c.connections = { { "a", "0" } };
    c.tran = false;
    c.acPoints = "1"; c.f0 = "1e8"; c.f1 = "1e9";
    emit p.loaded();
    go->click();
    wait(20000, [&] { return go->isEnabled(); });
    const auto kz = SpiceDeckIO::readTable(get(run1 + "_ac.dat"), 3);
    check(!kz.isEmpty(), "peec: solved");
    if (kz.isEmpty()) return;
    const auto v = zin / (50.0 + zin);
    printf("  PEEC in SPICE: v = %.6f %+.6fj, from Zin %.6f %+.6fj\n", kz[0][1], kz[0][2],
           v.real(), v.imag());
    near(kz[0][1], v.real(), 1e-3, "peec: real");
    near(kz[0][2], v.imag(), 1e-3, "peec: imag");
    // 解けなかった抽出の peec.cir (PEEC は先に書く) を等価回路として使わない
    {
        qputenv("OPENPEEC_HOME", QFileInfo(peec).absolutePath().toUtf8());
        Project b;
        b.geometries().push_back(u);
        b.circuitPorts()[0].x2_m = 0.05;          // 棒の端から外れたポート
        b.circuit().peecSpice = true;
        b.circuit().fmin_Hz = b.circuit().fmax_Hz = 1e8;
        b.circuit().fdiv = 0;
        QDir(dir).mkpath("two/circuit_run");
        put(dir + "/two/circuit_run/peec.cir", kPeec);   // 前に成功した抽出
        b.setFilePath(dir + "/two/p.ofd");
        CircuitSolversTab bad(&b);
        emit b.loaded();
        QTableWidget *ports = nullptr;
        for (QTableWidget *q : bad.findChildren<QTableWidget *>())
            if (q->columnCount() == 3 && q->horizontalHeaderItem(1)
                && q->horizontalHeaderItem(1)->text() == I18n::tr("cir_sp_plus")) ports = q;
        check(ports && ports->rowCount() == 2, "peec: earlier circuit is offered");
        QPushButton *ex = nullptr;
        for (QPushButton *q : bad.findChildren<QPushButton *>())
            if (q->text() == I18n::tr("cir_run_extract")) ex = q;
        check(ex != nullptr, "peec: extraction button");
        if (ex) {
            ex->click();
            wait(20000, [&] { return ex->isEnabled(); });
            check(QFileInfo::exists(dir + "/two/circuit_run/peec.log")
                      && !QFileInfo::exists(dir + "/two/circuit_run/peec.cir"),
                  "peec: a failed extraction leaves no circuit");
            check(ports && ports->rowCount() == 0, "peec: ports are cleared");
        }
    }
    if (qEnvironmentVariableIsSet("OFDX_SHOT")) {
        put(dir + "/one/n.cir", "t\nV1 in 0 AC 1 PULSE(0 5 1n 0.5n 0.5n 10n 20n)\nR1 in a 5\n"
                                "R2 b 0 50\nC2 b 0 20p\n");
        c.connections = { { "a", "b" } };
        c.probes = "b";
        c.tran = true; c.tstep = "20p"; c.tstop = "40n";
        c.acPoints = "50"; c.f0 = "1meg"; c.f1 = "2g";
        emit p.loaded();
        go->click();
        wait(20000, [&] { return go->isEnabled(); });
        for (QTabWidget *t : tab.findChildren<QTabWidget *>()) t->setCurrentIndex(2);
        tab.resize(1000, 1500);
        tab.show();
        tab.grab().save(qEnvironmentVariable("OFDX_SHOT"));
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    QTemporaryDir dir;
    testParse();
    testBuild(dir.path());
    const bool have = !QStandardPaths::findExecutable("ngspice").isEmpty();
    if (!have) printf("SKIP: ngspice runs (not on PATH)\n");
    testTab(dir.path(), have);
    check(!QFileInfo::exists("PWNED") && !QFileInfo::exists(dir.path() + "/PWNED"), "safe: nothing ran");
    printf("spice_deck: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
