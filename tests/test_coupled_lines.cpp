// test_coupled_lines.cpp — 結合線路 (近端/遠端クロストーク)
//
// 参照: ストリップラインの等角写像 (厳密)、OpenFEM の静電解析 (独立な実装)、
// 整合した方向性結合器の閉形式、無損失回路のエネルギー保存。
#include "core/CoupledLines.h"
#include "core/Project.h"
#include "io/OfdIO.h"
#include "io/Touchstone.h"
#include "tabs/TransmissionLineTab.h"

#include "I18n.h"

#include <QApplication>
#include <QCheckBox>
#include <QFile>
#include <QTableWidget>
#include <QTemporaryDir>

#include <cmath>
#include <cstdio>

using namespace ofd;
using namespace ofd::tline;

static int g_checks = 0, g_fail = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (!ok) { ++g_fail; printf("FAIL: %s\n", qPrintable(what)); }
}
static void near(double v, double ref, double rel, const QString &what)
{
    check(std::fabs(v - ref) <= rel * std::fabs(ref),
          QStringLiteral("%1: %2 vs %3").arg(what).arg(v, 0, 'g', 12).arg(ref, 0, 'g', 12));
}
static const double kPi = 3.14159265358979323846;
static const double kC0 = 299792458.0;

static Line line(Kind k, double w, double h, double er)
{
    Line L;
    L.kind = k; L.w_mm = w; L.h_mm = h; L.epsr = er;
    L.tanD = 0; L.sigma_Sm = 0;
    return L;
}

static void testStatic()
{
    // 積分方程式の解き方 (電荷の展開・対数特異性・収束判定) を厳密解と比べる
    const double c[][3] = { { 3, 1.6, 3 }, { 0.4, 1, 0.05 }, { 8, 1, 0.02 }, { 0.05, 1, 0.3 } };
    for (const auto &q : c) {
        const Line L = line(Kind::Stripline, q[0], q[1], 4.4);
        const CoupledStatic e = coupledStatic(L, q[2]), n = coupledStriplineNumeric(L, q[2]);
        check(e.valid && n.valid, "stripline: solved");
        near(n.zEven_ohm, e.zEven_ohm, 1e-7, "stripline: even vs conformal map");
        near(n.zOdd_ohm, e.zOdd_ohm, 1e-7, "stripline: odd vs conformal map");
        check(e.epsEven == 4.4 && e.epsOdd == 4.4, "stripline: homogeneous");
    }
    // 離せば 1 本の線路に戻る
    const Line s1 = line(Kind::Stripline, 1, 1, 2.2);
    near(coupledStatic(s1, 20).zEven_ohm, analyze(s1, 1e9).z0_ohm, 1e-9, "stripline: far apart");
    near(coupledStatic(s1, 20).zOdd_ohm, analyze(s1, 1e9).z0_ohm, 1e-9, "stripline: far apart (odd)");

    // OpenFEM (導体厚 0、W = S = h = 0.4 mm、εr = 4.4、箱 ±16 mm)。刻みを半分・1/4 にして
    // 外挿した値。箱の側面が磁気壁なので偶モードには 5e-4 ほどの打ち切りが残る
    const CoupledStatic m = coupledStatic(line(Kind::Microstrip, 0.4, 0.4, 4.4), 0.4);
    near(m.zEven_ohm, 80.7426, 1e-3, "microstrip: even vs OpenFEM");
    near(m.zOdd_ohm, 60.6316, 2e-4, "microstrip: odd vs OpenFEM");
    near(m.epsEven, 3.39409, 1e-3, "microstrip: even eps vs OpenFEM");
    near(m.epsOdd, 2.88379, 2e-4, "microstrip: odd eps vs OpenFEM");
    // 離せば 1 本 (Hammerstad-Jensen は 0.2% 級)
    for (double u : { 0.1, 1.0, 4.0 })
        for (double er : { 1.0, 4.4, 12.9 }) {
            const Line L = line(Kind::Microstrip, u, 1, er);
            const CoupledStatic f = coupledStatic(L, 300);
            near(f.zEven_ohm, analyze(L, 1e9).z0_ohm, 4e-3, "microstrip: far apart");
            near(f.epsOdd, analyze(L, 1e9).epsEff, 5e-3, "microstrip: far apart eps");
        }
    // 寸法を同じ比で変えても変わらない / 近いほど強い / 誘電率が高いと影像の級数が長い
    const CoupledStatic big = coupledStatic(line(Kind::Microstrip, 40, 40, 4.4), 40);
    near(big.zOdd_ohm, m.zOdd_ohm, 1e-12, "microstrip: scale invariance");
    const CoupledStatic close = coupledStatic(line(Kind::Microstrip, 0.4, 0.4, 4.4), 0.05);
    check(close.zEven_ohm > m.zEven_ohm && close.zOdd_ohm < m.zOdd_ohm, "microstrip: closer is stronger");
    check(m.epsEven > m.epsOdd, "microstrip: the odd mode sees more air");
    // εr → 大で充填率は一定に近づく: ε_eff/εr が εr = 80 と 100 でほぼ同じ
    const CoupledStatic a = coupledStatic(line(Kind::Microstrip, 1, 1, 80), 1);
    const CoupledStatic b = coupledStatic(line(Kind::Microstrip, 1, 1, 100), 1);
    near(b.epsOdd - a.epsOdd, 20 * (a.epsOdd - 1) / 79, 5e-3, "microstrip: high permittivity");

    const Line L = line(Kind::Microstrip, 1, 1, 4.4);
    check(!coupledStatic(L, 0).valid && !coupledStatic(line(Kind::Coax, 1, 1, 4.4), 1).valid
              && !coupledStatic(line(Kind::Microstrip, 0, 1, 4.4), 1).valid
              && !coupledStatic(line(Kind::Stripline, 1000, 1, 4.4), 1).valid, "invalid input is refused");
}

