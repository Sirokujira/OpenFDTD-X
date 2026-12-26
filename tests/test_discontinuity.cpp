// test_discontinuity.cpp — マイクロストリップの不連続部 (直角ベンド・幅のステップ・
//                           ギャップ・開放端)
//
// 参照: 公刊式の手計算値 (式の転記誤りの検出)、T 形回路の入力インピーダンスを
// 直接たどった S11 (ABCD → S の変換とは別の経路)、無損失回路のエネルギー保存、
// 低周波極限 (寄生分が消えて段差だけの反射に戻る)。
#include "core/Discontinuity.h"
#include "core/Project.h"
#include "core/TransmissionLine.h"
#include "io/OfdIO.h"
#include "tabs/TransmissionLineTab.h"

#include "I18n.h"

#include <QApplication>
#include <QCheckBox>
#include <QDoubleSpinBox>
#include <QLabel>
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
static void near(double v, double ref, double tol, const QString &what)
{
    check(std::fabs(v - ref) <= tol,
          QStringLiteral("%1: %2 vs %3").arg(what).arg(v, 0, 'g', 12).arg(ref, 0, 'g', 12));
}
static const double kPi = 3.14159265358979323846;

static void testFormulas()
{
    // 手計算 (εr = 9.8、W = h = 0.635 mm のアルミナ基板)
    const DiscEquiv s = bendEquiv(9.8, 0.635, 0.635, false, 1e9);
    check(s.valid && s.inRange, "bend: valid and in range");
    near(s.c_pF, 0.08575675, 1e-12, "bend: C (right angle)");
    near(s.l1_nH, -0.017827785521108846, 1e-12, "bend: L (right angle, negative here)");
    check(s.l1_nH == s.l2_nH, "bend: both arms equal");
    const DiscEquiv m = bendEquiv(9.8, 0.635, 0.635, true, 1e9);
    near(m.c_pF, 0.07455789, 1e-12, "bend: C (mitred)");
    near(m.l1_nH, 0.030811636552940603, 1e-12, "bend: L (mitred)");
    check(m.c_pF < s.c_pF, "bend: mitring lowers the excess capacitance");

    // 適用範囲 (W/h 0.2〜6、εr 2.36〜10.4、f·h ≤ 12 GHz·mm)
    check(!bendEquiv(9.8, 0.1, 1.0, false, 1e9).inRange, "bend: W/h below 0.2 is out of range");
    check(!bendEquiv(12.0, 1.0, 1.0, false, 1e9).inRange, "bend: er above 10.4 is out of range");
    check(bendEquiv(4.4, 1.0, 1.0, false, 12e9).inRange, "bend: f*h = 12 GHz*mm is in range");
    check(!bendEquiv(4.4, 1.0, 1.0, false, 12.1e9).inRange, "bend: f*h above 12 GHz*mm is out");
    check(!bendEquiv(4.4, 0.0, 1.0, false, 1e9).valid, "bend: zero width rejected");

    // ステップ (εr = 4.4、3 mm → 1 mm、h = 1.6 mm)。Z₀ と ε_eff は分け方の比にだけ効く
    const DiscEquiv st = stepEquiv(4.4, 3.0, 1.0, 1.6, 30.0, 3.5, 70.0, 3.2);
    check(st.valid && st.inRange, "step: valid and in range");
    near(st.c_pF, 0.026342955369455644, 1e-12, "step: C");
    near(st.l1_nH + st.l2_nH, 0.073625449433640508, 1e-12, "step: L1 + L2 = L_S");
    const double lw1 = 30.0 * std::sqrt(3.5), lw2 = 70.0 * std::sqrt(3.2);
    near(st.l1_nH / st.l2_nH, lw1 / lw2, 1e-12, "step: split by L per unit length");
    // 向きを逆にしても同じ回路 (L1 と L2 が入れ替わるだけ)
    const DiscEquiv rv = stepEquiv(4.4, 1.0, 3.0, 1.6, 70.0, 3.2, 30.0, 3.5);
    check(rv.valid && rv.c_pF == st.c_pF, "step: C does not depend on direction");
    near(rv.l1_nH, st.l2_nH, 1e-15, "step: L swaps with direction (1)");
    near(rv.l2_nH, st.l1_nH, 1e-15, "step: L swaps with direction (2)");
    // 段差が無ければ素通し
    const DiscEquiv eq = stepEquiv(4.4, 2.0, 2.0, 1.6, 50.0, 3.3, 50.0, 3.3);
    check(eq.valid && eq.c_pF == 0.0 && eq.l1_nH == 0.0 && eq.l2_nH == 0.0, "step: no step, no circuit");
    // 幅の比が 1 に近いと C が負になる — 出さない
    check(!stepEquiv(4.4, 1.1, 1.0, 1.6, 50.0, 3.3, 52.0, 3.3).valid, "step: ratio too close to 1 rejected");
    check(!stepEquiv(4.4, 4.0, 1.0, 1.6, 25.0, 3.6, 70.0, 3.2).inRange, "step: ratio 4 out of range");
    check(!stepEquiv(12.0, 3.0, 1.0, 1.6, 20.0, 9.0, 45.0, 8.0).inRange, "step: er above 10 out of range");
}

