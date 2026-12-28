// test_discontinuity.cpp — マイクロストリップの不連続部 (直角ベンド・幅のステップ・
//                           ギャップ・開放端・T 分岐・クロス)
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
#include <vector>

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

// T 分岐。S は星形の閉形式で出すので、Qucs 技術文書の別の形
// (n1 = τa(1 + 1/τb + jBz), S11 = (1 − n1)/(1 + n1) ほか。全ポート同じ基準のとき) と突き合わせる
static void testTee()
{
    // 手計算 (PowerShell で式を打ち直した値): εr 9.8、h 0.635 mm、3 本とも Z 50 Ω・εe 6.6、5 GHz
    const TeeEquiv e = teeEquiv(9.8, 0.635, 0.6, 0.6, 0.6, 50, 6.6, 50, 6.6, 50, 6.6, 5e9);
    check(e.valid && e.inRange, "tee: solved, below the higher-order mode cutoff");
    near(e.fpa_GHz, 31.496062992126, 1e-9, "tee: cutoff f_p = 0.4 Z/h");
    near(e.da_mm, 0.0972667235025394, 1e-12, "tee: main-line reference shift");
    near(e.d2_mm, 0.563123900127232, 1e-12, "tee: branch reference shift");
    near(e.ta2, 0.990310000011265, 1e-12, "tee: transformer ratio");
    near(e.bt_S, -2.4415558478263147e-4, 1e-15, "tee: junction susceptance");
    near(e.la_mm, 0.3 - e.da_mm, 1e-15, "tee: main-arm line = W3/2 - d");
    near(e.l2_mm, 0.3 - e.d2_mm, 1e-15, "tee: branch line = W/2 - d2 (negative here)");
    check(e.ta2 == e.tb2 && e.da_mm == e.db_mm, "tee: equal main arms are symmetric");

    // 理想の並列接続: 3 本とも同じ Z なら S11 = −1/3、S21 = S31 = 2/3
    TeeEquiv id = e;
    id.ta2 = id.tb2 = 1.0;
    id.bt_S = 0.0;
    const double z50[3] = { 50, 50, 50 };
    const TeeSParam si = teeSParameters(id, z50);
    check(si.valid, "tee: ideal junction solved");
    near(si.s[0][0].real(), -1.0 / 3.0, 1e-15, "tee: ideal S11 = -1/3");
    near(si.s[1][0].real(), 2.0 / 3.0, 1e-15, "tee: ideal S21 = 2/3");
    near(si.s[2][0].real(), 2.0 / 3.0, 1e-15, "tee: ideal S31 = 2/3");

    // 別の基準インピーダンス・非対称・高い周波数で、Qucs の形と一致・相反・無損失
    struct Case { double wa, wb, w2, za, ea, zb, eb, z2, e2, f; };
    const Case cs[] = { { 0.6, 0.6, 0.6, 50, 6.6, 50, 6.6, 50, 6.6, 5e9 },
                        { 3.0, 3.0, 1.0, 50, 3.3, 50, 3.3, 90, 3.1, 2e9 },
                        { 1.0, 2.0, 0.5, 70, 3.2, 52, 3.4, 95, 3.0, 8e9 } };
    for (const Case &c : cs) {
        const TeeEquiv t = teeEquiv(4.4, 1.6, c.wa, c.wb, c.w2, c.za, c.ea, c.zb, c.eb,
                                    c.z2, c.e2, c.f);
        check(t.valid, "tee: case solved");
        const double z0 = 50.0;
        const double zr[3] = { z0, z0, z0 };
        const TeeSParam s = teeSParameters(t, zr);
        const std::complex<double> j(0.0, 1.0);
        const std::complex<double> jb = j * t.bt_S * z0;
        const double ta = t.ta2, tb = t.tb2;
        const std::complex<double> n1 = ta * (1.0 + 1.0 / tb + jb);
        const std::complex<double> n2 = tb * (1.0 + 1.0 / ta + jb);
        const std::complex<double> n3 = 1.0 / ta + 1.0 / tb + jb;
        bool same = std::abs(s.s[0][0] - (1.0 - n1) / (1.0 + n1)) < 1e-12
                 && std::abs(s.s[1][1] - (1.0 - n2) / (1.0 + n2)) < 1e-12
                 && std::abs(s.s[2][2] - (1.0 - n3) / (1.0 + n3)) < 1e-12
                 && std::abs(s.s[0][2] - 2.0 * std::sqrt(ta) / (1.0 + n1)) < 1e-12
                 && std::abs(s.s[1][2] - 2.0 * std::sqrt(tb) / (1.0 + n2)) < 1e-12
                 && std::abs(s.s[0][1] - 2.0 / (std::sqrt(ta * tb) * (1.0 + jb)
                                                + std::sqrt(ta / tb) + std::sqrt(tb / ta))) < 1e-12;
        check(same, "tee: closed form matches the Qucs form of S");
        // 腕ごとの基準 (表示と同じ) でも、相反 (S 対称) と無損失 (列の電力和 1)
        const double zArm[3] = { c.za, c.zb, c.z2 };
        const TeeSParam sa = teeSParameters(t, zArm);
        bool recip = true, lossless = true;
        for (int a = 0; a < 3; ++a) {
            double pw = 0.0;
            for (int b = 0; b < 3; ++b) {
                recip = recip && std::abs(sa.s[a][b] - sa.s[b][a]) < 1e-15;
                pw += std::norm(sa.s[b][a]);
            }
            lossless = lossless && std::fabs(pw - 1.0) < 1e-12;
        }
        check(recip, "tee: reciprocal");
        check(lossless, "tee: lossless (each column carries unit power)");
    }

    // 主線路の両側で幅が違うとき: 両側を入れ替えると a・b の値が入れ替わり、分岐側
    // (d2・B_T) は変わらない。分岐の参照面までの線路は広い側の W/2 から測る
    {
        const TeeEquiv ab = teeEquiv(4.4, 1.6, 1.0, 2.0, 0.5, 70, 3.2, 52, 3.4, 95, 3.0, 3e9);
        const TeeEquiv ba = teeEquiv(4.4, 1.6, 2.0, 1.0, 0.5, 52, 3.4, 70, 3.2, 95, 3.0, 3e9);
        check(ab.valid && ba.valid && ab.ta2 != ab.tb2 && ab.da_mm != ab.db_mm,
              "tee: unequal main arms give different sides");
        check(ab.ta2 == ba.tb2 && ab.tb2 == ba.ta2 && ab.da_mm == ba.db_mm
                  && ab.db_mm == ba.da_mm && ab.fpa_GHz == ba.fpb_GHz,
              "tee: swapping the main arms swaps their values");
        near(ab.d2_mm, ba.d2_mm, 1e-15, "tee: branch shift independent of the side order");
        near(ab.bt_S, ba.bt_S, 1e-18, "tee: B_T independent of the side order");
        near(ab.l2_mm, 1.0 - ab.d2_mm, 1e-15, "tee: branch line measured from the wider side");
        check(ab.inRange == (3.0 < std::min(ab.fpa_GHz, ab.fpb_GHz)),
              "tee: range uses the lower cutoff of the two sides");
    }

    // 低周波極限: 変成比 → 1、B_T → 0 で理想の並列接続に戻る
    const TeeEquiv lo = teeEquiv(9.8, 0.635, 0.6, 0.6, 0.6, 50, 6.6, 50, 6.6, 50, 6.6, 1e6);
    const TeeSParam sl = teeSParameters(lo, z50);
    check(std::fabs(lo.ta2 - 1.0) < 1e-8 && std::abs(sl.s[0][0] + 1.0 / 3.0) < 1e-5,
          "tee: low-frequency limit is the ideal junction");
    // 高次モードの遮断より上は範囲外。さらに上で変成比が負になる所は下限で止める
    check(!teeEquiv(9.8, 0.635, 0.6, 0.6, 0.6, 50, 6.6, 50, 6.6, 50, 6.6, 32e9).inRange,
          "tee: above f_p is out of range");
    const TeeEquiv hi = teeEquiv(9.8, 0.635, 0.6, 0.6, 0.6, 50, 6.6, 50, 6.6, 50, 6.6, 200e9);
    check(!hi.inRange && hi.ta2 > 0.0 && hi.ta2 <= 1e-6, "tee: negative ratio clamped");
    check(!teeEquiv(9.8, 0.635, 0.0, 0.6, 0.6, 50, 6.6, 50, 6.6, 50, 6.6, 5e9).valid
              && !teeEquiv(9.8, 0.635, 0.6, 0.6, 0.6, 50, 6.6, 50, 6.6, 0, 6.6, 5e9).valid
              && !teeSParameters(TeeEquiv{}, z50).valid,
          "tee: invalid input rejected");
}