static void testNetwork()
{
    // √(Z₀e·Z₀o) で終端した均質媒質の結合器: 1/4 波長で NEXT = (Ze−Zo)/(Ze+Zo)、
    // 反射と遠端は全周波数で 0
    Line L = line(Kind::Stripline, 0.4, 1, 2.2);
    const CoupledStatic st = coupledStatic(L, 0.05);
    L.length_mm = 25;
    const double z = std::sqrt(st.zEven_ohm * st.zOdd_ohm);
    const double fq = kC0 / std::sqrt(2.2) / (4 * 25e-3);
    const double k = (st.zEven_ohm - st.zOdd_ohm) / (st.zEven_ohm + st.zOdd_ohm);
    near(std::abs(coupledSParameters(L, st, fq, z).s31), k, 1e-9, "coupler: quarter-wave NEXT");
    for (double f : { 0.1, 0.7, 1.0, 1.6 }) {
        const CoupledSParam s = coupledSParameters(L, st, f * fq, z);
        const double th = 0.5 * kPi * f;
        near(std::abs(s.s31), k * std::sin(th) / std::sqrt(1 - k * k * std::cos(th) * std::cos(th)), 1e-9,
             "coupler: NEXT over frequency");
        check(std::abs(s.s11) < 1e-12 && std::abs(s.s41) < 1e-12, "coupler: matched and directive");
    }
    // 無損失なら各ポートへ入った電力の和 = 1 (終端が合っていなくても)
    Line M = line(Kind::Microstrip, 0.4, 0.4, 4.4);
    M.length_mm = 80;
    const CoupledStatic ms = coupledStatic(M, 0.4);
    for (double f : { 2e8, 3e9, 1.1e10 }) {
        const CoupledSParam s = coupledSParameters(M, ms, f, 50);
        near(std::norm(s.s11) + std::norm(s.s21) + std::norm(s.s31) + std::norm(s.s41), 1, 1e-12,
             "microstrip: energy");
    }
    // 弱い結合の遠端: 速度差で決まり、周波数と長さに比例する。
    const double z0 = std::sqrt(ms.zEven_ohm * ms.zOdd_ohm);
    const double x1 = std::abs(coupledSParameters(M, ms, 1e7, z0).s41);
    near(std::abs(coupledSParameters(M, ms, 2e7, z0).s41), 2 * x1, 1e-3, "microstrip: FEXT grows with f");
    // 低周波の回路近似と一致: FEXT = ½·jω·ℓ·(C_m·Z − L_m/Z) (符号も)
    const double lE = ms.zEven_ohm * std::sqrt(ms.epsEven) / kC0, lO = ms.zOdd_ohm * std::sqrt(ms.epsOdd) / kC0;
    const double cE = std::sqrt(ms.epsEven) / kC0 / ms.zEven_ohm, cO = std::sqrt(ms.epsOdd) / kC0 / ms.zOdd_ohm;
    const double w = 2 * kPi * 1e6, lm = 0.5 * (lE - lO), cm = 0.5 * (cO - cE);
    const CoupledSParam s = coupledSParameters(M, ms, 1e6, 50);
    near(s.s41.imag(), 0.5 * w * 0.08 * (cm * 50 - lm / 50), 1e-3, "microstrip: FEXT circuit limit");
    near(s.s31.imag(), 0.5 * w * 0.08 * (cm * 50 + lm / 50), 1e-3, "microstrip: NEXT circuit limit");
    // 損失: 減衰は 2 モードに掛かる
    M.tanD = 0.02;
    // 誘電損は基板にある電界の分だけ: α_D = (π/λ₀)·√ε_eff·tanδ·q、q = (εr/ε_eff)·(ε_eff−1)/(εr−1)
    const Result od = fromStatic(M, ms.zOdd_ohm, ms.epsOdd, 5e9);
    near(od.alphaD_Npm, kPi * 5e9 / kC0 * std::sqrt(ms.epsOdd) * 0.02
                            * (4.4 / ms.epsOdd) * (ms.epsOdd - 1) / 3.4, 1e-9, "loss: partial filling");
    const CoupledSParam ls = coupledSParameters(M, ms, 5e9, 50);
    check(std::norm(ls.s11) + std::norm(ls.s21) + std::norm(ls.s31) + std::norm(ls.s41) < 0.9, "loss: absorbs");
}