// T 形回路の入力インピーダンスを直接たどった S11
static std::complex<double> s11Direct(const DiscEquiv &e, double f, double r1, double r2)
{
    const double w = 2 * kPi * f;
    const std::complex<double> j(0, 1);
    const std::complex<double> zr = j * w * e.l2_nH * 1e-9 + r2;
    const std::complex<double> zin = j * w * e.l1_nH * 1e-9 + 1.0 / (j * w * e.c_pF * 1e-12 + 1.0 / zr);
    return (zin - r1) / (zin + r1);
}

// ギャップの S を Y 行列から (ABCD とは別の経路): S = (I − zY)(I + zY)⁻¹
static std::complex<double> gapS21FromY(const GapEquiv &g, double f, double z)
{
    using cd = std::complex<double>;
    const double w = 2.0 * kPi * f;
    const cd y11(0.0, w * (g.cp_pF + g.cs_pF) * 1e-12), y21(0.0, -w * g.cs_pF * 1e-12);
    // 2×2 で対称: A = I + zY、S = (I − zY)·A⁻¹。非対角成分だけ要る
    const cd a = 1.0 + z * y11, b = z * y21;
    const cd det = a * a - b * b;
    const cd i11 = a / det, i12 = -b / det;
    const cd m11 = 1.0 - z * y11, m12 = -z * y21;
    return m11 * i12 + m12 * i11;          // (I − zY)A⁻¹ の (2,1) = (1,2)
}