// 幅の違うギャップ。S は π 形回路の ABCD (基準が両側で違う形) からの別経路と突き合わせる
static void testGapAsym()
{
    // 手計算 (PowerShell で式を打ち直した値): εr 9.8、h 0.635、W1 0.3 (65 Ω, εe 6.3)、
    // W2 0.6 (50 Ω, εe 6.6)、s 0.2 mm、5 GHz
    const GapEquiv g = gapEquivAsym(9.8, 0.3, 0.6, 0.635, 0.2, 65, 6.3, 50, 6.6, 5e9);
    check(g.valid && g.inRange, "gap asym: solved, inside the fitted range");
    near(g.cs_pF, 0.0173874097227745, 1e-15, "gap asym: series C_S");
    near(g.cp_pF, 0.0057129640084229386, 1e-15, "gap asym: shunt C_P on the narrow side");
    near(g.cp2_pF, 0.019839441757827495, 1e-15, "gap asym: shunt C_P on the wide side");
    near(g.cend_pF, 0.021343246422331666, 1e-15, "gap asym: open end of the narrow line");
    near(g.cend2_pF, 0.034046168534873009, 1e-15, "gap asym: open end of the wide line");
    // 入れ替えると C_P が入れ替わり、C_S は同じ
    const GapEquiv sw = gapEquivAsym(9.8, 0.6, 0.3, 0.635, 0.2, 50, 6.6, 65, 6.3, 5e9);
    check(sw.cs_pF == g.cs_pF && sw.cp_pF == g.cp2_pF && sw.cp2_pF == g.cp_pF,
          "gap asym: swapping the sides swaps C_P and keeps C_S");
    // 同じ幅なら対称の式そのもの (S も同じ)
    {
        const GapEquiv a = gapEquivAsym(9.8, 0.6, 0.6, 0.635, 0.2, 50, 6.6, 50, 6.6, 5e9);
        const GapEquiv b = gapEquiv(9.8, 0.6, 0.635, 0.2, 50, 6.6, 5e9);
        check(a.valid && b.valid && b.cp2_pF == b.cp_pF, "gap asym: equal widths solved");
        near(a.cs_pF, b.cs_pF, 1e-15, "gap asym: equal widths give the symmetric C_S");
        near(a.cp_pF, b.cp_pF, 1e-15, "gap asym: equal widths give the symmetric C_P");
        near(a.cp2_pF, b.cp_pF, 1e-15, "gap asym: both C_P equal");
        const DiscSParam sa = gapSParametersAsym(a, 5e9, 50, 50);
        const DiscSParam sb = gapSParameters(b, 5e9, 50);
        check(std::abs(sa.s11 - sb.s11) < 1e-12 && std::abs(sa.s21 - sb.s21) < 1e-12,
              "gap asym: equal widths give the symmetric S");
    }
    // S: 基準が両側で違う ABCD → S の別経路と一致、無損失
    for (double f : { 0.5e9, 5e9, 15e9 }) {
        const DiscSParam s = gapSParametersAsym(g, f, 65.0, 50.0);
        using C = std::complex<double>;
        const C j(0.0, 1.0);
        const double w = 2.0 * kPi * f, r1 = 65.0, r2 = 50.0;
        const C y1 = j * w * g.cp_pF * 1e-12, y2 = j * w * g.cp2_pF * 1e-12;
        const C zs = 1.0 / (j * w * g.cs_pF * 1e-12);
        const C A = 1.0 + zs * y2, B = zs, Cc = y1 + y2 + y1 * y2 * zs, D = 1.0 + zs * y1;
        const C den = A * r2 + B + Cc * r1 * r2 + D * r1;
        const C s11 = (A * r2 + B - Cc * r1 * r2 - D * r1) / den;
        const C s22 = (-A * r2 + B - Cc * r1 * r2 + D * r1) / den;
        const C s21 = 2.0 * std::sqrt(r1 * r2) / den;
        check(s.valid && std::abs(s.s11 - s11) < 1e-12 && std::abs(s.s22 - s22) < 1e-12
                  && std::abs(s.s21 - s21) < 1e-12,
              "gap asym: S matches the ABCD route");
        check(std::fabs(std::norm(s.s11) + std::norm(s.s21) - 1.0) < 1e-12
                  && std::fabs(std::norm(s.s22) + std::norm(s.s21) - 1.0) < 1e-12,
              "gap asym: lossless");
    }
    // 範囲: 幅の比 3 を超えると範囲外、FR4 も範囲外。不正な入力の拒否
    check(!gapEquivAsym(9.8, 0.2, 0.7, 0.635, 0.2, 75, 6.2, 48, 6.6, 5e9).inRange,
          "gap asym: width ratio above 3 is out of range");
    check(!gapEquivAsym(4.4, 1.0, 2.0, 1.6, 0.4, 75, 3.2, 55, 3.4, 5e9).inRange,
          "gap asym: FR4 is out of range");
    // 間隔が範囲より狭いと細い側の C_P が負になる — 解は出し (無損失のまま)、範囲外と示す
    {
        const GapEquiv n = gapEquivAsym(4.4, 1.5, 3.0, 1.6, 0.2, 70, 3.2, 50, 3.4, 1e9);
        const DiscSParam sn = gapSParametersAsym(n, 1e9, 70, 50);
        check(n.valid && !n.inRange && n.cp_pF < 0.0 && n.cp2_pF > 0.0,
              "gap asym: narrow-side C_P goes negative below s/h 0.2, flagged out of range");
        check(sn.valid && std::fabs(std::norm(sn.s11) + std::norm(sn.s21) - 1.0) < 1e-12,
              "gap asym: still lossless there");
    }
    check(!gapEquivAsym(9.8, 0.0, 0.6, 0.635, 0.2, 65, 6.3, 50, 6.6, 5e9).valid
              && !gapEquivAsym(9.8, 0.3, 0.6, 0.635, 0.2, 65, 6.3, 0, 6.6, 5e9).valid
              && !gapSParametersAsym(GapEquiv{}, 5e9, 50, 50).valid,
          "gap asym: invalid input rejected");
}