static void testTab()
{
    QTemporaryDir dir;
    Project p;
    const QByteArray fresh = OfdxIO::serialize(p);
    TransmissionLineTab tab(&p);
    check(OfdxIO::serialize(p) == fresh, "tab: nothing written by default");
    QCheckBox *show = nullptr;
    for (QCheckBox *c : tab.findChildren<QCheckBox *>())
        if (c->text() == I18n::tr("tln_xt_show")) show = c;
    QTableWidget *t = nullptr;
    for (QTableWidget *q : tab.findChildren<QTableWidget *>())
        if (!t || q->isHidden()) t = q;
    check(show && show->isEnabled() && t && t->isHidden(), "tab: off by default");
    if (!show || !t) return;
    show->setChecked(true);
    check(!t->isHidden() && t->rowCount() == 7, "tab: results");
    check(p.tline().xtalkShow && OfdxIO::serialize(p).contains("\"coupled\""), "tab: stored");

    p.tline().w_mm = p.tline().h_mm = p.tline().xtalkGap_mm = 0.4;
    p.tline().tanD = 0; p.tline().sigma_Sm = 0;
    emit p.loaded();
    check(t->item(1, 1) && t->item(1, 1)->text().startsWith("60.63"), "tab: odd impedance shown");
    check(t->item(2, 1) && t->item(2, 1)->text().startsWith("121.26"), "tab: differential is twice the odd");

    QString err;
    const QString path = dir.filePath("c.s4p");
    check(tab.writeCoupledTouchstone(path, &err) == 201, "s4p: written " + err);
    TouchstoneData d;
    check(Touchstone::read(path, &d, &err, 4) && d.ports == 4 && !d.column1Only && d.freqHz.size() == 201,
          "s4p: read back " + err);
    if (d.freqHz.size() == 201) {
        const Line L = [&] { Line q = line(Kind::Microstrip, 0.4, 0.4, 4.4); q.length_mm = 50; return q; }();
        const CoupledSParam s = coupledSParameters(L, coupledStatic(L, 0.4), d.freqHz[100], 50);
        near(d.freqHz[100], 1e9, 1e-9, "s4p: centre frequency");
        // 1-2 と 3-4 がそれぞれ 1 本の線路
        const std::complex<double> want[4] = { s.s11, s.s21, s.s31, s.s41 };
        const int port[4][4] = { { 1, 2, 3, 4 }, { 2, 1, 4, 3 }, { 3, 4, 1, 2 }, { 4, 3, 2, 1 } };
        bool ok = true;
        for (int c = 0; c < 4; ++c)
            for (int k = 0; k < 4; ++k)
                ok = ok && std::abs(d.at(100, port[c][k], c + 1) - want[k]) < 1e-7;
        check(ok, "s4p: port order");
    }
    const QString f = dir.filePath("a.ofdx");
    check(OfdxIO::save(f, p), "persist: save");
    Project q;
    check(OfdxIO::load(f, q) && q.tline().xtalkShow && q.tline().xtalkGap_mm == 0.4, "persist: load");

    p.tline().kind = 2;                      // 同軸には無い
    emit p.loaded();
    check(!show->isEnabled() && t->isHidden(), "tab: not offered for coax");
    p.tline().kind = 0;
    emit p.loaded();
    if (qEnvironmentVariableIsSet("OFDX_SHOT")) {
        p.tline().tanD = 0.02; p.tline().sigma_Sm = 5.8e7;
        emit p.loaded();
        tab.resize(820, 2350);
        tab.show();
        tab.grab().save(qEnvironmentVariable("OFDX_SHOT"));
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    testStatic();
    testNetwork();
    testTab();
    printf("coupled_lines: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