static void testGap()
{
    // 開放端: 公刊式の手計算 (W/h = 10、εr = 9.8、εe = 8 を固定して電卓で
    // Q1 = 0.4353、Q3 = 1.106、Q4 = 1.0968、Q5 ≒ 1 → Δl/h = 0.4389)
    near(openEndDl_mm(9.8, 10.0, 1.0, 8.0), 0.4389, 0.003, "open end: hand-computed KJK value");
    // 独立に作られた Hammerstad の式とは、細い線路で 6%、W/h = 10 で 12% 離れる
    // (それぞれの「誤差」は別の基準に対するもので、互いの差の上限ではない。
    //  2026-12-26 に 5% で突き合わせて落ち、手計算で式の転記は正しいと確かめた)。
    // 大きな食い違い (単位や係数の転記誤り) を拾うため 15% で並べる
    for (double er : { 2.2, 4.4, 9.8 }) {
        for (double u : { 0.3, 1.0, 3.0, 10.0 }) {
            Line L;
            L.kind = Kind::Microstrip;
            L.epsr = er; L.h_mm = 1.0; L.w_mm = u;
            const Result r = analyze(L, 1e9);
            const double kjk = openEndDl_mm(er, u, 1.0, r.epsEff);
            const double ham = openEndDlHammerstad_mm(er, u, 1.0);
            check(r.valid && kjk > 0.0 && std::fabs(kjk / ham - 1.0) < 0.15,
                  QStringLiteral("open end: KJK %1 vs Hammerstad %2 (er %3, W/h %4)")
                      .arg(kjk).arg(ham).arg(er).arg(u));
        }
    }
    check(openEndDl_mm(4.4, 0.0, 1.0, 3.0) == 0.0 && openEndDl_mm(4.4, 1.0, 1.0, 1.0) > 0.0,
          "open end: zero width gives zero, air-like line still works");

    // アルミナ 0.635 mm、50 Ω 付近の線路にギャップ
    Line L;
    L.kind = Kind::Microstrip;
    L.epsr = 9.8; L.h_mm = 0.635; L.w_mm = 0.6;
    const Result r = analyze(L, 5e9);
    const GapEquiv g = gapEquiv(9.8, 0.6, 0.635, 0.2, r.z0_ohm, r.epsEff, 5e9);
    check(g.valid && g.inRange, "gap: solved, inside the fitted range");
    // C_end = Δl·√εe/(c₀Z₀) — 開放端容量が延長長の線路の容量と一致
    near(g.cend_pF * 1e-12, g.dl_mm * 1e-3 * std::sqrt(r.epsEff) / (299792458.0 * r.z0_ohm),
         1e-20, "gap: C_end is the capacitance of the extension length");
    check(g.cs_pF > 0.0 && g.cs_pF < g.cend_pF && g.cp_pF < g.cend_pF,
          "gap: both capacitances are smaller than an isolated open end's");
    // 間隔を広げると 2 つの独立した開放端に戻る
    const GapEquiv far = gapEquiv(9.8, 0.6, 0.635, 6.35, r.z0_ohm, r.epsEff, 5e9);
    check(far.cs_pF < 1e-6 * g.cs_pF, "gap: a wide gap has no series coupling");
    near(far.cp_pF / far.cend_pF, 1.0, 1e-3, "gap: and each end becomes a plain open end");
    double prev = 1e9;
    bool mono = true;
    for (double s : { 0.05, 0.1, 0.2, 0.4, 0.8 }) {
        const GapEquiv gi = gapEquiv(9.8, 0.6, 0.635, s, r.z0_ohm, r.epsEff, 5e9);
        if (!(gi.cs_pF < prev)) mono = false;
        prev = gi.cs_pF;
    }
    check(mono, "gap: the series capacitance falls as the gap widens");

    // S: Y 行列からの経路と一致、無損失、対称
    double prevS21 = 0.0;
    bool rising = true;
    for (double f : { 1e6, 1e8, 1e9, 5e9, 18e9 }) {
        const DiscSParam s = gapSParameters(g, f, r.z0_ohm);
        check(s.valid, "gap: S solved");
        check(std::abs(s.s21 - gapS21FromY(g, f, r.z0_ohm)) < 1e-12,
              QStringLiteral("gap: S21 matches the Y-matrix route at %1 Hz").arg(f));
        near(std::norm(s.s11) + std::norm(s.s21), 1.0, 1e-12, "gap: lossless");
        near(std::abs(s.s11 - s.s22), 0.0, 1e-12, "gap: symmetric");
        if (!(std::abs(s.s21) > prevS21)) rising = false;
        prevS21 = std::abs(s.s21);
    }
    check(rising, "gap: transmission rises with frequency (a series capacitor)");
    // 低周波では |S21| ≒ 2·Z₀·ω·C_S (直列容量だけが効く)
    const double f = 1e6;
    near(std::abs(gapSParameters(g, f, r.z0_ohm).s21)
             / (2.0 * r.z0_ohm * 2.0 * kPi * f * g.cs_pF * 1e-12),
         1.0, 1e-4, "gap: low-frequency |S21| is set by C_S alone");
    // 適用範囲の判定
    check(!gapEquiv(4.4, 3.0, 1.6, 0.2, 50.0, 3.3, 1e9).inRange,
          "gap: FR4 (er 4.4) is outside the fitted range");
    check(!gapEquiv(9.8, 0.6, 0.635, 0.2, r.z0_ohm, r.epsEff, 30e9).inRange,
          "gap: 30 GHz is outside the fitted range");
    check(!gapEquiv(9.8, 0.6, 0.635, 0.0, r.z0_ohm, r.epsEff, 5e9).valid,
          "gap: a zero gap is not a gap");
}

static void testNetwork()
{
    const DiscEquiv b = bendEquiv(4.4, 3.0, 1.6, false, 1e9);
    const DiscEquiv st = stepEquiv(4.4, 3.0, 1.0, 1.6, 30.0, 3.5, 70.0, 3.2);
    for (double f : { 1e6, 1e9, 5e9, 20e9 }) {
        const DiscSParam sb = discSParameters(b, f, 50.0, 50.0);
        const DiscSParam ss = discSParameters(st, f, 30.0, 70.0);
        check(sb.valid && ss.valid, "network: solved");
        check(std::abs(sb.s11 - s11Direct(b, f, 50, 50)) < 1e-12, "bend: S11 matches the circuit");
        check(std::abs(ss.s11 - s11Direct(st, f, 30, 70)) < 1e-12, "step: S11 matches the circuit");
        near(std::norm(sb.s11) + std::norm(sb.s21), 1.0, 1e-12, "bend: lossless");
        near(std::norm(ss.s11) + std::norm(ss.s21), 1.0, 1e-12, "step: lossless");
        near(std::abs(ss.s22), std::abs(ss.s11), 1e-12, "step: |S22| = |S11| (lossless 2-port)");
    }
    // 低周波では寄生分が消える: ベンドは反射なし、ステップは段差だけの反射
    near(std::abs(discSParameters(b, 1.0, 50, 50).s11), 0.0, 1e-9, "bend: no reflection at DC");
    near(discSParameters(st, 1.0, 30, 70).s11.real(), 40.0 / 100.0, 1e-9, "step: (Z2-Z1)/(Z2+Z1) at DC");
    // 周波数とともに寄生分の反射が増える (ベンドの |S11| は単調増加)
    check(std::abs(discSParameters(b, 1e9, 50, 50).s11) < std::abs(discSParameters(b, 10e9, 50, 50).s11),
          "bend: reflection grows with frequency");
    check(!discSParameters(DiscEquiv{}, 1e9, 50, 50).valid, "network: invalid circuit rejected");
}