// n×n 複素連立方程式 a·x = b (部分ピボット Gauss 消去)。テスト側の独立実装
static bool solveC(int n, std::vector<std::complex<double>> a, std::vector<std::complex<double>> &b)
{
    for (int c = 0; c < n; ++c) {
        int p = c;
        for (int r = c + 1; r < n; ++r)
            if (std::abs(a[r * n + c]) > std::abs(a[p * n + c])) p = r;
        if (std::abs(a[p * n + c]) == 0.0) return false;
        for (int k = 0; k < n; ++k) std::swap(a[c * n + k], a[p * n + k]);
        std::swap(b[c], b[p]);
        for (int r = c + 1; r < n; ++r) {
            const std::complex<double> f = a[r * n + c] / a[c * n + c];
            for (int k = c; k < n; ++k) a[r * n + k] -= f * a[c * n + k];
            b[r] -= f * b[c];
        }
    }
    for (int r = n - 1; r >= 0; --r) {
        for (int k = r + 1; k < n; ++k) b[r] -= a[r * n + k] * b[k];
        b[r] /= a[r * n + r];
    }
    return true;
}

// クロスの S を別経路で: 6 節点の Y にポート電流を入れて解き Z (4×4) を作り、
// S = (z − I)(z + I)⁻¹ (z = Z/√(R_i R_j))。本体は中点を Kron 縮約して Y から出す
static bool crossSFromZ(const CrossEquiv &e, double f, double z1, double z2,
                        std::complex<double> out[4][4])
{
    using C = std::complex<double>;
    const C j(0.0, 1.0);
    const double w = 2.0 * kPi * f;
    const C yc[4] = { j * w * e.c1_pF * 1e-12, j * w * e.c2_pF * 1e-12,
                      j * w * e.c1_pF * 1e-12, j * w * e.c2_pF * 1e-12 };
    const C yl[4] = { 1.0 / (j * w * e.l1_nH * 1e-9), 1.0 / (j * w * e.l2_nH * 1e-9),
                      1.0 / (j * w * e.l1_nH * 1e-9), 1.0 / (j * w * e.l2_nH * 1e-9) };
    const C ylc = 1.0 / (j * w * e.lc_nH * 1e-9);
    std::vector<C> y(36, 0.0);
    auto branch = [&](int a, int b, C g) {
        y[a * 6 + a] += g; y[b * 6 + b] += g; y[a * 6 + b] -= g; y[b * 6 + a] -= g;
    };
    const int mid[4] = { 4, 5, 4, 5 };
    for (int k = 0; k < 4; ++k) {
        y[k * 6 + k] += yc[k];
        branch(k, mid[k], yl[k]);
    }
    branch(4, 5, ylc);
    C zm[4][4];
    for (int k = 0; k < 4; ++k) {
        std::vector<C> rhs(6, 0.0);
        rhs[k] = 1.0;
        if (!solveC(6, y, rhs)) return false;
        for (int r = 0; r < 4; ++r) zm[r][k] = rhs[r];
    }
    const double sr[4] = { std::sqrt(z1), std::sqrt(z2), std::sqrt(z1), std::sqrt(z2) };
    // S = (z − I)(z + I)⁻¹ — 列ごとに (z + I)ᵀ で解く代わりに、S·(z + I) = (z − I) を行ごとに解く
    std::vector<C> zp(16);
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            zp[c * 4 + r] = zm[r][c] / (sr[r] * sr[c]) + (r == c ? 1.0 : 0.0);   // (z + I)ᵀ
    for (int r = 0; r < 4; ++r) {
        std::vector<C> rhs(4);
        for (int c = 0; c < 4; ++c) rhs[c] = zm[r][c] / (sr[r] * sr[c]) - (r == c ? 1.0 : 0.0);
        if (!solveC(4, zp, rhs)) return false;
        for (int c = 0; c < 4; ++c) out[r][c] = rhs[c];
    }
    return true;
}