static void testTab()
{
    QTemporaryDir dir;
    Project p;
    const QByteArray fresh = OfdxIO::serialize(p);
    TransmissionLineTab tab(&p);
    check(OfdxIO::serialize(p) == fresh, "tab: nothing written by default");
    QCheckBox *bend = nullptr, *step = nullptr;
    for (QCheckBox *c : tab.findChildren<QCheckBox *>()) {
        if (c->text() == I18n::tr("tln_d_bend")) bend = c;
        if (c->text() == I18n::tr("tln_d_step")) step = c;
    }
    // 隠れた空の表は不連続部とクロストークの 2 つ。不連続部の節が先にできる
    QTableWidget *t = nullptr;
    for (QTableWidget *q : tab.findChildren<QTableWidget *>())
        if (!t && q->rowCount() == 0 && q->isHidden()) t = q;
    check(bend && step && bend->isEnabled() && step->isEnabled(), "tab: offered for microstrip");
    if (!bend || !step || !t) { check(false, "tab: widgets found"); return; }

    bend->setChecked(true);
    check(!t->isHidden() && t->rowCount() == 4, "tab: bend rows");
    check(p.tline().discBend && OfdxIO::serialize(p).contains("\"discontinuity\""), "tab: stored");
    step->setChecked(true);
    check(t->rowCount() == 9, "tab: bend + step rows");
    // 既定の 3 mm → 1 mm、FR4 1.6 mm は適用範囲内 → 出所の式名が出る
    check(t->item(6, 2) && t->item(6, 2)->text() == I18n::tr("tln_dc_gup"), "tab: step basis");
    near(t->item(6, 1)->text().section(' ', 0, 0).toDouble(), 26.34, 0.005, "tab: step C in fF");

    const QString f = dir.filePath("a.ofdx");
    check(OfdxIO::save(f, p), "persist: save");
    Project q;
    check(OfdxIO::load(f, q) && q.tline().discBend && q.tline().discStep
              && !q.tline().discBendMiter && q.tline().discStepW2_mm == 1.0, "persist: load");
    // 旧ファイル (キーなし) は既定値
    Project old;
    check(!old.tline().discBend && !old.tline().discStep && old.tline().discStepW2_mm == 1.0,
          "persist: defaults");

    // 幅の比が 1 に近い — 表を出さず理由を出す
    bend->setChecked(false);
    p.tline().discStepW2_mm = 2.9;
    emit p.loaded();
    QLabel *note = nullptr;
    for (QLabel *l : tab.findChildren<QLabel *>())
        if (l->text() == I18n::tr("tln_dc_bad")) note = l;
    check(t->isHidden() && note && !note->isHidden(), "tab: too-close ratio explained");

    p.tline().kind = 2;                      // 同軸には無い
    emit p.loaded();
    check(!bend->isEnabled() && !step->isEnabled() && t->isHidden(), "tab: not offered for coax");
    p.tline().kind = 0;
    p.tline().discStepW2_mm = 1.0;
    p.tline().discBend = true;
    emit p.loaded();
    check(bend->isEnabled() && !t->isHidden() && t->rowCount() == 9, "tab: back to microstrip");
    // ギャップ: 5 行増え、注記にギャップの説明が加わる。既定の FR4 は範囲外の参考値
    QCheckBox *gap = nullptr;
    for (QCheckBox *c : tab.findChildren<QCheckBox *>())
        if (c->text() == I18n::tr("tln_d_gap")) gap = c;
    check(gap && gap->isEnabled(), "tab: gap offered for microstrip");
    if (gap) {
        check(!OfdxIO::serialize(p).contains("gap_s_mm"), "tab: no gap key before the gap is on");
        gap->setChecked(true);
        check(p.tline().discGap && t->rowCount() == 14, "tab: gap rows");
        check(t->item(9, 2) && t->item(9, 2)->text().startsWith(I18n::tr("tln_dc_out").section('%', 0, 0)),
              "tab: FR4 gap marked as outside the fitted range");
        check(OfdxIO::serialize(p).contains("gap_s_mm"), "tab: gap stored");
        bool noted = false;
        for (QLabel *l : tab.findChildren<QLabel *>())
            if (l->text().contains(I18n::tr("tln_dc_gnote"))) noted = true;
        check(noted, "tab: gap note shown");
    }
    if (qEnvironmentVariableIsSet("OFDX_SHOT")) {
        tab.resize(820, 2600);
        tab.show();
        tab.grab().save(qEnvironmentVariable("OFDX_SHOT"));
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    testFormulas();
    testNetwork();
    testGap();
    testTab();
    printf("discontinuity: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