static void testCross()
{
    // 手計算 (PowerShell で式を打ち直した値): h 1 mm、W1 1 mm、W2 2 mm、補正 1
    const CrossEquiv e = crossEquiv(1.0, 1.0, 2.0, 1.0, 1.0);
    check(e.valid && e.inRange, "cross: solved, inside the fitted range");
    near(e.c1_pF, 0.012125, 1e-15, "cross: C on the W1 line");
    near(e.c2_pF, 0.012851666100382715, 1e-15, "cross: C on the W2 line");
    near(e.l1_nH, 0.26712346314604057, 1e-14, "cross: L on the W1 line");
    near(e.l2_nH, 0.12056170619230636, 1e-14, "cross: L on the W2 line");
    near(e.lc_nH, -0.26754314575050764, 1e-14, "cross: centre L (negative, as the source notes)");
    // 容量の補正はそのまま掛かる
    const CrossEquiv k = crossEquiv(1.0, 1.0, 2.0, 0.8, 1.25);
    near(k.c1_pF, 0.8 * e.c1_pF, 1e-16, "cross: correction scales C1");
    near(k.c2_pF, 1.25 * e.c2_pF, 1e-16, "cross: correction scales C2");
    check(k.l1_nH == e.l1_nH && k.lc_nH == e.lc_nH, "cross: correction leaves L alone");
    // 超過容量は幅の組み合わせで負になる (W1/h = W2/h = 1 で −8.25 pF/m)
    near(crossEquiv(1.0, 1.0, 1.0, 1.0, 1.0).c1_pF, -8.25e-3, 1e-15, "cross: excess C can be negative");

    // S: 別経路 (6 節点を解いた Z から) と一致、相反・無損失・対称
    const double fs[] = { 1e8, 2e9, 10e9 };
    for (double f : fs) {
        const CrossSParam s = crossSParameters(e, f, 50.0, 35.0);
        std::complex<double> ref[4][4];
        check(s.valid && crossSFromZ(e, f, 50.0, 35.0, ref), "cross: S solved both ways");
        double dmax = 0.0;
        bool recip = true, lossless = true;
        for (int a = 0; a < 4; ++a) {
            double pw = 0.0;
            for (int b = 0; b < 4; ++b) {
                dmax = std::max(dmax, std::abs(s.s[a][b] - ref[a][b]));
                recip = recip && std::abs(s.s[a][b] - s.s[b][a]) < 1e-12;
                pw += std::norm(s.s[b][a]);
            }
            lossless = lossless && std::fabs(pw - 1.0) < 1e-12;
        }
        check(dmax < 1e-12, QStringLiteral("cross: Kron route matches the full-node Z route (%1)")
                                .arg(dmax, 0, 'g', 3));
        check(recip, "cross: reciprocal");
        check(lossless, "cross: lossless (each column carries unit power)");
        check(std::abs(s.s[0][0] - s.s[2][2]) < 1e-12 && std::abs(s.s[1][1] - s.s[3][3]) < 1e-12
                  && std::abs(s.s[1][0] - s.s[3][0]) < 1e-12,
              "cross: symmetric under swapping the two ends of each line");
    }
    // 低周波極限: L は短絡、C は開放 → 4 本の並列接続 (同じ Z なら S11 = −1/2、S_jk = 1/2)
    const CrossSParam sl = crossSParameters(e, 1e3, 50.0, 50.0);
    check(sl.valid && std::abs(sl.s[0][0] + 0.5) < 1e-6 && std::abs(sl.s[2][0] - 0.5) < 1e-6
              && std::abs(sl.s[1][0] - 0.5) < 1e-6,
          "cross: low-frequency limit is four lines in parallel");
    // 範囲と不正な入力
    check(!crossEquiv(1.0, 0.2, 1.0, 1.0, 1.0).inRange && !crossEquiv(1.0, 1.0, 2.5, 1.0, 1.0).inRange,
          "cross: outside W/h 0.5 to 2 is out of range");
    check(!crossEquiv(1.0, 0.0, 1.0, 1.0, 1.0).valid && !crossEquiv(1.0, 1.0, 1.0, 0.0, 1.0).valid
              && !crossSParameters(CrossEquiv{}, 1e9, 50, 50).valid
              && !crossSParameters(e, 0.0, 50, 50).valid,
          "cross: invalid input rejected");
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
        // 先の幅を入れると幅の違うギャップ: 行数は同じで C_P が両側の 2 値になる
        check(!OfdxIO::serialize(p).contains("gap_w2_mm"), "tab: no far-width key while it is the same");
        check(t->item(10, 0) && t->item(10, 0)->text() == I18n::tr("tln_dc_gcp"),
              "tab: one C_P for the symmetric gap");
        p.tline().discGapW2_mm = 1.5;
        emit p.loaded();
        check(t->rowCount() == 14 && t->item(10, 0)
                  && t->item(10, 0)->text() == I18n::tr("tln_dc_gcp2")
                  && t->item(10, 1)->text().contains(QStringLiteral(" / ")),
              "tab: two C_P for gaps between different widths");
        check(OfdxIO::serialize(p).contains("gap_w2_mm"), "tab: far width stored");
        const QString fg = dir.filePath("gap.ofdx");
        check(OfdxIO::save(fg, p), "persist: asymmetric gap save");
        Project r;
        check(OfdxIO::load(fg, r) && r.tline().discGapW2_mm == 1.5, "persist: asymmetric gap load");
        check(old.tline().discGapW2_mm == 0.0, "persist: far width defaults to the same width");
        p.tline().discGapW2_mm = 0.0;
        emit p.loaded();
        check(t->item(10, 0) && t->item(10, 0)->text() == I18n::tr("tln_dc_gcp"),
              "tab: back to the symmetric gap");
    }
    // T 分岐: 8 行増える (分岐の Z₀、参照面、変成比、B_T、S 4 つ)。既定の 1 GHz は範囲内
    QCheckBox *tee = nullptr;
    for (QCheckBox *c : tab.findChildren<QCheckBox *>())
        if (c->text() == I18n::tr("tln_d_tee")) tee = c;
    check(tee && tee->isEnabled(), "tab: tee offered for microstrip");
    if (tee) {
        check(!OfdxIO::serialize(p).contains("tee_w3_mm"), "tab: no tee key before the tee is on");
        const int before = t->rowCount();
        tee->setChecked(true);
        check(p.tline().discTee && t->rowCount() == before + 8, "tab: tee rows");
        check(t->item(before + 1, 2) && t->item(before + 1, 2)->text() == I18n::tr("tln_dc_tham"),
              "tab: tee basis names the model");
        check(t->item(before + 4, 2)
                  && t->item(before + 4, 2)->text().startsWith(
                         I18n::tr("tln_dc_tideal").section('%', 0, 0)),
              "tab: tee S shown next to the ideal junction");
        check(OfdxIO::serialize(p).contains("tee_w3_mm"), "tab: tee stored");
        bool noted = false;
        for (QLabel *l : tab.findChildren<QLabel *>())
            if (l->text().contains(I18n::tr("tln_dc_tnote"))) noted = true;
        check(noted, "tab: tee note shown");
        // 保存と読み戻し、キーの無い旧ファイルは既定値
        p.tline().discTeeW3_mm = 0.75;
        const QString ft = dir.filePath("tee.ofdx");
        check(OfdxIO::save(ft, p), "persist: tee save");
        Project r;
        check(OfdxIO::load(ft, r) && r.tline().discTee && r.tline().discTeeW3_mm == 0.75,
              "persist: tee load");
        check(!old.tline().discTee && old.tline().discTeeW3_mm == 1.0, "persist: tee defaults");
        // 主線路の反対側の幅: 行数は同じで、Z₀・参照面・変成比の行が両側の値になる
        check(!OfdxIO::serialize(p).contains("tee_wb_mm"), "tab: no far-side key while it is the same");
        check(t->item(before, 0) && t->item(before, 0)->text() == I18n::tr("tln_dc_tz3")
                  && t->item(before + 2, 0)->text() == I18n::tr("tln_dc_tta"),
              "tab: one value per row for equal main arms");
        p.tline().discTeeWb_mm = 1.5;
        emit p.loaded();
        check(t->rowCount() == before + 8 && t->item(before, 0)
                  && t->item(before, 0)->text() == I18n::tr("tln_dc_tz3b")
                  && t->item(before + 1, 0)->text() == I18n::tr("tln_dc_trefb")
                  && t->item(before + 1, 1)->text().count(QStringLiteral(" / ")) == 2
                  && t->item(before + 2, 0)->text() == I18n::tr("tln_dc_ttab")
                  && t->item(before + 2, 1)->text().contains(QStringLiteral(" / ")),
              "tab: both sides shown for unequal main arms");
        check(t->item(before + 1, 2) && t->item(before + 1, 2)->text() == I18n::tr("tln_dc_tham"),
              "tab: unequal tee at 1 GHz is in range");
        check(OfdxIO::serialize(p).contains("tee_wb_mm"), "tab: far-side width stored");
        const QString fb = dir.filePath("teewb.ofdx");
        check(OfdxIO::save(fb, p), "persist: unequal tee save");
        Project rb;
        check(OfdxIO::load(fb, rb) && rb.tline().discTeeWb_mm == 1.5, "persist: unequal tee load");
        check(old.tline().discTeeWb_mm == 0.0, "persist: far-side width defaults to the same width");
        p.tline().discTeeWb_mm = 0.0;
        emit p.loaded();
        check(t->item(before, 0) && t->item(before, 0)->text() == I18n::tr("tln_dc_tz3"),
              "tab: back to equal main arms");
    }
    // クロス: 8 行増える (W2 の Z₀、C、L、L_c、S 4 つ)。既定 (W 3 / h 1.6、W2 1 mm) は範囲内
    QCheckBox *cross = nullptr;
    for (QCheckBox *c : tab.findChildren<QCheckBox *>())
        if (c->text() == I18n::tr("tln_d_cross")) cross = c;
    check(cross && cross->isEnabled(), "tab: cross offered for microstrip");
    if (cross) {
        check(!OfdxIO::serialize(p).contains("cross_w2_mm"), "tab: no cross key before the cross is on");
        const int before = t->rowCount();
        cross->setChecked(true);
        check(p.tline().discCross && t->rowCount() == before + 8, "tab: cross rows");
        check(t->item(before + 1, 2) && t->item(before + 1, 2)->text() == I18n::tr("tln_dc_xgup"),
              "tab: cross basis names the source");
        check(t->item(before + 4, 2)
                  && t->item(before + 4, 2)->text().startsWith(
                         I18n::tr("tln_dc_tideal").section('%', 0, 0)),
              "tab: cross S shown next to the ideal junction");
        check(OfdxIO::serialize(p).contains("cross_w2_mm"), "tab: cross stored");
        bool noted = false;
        for (QLabel *l : tab.findChildren<QLabel *>())
            if (l->text().contains(I18n::tr("tln_dc_xnote"))) noted = true;
        check(noted, "tab: cross note shown");
        p.tline().discCrossW2_mm = 0.85;
        const QString fx = dir.filePath("cross.ofdx");
        check(OfdxIO::save(fx, p), "persist: cross save");
        Project r;
        check(OfdxIO::load(fx, r) && r.tline().discCross && r.tline().discCrossW2_mm == 0.85,
              "persist: cross load");
        check(!old.tline().discCross && old.tline().discCrossW2_mm == 1.0, "persist: cross defaults");
    }
    if (qEnvironmentVariableIsSet("OFDX_SHOT")) {
        tab.resize(820, 3000);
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
    testGapAsym();
    testTee();
    testCross();
    testTab();
    printf("discontinuity: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
