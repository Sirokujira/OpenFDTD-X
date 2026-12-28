// Discontinuity.cpp — マイクロストリップの不連続部 (式の素性はヘッダ参照)
#include "Discontinuity.h"

#include <algorithm>
#include <cmath>

namespace ofd {
namespace tline {

namespace {
const double kPi = 3.14159265358979323846;
const double kC0 = 299792458.0;
} // namespace

DiscEquiv bendEquiv(double epsr, double w_mm, double h_mm, bool mitered,
                    double freq_Hz)
{
    DiscEquiv e;
    if (!(epsr >= 1.0) || !(w_mm > 0.0) || !(h_mm > 0.0)) return e;
    const double u = w_mm / h_mm;
    const double w = w_mm * 1.0e-3, h = h_mm * 1.0e-3;   // 式は m 単位
    double cPerW, lPerH;
    if (mitered) {
        cPerW = (3.93 * epsr + 0.62) * u + (7.6 * epsr + 3.80);
        lPerH = 440.0 * (1.0 - 1.062 * std::exp(-0.177 * std::pow(u, 0.947)));
    } else {
        cPerW = (10.35 * epsr + 2.5) * u + (2.6 * epsr + 5.64);
        lPerH = 220.0 * (1.0 - 1.35 * std::exp(-0.18 * std::pow(u, 1.39)));
    }
    e.c_pF = cPerW * w;
    e.l1_nH = e.l2_nH = lPerH * h;
    e.valid = true;
    e.inRange = u >= 0.2 && u <= 6.0 && epsr >= 2.36 && epsr <= 10.4
                && freq_Hz * h <= 12.0e6;
    return e;
}

DiscEquiv stepEquiv(double epsr, double w1_mm, double w2_mm, double h_mm,
                    double z01_ohm, double eps1, double z02_ohm, double eps2)
{
    DiscEquiv e;
    if (!(epsr >= 1.0) || !(w1_mm > 0.0) || !(w2_mm > 0.0) || !(h_mm > 0.0)
        || !(z01_ohm > 0.0) || !(z02_ohm > 0.0) || !(eps1 >= 1.0) || !(eps2 >= 1.0))
        return e;
    if (w1_mm == w2_mm) {          // 段差が無い — 回路は素通し (厳密)
        e.valid = e.inRange = true;
        return e;
    }
    // 広い側を W1 として式に当てる
    const bool swap = w2_mm > w1_mm;
    const double wa = swap ? w2_mm : w1_mm, wb = swap ? w1_mm : w2_mm;
    const double r = wa / wb, le = std::log10(epsr);
    const double cPerM = (10.1 * le + 2.33) * r - 12.6 * le - 3.17;
    if (!(cPerM > 0.0)) return e;  // 外挿が破綻する幅の比 (段差が小さすぎる)
    const double ls_nH = (h_mm * 1.0e-3)
        * (40.5 * (r - 1.0) - 75.0 * std::log10(r) + 0.2 * (r - 1.0) * (r - 1.0));
    e.c_pF = std::sqrt(wa * wb) * 1.0e-3 * cPerM;
    // 単位長インダクタンスの比で分ける (ポート 1 / 2 は呼び出し側の向きのまま)
    const double lw1 = z01_ohm * std::sqrt(eps1) / kC0;
    const double lw2 = z02_ohm * std::sqrt(eps2) / kC0;
    e.l1_nH = ls_nH * lw1 / (lw1 + lw2);
    e.l2_nH = ls_nH * lw2 / (lw1 + lw2);
    e.valid = true;
    e.inRange = epsr <= 10.0 && r >= 1.5 && r <= 3.5;
    return e;
}

DiscSParam discSParameters(const DiscEquiv &e, double freq_Hz,
                           double zRef1_ohm, double zRef2_ohm)
{
    DiscSParam s;
    if (!e.valid || !(freq_Hz > 0.0) || !(zRef1_ohm > 0.0) || !(zRef2_ohm > 0.0))
        return s;
    using cd = std::complex<double>;
    const double w = 2.0 * kPi * freq_Hz;
    const cd z1(0.0, w * e.l1_nH * 1.0e-9), z2(0.0, w * e.l2_nH * 1.0e-9);
    const cd y(0.0, w * e.c_pF * 1.0e-12);
    // 直列 z1 — 並列 y — 直列 z2 の ABCD (AD − BC = 1)
    const cd a = 1.0 + z1 * y, b = z1 + z2 + z1 * z2 * y, c = y, d = 1.0 + z2 * y;
    const double r1 = zRef1_ohm, r2 = zRef2_ohm;
    const cd den = a * r2 + b + c * r1 * r2 + d * r1;
    s.s11 = (a * r2 + b - c * r1 * r2 - d * r1) / den;
    s.s22 = (-a * r2 + b - c * r1 * r2 + d * r1) / den;
    s.s21 = 2.0 * std::sqrt(r1 * r2) / den;
    s.valid = true;
    return s;
}


double openEndDl_mm(double epsr, double w_mm, double h_mm, double eps_eff)
{
    if (!(w_mm > 0.0) || !(h_mm > 0.0) || !(epsr >= 1.0)) return 0.0;
    const double u = w_mm / h_mm;
    const double e81 = std::pow(eps_eff, 0.81);
    if (!(e81 > 0.189)) return 0.0;          // Q1 の分母が 0 以下になる
    const double u8544 = std::pow(u, 0.8544);
    const double q1 = 0.434907 * (e81 + 0.26) / (e81 - 0.189)
                      * (u8544 + 0.236) / (u8544 + 0.87);
    const double q2 = 1.0 + std::pow(u, 0.371) / (2.358 * epsr + 1.0);
    const double q3 = 1.0 + 0.5274 * std::atan(0.084 * std::pow(u, 1.9413 / q2))
                                / std::pow(eps_eff, 0.9236);
    const double q4 = 1.0 + 0.0377 * std::atan(0.067 * std::pow(u, 1.456))
                                * (6.0 - 5.0 * std::exp(0.036 * (1.0 - epsr)));
    const double q5 = 1.0 - 0.218 * std::exp(-7.5 * u);
    return h_mm * q1 * q3 * q5 / q4;
}

double openEndDlHammerstad_mm(double epsr, double w_mm, double h_mm)
{
    if (!(w_mm > 0.0) || !(h_mm > 0.0) || !(epsr >= 1.0)) return 0.0;
    const double u = w_mm / h_mm;
    return h_mm * 0.102 * (u + 0.106) / (u + 0.264)
           * (1.166 + (epsr + 1.0) / epsr * (0.9 + std::log(u + 2.475)));
}

GapEquiv gapEquiv(double epsr, double w_mm, double h_mm, double s_mm,
                  double z0_ohm, double eps_eff, double freq_Hz)
{
    GapEquiv g;
    if (!(w_mm > 0.0) || !(h_mm > 0.0) || !(s_mm > 0.0) || !(z0_ohm > 0.0)
        || !(eps_eff >= 1.0) || !(epsr >= 1.0))
        return g;
    g.dl_mm = openEndDl_mm(epsr, w_mm, h_mm, eps_eff);
    if (!(g.dl_mm > 0.0)) return g;
    // C_end = Δl·√εe / (c₀·Z₀)  [F]
    g.cend_pF = g.dl_mm * 1.0e-3 * std::sqrt(eps_eff) / (kC0 * z0_ohm) * 1.0e12;

    const double u = w_mm / h_mm, sh = s_mm / h_mm;
    const double q1 = 0.04598 * (0.03 + std::pow(u, 1.23)) * (0.272 + 0.07 * epsr);
    const double q2 = 0.107 * (u + 9.0) * std::pow(sh, 3.23)
                      + 2.09 * std::pow(sh, 1.05) * (1.5 + 0.3 * u) / (1.0 + 0.6 * u);
    const double q3 = std::exp(-0.5978) - 0.55;
    // 500 pF/m × h [m]
    g.cs_pF = 500.0 * h_mm * 1.0e-3 * std::exp(-1.86 * sh) * q1
              * (1.0 + 4.19 * (1.0 - std::exp(-0.785 * std::sqrt(1.0 / u))));
    g.cp_pF = g.cend_pF * (q2 + q3) / (q2 + 1.0);
    g.cp2_pF = g.cp_pF;
    g.cend2_pF = g.cend_pF;
    g.dl2_mm = g.dl_mm;
    g.valid = g.cs_pF > 0.0 && g.cp_pF > 0.0;
    g.inRange = u >= 0.1 && u <= 3.0 && epsr >= 6.0 && epsr <= 13.0 && sh >= 0.2
                && freq_Hz >= 0.2e9 && freq_Hz <= 18.0e9;
    return g;
}

// 幅の違う線路の間のギャップ (同じ KJK の式の非対称版)。式は細い側を 1 とし
// r = W2/W1 ≥ 1 で書かれているので、太い側が 1 なら入れ替えて解き、結果を戻す。
// r = 1 では Q5 = 1.23、Q3 = Q4 になり対称の式そのものに戻る。
GapEquiv gapEquivAsym(double epsr, double w1_mm, double w2_mm, double h_mm, double s_mm,
                      double z01_ohm, double eps1, double z02_ohm, double eps2,
                      double freq_Hz)
{
    GapEquiv g;
    if (!(w1_mm > 0.0) || !(w2_mm > 0.0) || !(h_mm > 0.0) || !(s_mm > 0.0)
        || !(z01_ohm > 0.0) || !(z02_ohm > 0.0) || !(eps1 >= 1.0) || !(eps2 >= 1.0)
        || !(epsr >= 1.0))
        return g;
    // 各側の開放端
    const double dl1 = openEndDl_mm(epsr, w1_mm, h_mm, eps1);
    const double dl2 = openEndDl_mm(epsr, w2_mm, h_mm, eps2);
    if (!(dl1 > 0.0) || !(dl2 > 0.0)) return g;
    const double ce1 = dl1 * 1.0e-3 * std::sqrt(eps1) / (kC0 * z01_ohm) * 1.0e12;
    const double ce2 = dl2 * 1.0e-3 * std::sqrt(eps2) / (kC0 * z02_ohm) * 1.0e12;

    const bool flip = w2_mm < w1_mm;
    const double wn = flip ? w2_mm : w1_mm;       // 細い側
    const double r = (flip ? w1_mm : w2_mm) / wn;  // 幅の比 ≥ 1
    const double u = wn / h_mm, sh = s_mm / h_mm;
    const double q5 = 1.23 / (1.0 + 0.12 * std::pow(r - 1.0, 0.9));
    const double q1 = 0.04598 * (0.03 + std::pow(u, q5)) * (0.272 + 0.07 * epsr);
    const double q2 = 0.107 * (u + 9.0) * std::pow(sh, 3.23)
                      + 2.09 * std::pow(sh, 1.05) * (1.5 + 0.3 * u) / (1.0 + 0.6 * u);
    const double q3 = std::exp(-0.5978 * std::pow(r, 1.35)) - 0.55;    // 細い側
    const double q4 = std::exp(-0.5978 * std::pow(r, -1.35)) - 0.55;   // 太い側
    g.cs_pF = 500.0 * h_mm * 1.0e-3 * std::exp(-1.86 * sh) * q1
              * (1.0 + 4.19 * (1.0 - std::exp(-0.785 * std::sqrt(1.0 / u) * r)));
    const double cpN = (flip ? ce2 : ce1) * (q2 + q3) / (q2 + 1.0);
    const double cpW = (flip ? ce1 : ce2) * (q2 + q4) / (q2 + 1.0);
    g.cp_pF = flip ? cpW : cpN;
    g.cp2_pF = flip ? cpN : cpW;
    g.cend_pF = ce1;
    g.cend2_pF = ce2;
    g.dl_mm = dl1;
    g.dl2_mm = dl2;
    // 細い側の C_P は (Q2 + Q3) が負になる所 (間隔が範囲より狭い) で負になる。
    // 回路はリアクタンスだけなので解けるから、範囲外の参考値としてそのまま出す
    g.valid = g.cs_pF > 0.0 && std::isfinite(g.cp_pF) && std::isfinite(g.cp2_pF);
    const double u2 = r * u;
    g.inRange = u >= 0.1 && u <= 3.0 && u2 >= 0.1 && u2 <= 3.0 && r <= 3.0
                && epsr >= 6.0 && epsr <= 13.0 && sh >= 0.2
                && freq_Hz >= 0.2e9 && freq_Hz <= 18.0e9;
    return g;
}

// 両側の基準が違う π 形回路: Y = jω[[C_P1 + C_S, −C_S], [−C_S, C_P2 + C_S]]、
// y = √R·Y·√R として S = (I − y)(I + y)⁻¹ (2×2 は閉形式)
DiscSParam gapSParametersAsym(const GapEquiv &g, double freq_Hz,
                              double zRef1_ohm, double zRef2_ohm)
{
    DiscSParam s;
    if (!g.valid || !(freq_Hz > 0.0) || !(zRef1_ohm > 0.0) || !(zRef2_ohm > 0.0)) return s;
    using cd = std::complex<double>;
    const double w = 2.0 * kPi * freq_Hz;
    const cd j(0.0, 1.0);
    const double r1 = zRef1_ohm, r2 = zRef2_ohm;
    const cd y11 = j * w * (g.cp_pF + g.cs_pF) * 1.0e-12 * r1;
    const cd y22 = j * w * (g.cp2_pF + g.cs_pF) * 1.0e-12 * r2;
    const cd y12 = -j * w * g.cs_pF * 1.0e-12 * std::sqrt(r1 * r2);
    const cd det = (1.0 + y11) * (1.0 + y22) - y12 * y12;
    s.s11 = ((1.0 - y11) * (1.0 + y22) + y12 * y12) / det;
    s.s22 = ((1.0 + y11) * (1.0 - y22) + y12 * y12) / det;
    s.s21 = -2.0 * y12 / det;
    s.valid = true;
    return s;
}

DiscSParam gapSParameters(const GapEquiv &g, double freq_Hz, double zRef_ohm)
{
    DiscSParam s;
    if (!g.valid || !(freq_Hz > 0.0) || !(zRef_ohm > 0.0)) return s;
    using cd = std::complex<double>;
    const double w = 2.0 * kPi * freq_Hz;
    const cd yp(0.0, w * g.cp_pF * 1.0e-12);
    const cd zs(0.0, -1.0 / (w * g.cs_pF * 1.0e-12));
    // 並列 yp — 直列 zs — 並列 yp の ABCD (AD − BC = 1)
    const cd a = 1.0 + zs * yp, b = zs, c = 2.0 * yp + yp * yp * zs, d = 1.0 + zs * yp;
    const double r = zRef_ohm;
    const cd den = a * r + b + c * r * r + d * r;
    s.s11 = (a * r + b - c * r * r - d * r) / den;
    s.s22 = (-a * r + b - c * r * r + d * r) / den;
    s.s21 = 2.0 * r / den;
    s.valid = true;
    return s;
}

// T 分岐 — 式は Hammerstad 1981 (Qucs 技術文書の式番号 11.207–11.216 と照合)
TeeEquiv teeEquiv(double epsr, double h_mm, double wa_mm, double wb_mm, double w2_mm,
                  double zla_ohm, double era, double zlb_ohm, double erb,
                  double zl2_ohm, double er2, double freq_Hz)
{
    TeeEquiv e;
    if (!(epsr >= 1.0) || !(h_mm > 0.0) || !(wa_mm > 0.0) || !(wb_mm > 0.0)
        || !(w2_mm > 0.0) || !(zla_ohm > 0.0) || !(zlb_ohm > 0.0) || !(zl2_ohm > 0.0)
        || !(era >= 1.0) || !(erb >= 1.0) || !(er2 >= 1.0) || !(freq_Hz > 0.0))
        return e;
    const double zf0 = 376.730313668;   // 真空の波動インピーダンス
    const double h = h_mm * 1.0e-3;     // 式は m 単位 (長さの比は単位に依らない)
    // 等価平行平板の幅
    const double da = zf0 / zla_ohm * h / std::sqrt(era);
    const double db = zf0 / zlb_ohm * h / std::sqrt(erb);
    const double d2 = zf0 / zl2_ohm * h / std::sqrt(er2);
    // 最初の高次モードの遮断 [Hz]
    const double fpa = 0.4e6 * zla_ohm / h;
    const double fpb = 0.4e6 * zlb_ohm / h;
    const double lda = kC0 / (std::sqrt(era) * freq_Hz);
    const double ldb = kC0 / (std::sqrt(erb) * freq_Hz);
    const double fa = freq_Hz / fpa, fb = freq_Hz / fpb;
    // 主線路の参照面の移動
    const double ra = zla_ohm / zl2_ohm, rb = zlb_ohm / zl2_ohm;
    const double sda = 0.055 * d2 * ra * (1.0 - 2.0 * ra * fa * fa);
    const double sdb = 0.055 * d2 * rb * (1.0 - 2.0 * rb * fb * fb);
    // 分岐の参照面の移動
    const double r = std::sqrt(zla_ohm * zlb_ohm) / zl2_ohm;
    const double q = freq_Hz * freq_Hz / (fpa * fpb);
    const double sd2 = std::sqrt(da * db)
        * (0.5 - r * (0.05 + 0.7 * std::exp(-1.6 * r) + 0.25 * r * q - 0.17 * std::log(r)));
    // 変成比 (巻数比の 2 乗)。周波数とともに負へ向かうので下限で止める
    const double kTiny = 1.0e-6;
    double ta2 = 1.0 - kPi * fa * fa * (ra * ra / 12.0 + std::pow(0.5 - sd2 / da, 2));
    double tb2 = 1.0 - kPi * fb * fb * (rb * rb / 12.0 + std::pow(0.5 - sd2 / db, 2));
    const bool clamped = ta2 < kTiny || tb2 < kTiny;
    ta2 = std::max(ta2, kTiny);
    tb2 = std::max(tb2, kTiny);
    // 接合点の並列サセプタンス [S]
    const double bt = 5.5 * std::sqrt(da * db / (lda * ldb)) * (epsr + 2.0) / epsr
        / (zl2_ohm * std::sqrt(ta2 * tb2)) * std::sqrt(sda * sdb) / d2
        * (1.0 + 0.9 * std::log(r) + 4.5 * r * q - 4.4 * std::exp(-1.3 * r)
           - 20.0 * std::pow(zl2_ohm / zf0, 2));
    if (!std::isfinite(bt) || !std::isfinite(sd2)) return e;

    e.ta2 = ta2;
    e.tb2 = tb2;
    e.bt_S = bt;
    e.da_mm = sda * 1.0e3;
    e.db_mm = sdb * 1.0e3;
    e.d2_mm = sd2 * 1.0e3;
    e.la_mm = 0.5 * w2_mm - e.da_mm;
    e.lb_mm = 0.5 * w2_mm - e.db_mm;
    e.l2_mm = 0.5 * std::max(wa_mm, wb_mm) - e.d2_mm;
    e.fpa_GHz = fpa * 1.0e-9;
    e.fpb_GHz = fpb * 1.0e-9;
    e.valid = true;
    e.inRange = !clamped && freq_Hz < std::min(fpa, fpb);
    return e;
}

// 接合点から見た各ポートのコンダクタンス g_k = 1/(τ_k·R_k) (分岐は τ = 1) を使うと、
// 並列 B_T を挟んだ星形の S は閉形式になる:
//   S_kk = −1 + 2 g_k / (jB + Σg)、 S_jk = 2 √(g_j g_k) / (jB + Σg)
// (Qucs の式 11.219–11.224 と同じもの。そちらは全ポートが同じ基準のとき)
TeeSParam teeSParameters(const TeeEquiv &e, const double zRef_ohm[3])
{
    TeeSParam s;
    if (!e.valid) return s;
    const double tau[3] = { e.ta2, e.tb2, 1.0 };
    double g[3];
    for (int k = 0; k < 3; ++k) {
        if (!(zRef_ohm[k] > 0.0) || !(tau[k] > 0.0)) return s;
        g[k] = 1.0 / (tau[k] * zRef_ohm[k]);
    }
    const std::complex<double> den(g[0] + g[1] + g[2], e.bt_S);
    for (int j = 0; j < 3; ++j)
        for (int k = 0; k < 3; ++k)
            s.s[j][k] = (j == k ? -1.0 : 0.0) + 2.0 * std::sqrt(g[j] * g[k]) / den;
    s.valid = true;
    return s;
}

// クロス — 式は Gupta ほか / Garg-Bahl (Qucs 技術文書の式 11.226–11.231 と照合)。
// 長さは m で計算し、C は pF/m × m、L は nH/m × m の形で単位を落とす。
namespace {
// 幅 wa の腕の超過容量 [pF] (相手の線路の幅 wb)。εr = 9.9 の値
double crossCap_pF(double wa_m, double h_m, double wb_m)
{
    const double u = wa_m / h_m, v = wb_m / h_m;
    const double x = std::log10(u) * (86.6 * v - 30.9 * std::sqrt(v) + 367.0)
                   + v * v * v + 74.0 * v + 130.0;
    return wa_m * (0.25 * x * std::pow(u, -1.0 / 3.0) - 60.0 + 1.0 / (2.0 * v)
                   - 0.375 * u * (1.0 - v));
}
// 幅 wa の腕の直列 L [nH]
double crossInd_nH(double wa_m, double h_m, double wb_m)
{
    const double u = wa_m / h_m, v = wb_m / h_m;
    const double y = 165.6 * v + 31.2 * std::sqrt(v) - 11.8 * v * v;
    return h_m * (y * u - 32.0 * v + 3.0) * std::pow(u, -1.5);
}
} // namespace

CrossEquiv crossEquiv(double h_mm, double w1_mm, double w2_mm, double corr1, double corr2)
{
    CrossEquiv e;
    if (!(h_mm > 0.0) || !(w1_mm > 0.0) || !(w2_mm > 0.0) || !(corr1 > 0.0) || !(corr2 > 0.0))
        return e;
    const double h = h_mm * 1.0e-3, w1 = w1_mm * 1.0e-3, w2 = w2_mm * 1.0e-3;
    e.c1_pF = crossCap_pF(w1, h, w2) * corr1;
    e.c2_pF = crossCap_pF(w2, h, w1) * corr2;
    e.l1_nH = crossInd_nH(w1, h, w2);
    e.l2_nH = crossInd_nH(w2, h, w1);
    const double u = w1 / h, v = w2 / h;
    // 中点の間の L。出典の補正 0.8 倍を含む
    e.lc_nH = 0.8 * h * (5.0 * v * std::cos(kPi / 2.0 * (1.5 - u)) - (1.0 + 7.0 / u) / v - 337.5);
    if (!std::isfinite(e.c1_pF) || !std::isfinite(e.c2_pF) || !std::isfinite(e.l1_nH)
        || !std::isfinite(e.l2_nH) || !std::isfinite(e.lc_nH))
        return CrossEquiv{};
    auto in = [](double x, double lo, double hi) { return x >= lo && x <= hi; };
    e.inRange = in(u, 0.3, 3.0) && in(v, 0.3, 3.0)      // C (どちらの腕も、相手 0.1〜3 を含む)
             && in(u, 0.5, 2.0) && in(v, 0.5, 2.0);     // L
    e.valid = true;
    return e;
}

namespace {
using cplx = std::complex<double>;
// n×n の複素行列 a の逆行列を inv へ (部分ピボットの Gauss-Jordan)。特異なら false
bool invertSmall(int n, const cplx *a, cplx *inv)
{
    cplx m[4][8];
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < 2 * n; ++c)
            m[r][c] = c < n ? a[r * n + c] : cplx(c - n == r ? 1.0 : 0.0, 0.0);
    for (int c = 0; c < n; ++c) {
        int p = c;
        for (int r = c + 1; r < n; ++r)
            if (std::abs(m[r][c]) > std::abs(m[p][c])) p = r;
        if (!(std::abs(m[p][c]) > 1e-300)) return false;
        for (int k = 0; k < 2 * n; ++k) std::swap(m[c][k], m[p][k]);
        const cplx d = m[c][c];
        for (int k = 0; k < 2 * n; ++k) m[c][k] /= d;
        for (int r = 0; r < n; ++r) {
            if (r == c) continue;
            const cplx f = m[r][c];
            for (int k = 0; k < 2 * n; ++k) m[r][k] -= f * m[c][k];
        }
    }
    for (int r = 0; r < n; ++r)
        for (int c = 0; c < n; ++c) inv[r * n + c] = m[r][c + n];
    return true;
}
} // namespace

// 節点 1〜4 (ポート) と 5 (1・3 側の中点)・6 (2・4 側の中点) の節点アドミタンスを組み、
// 中点を消去 (Kron 縮約) した 4×4 の Y から S = (I − y)(I + y)⁻¹ (y = √R·Y·√R)
CrossSParam crossSParameters(const CrossEquiv &e, double freq_Hz,
                             double zRef1_ohm, double zRef2_ohm)
{
    CrossSParam s;
    if (!e.valid || !(freq_Hz > 0.0) || !(zRef1_ohm > 0.0) || !(zRef2_ohm > 0.0)
        || e.l1_nH == 0.0 || e.l2_nH == 0.0 || e.lc_nH == 0.0)
        return s;
    const double w = 2.0 * kPi * freq_Hz;
    const cplx j(0.0, 1.0);
    const cplx yc1 = j * w * e.c1_pF * 1.0e-12, yc2 = j * w * e.c2_pF * 1.0e-12;
    const cplx yl1 = 1.0 / (j * w * e.l1_nH * 1.0e-9);
    const cplx yl2 = 1.0 / (j * w * e.l2_nH * 1.0e-9);
    const cplx ylc = 1.0 / (j * w * e.lc_nH * 1.0e-9);
    // ポート k がつながる中点 (0 = 節点 5、1 = 節点 6) と、その腕の素子
    const int mid[4] = { 0, 1, 0, 1 };
    const cplx ypc[4] = { yc1, yc2, yc1, yc2 }, ypl[4] = { yl1, yl2, yl1, yl2 };
    cplx ypp[16] = {}, ypi[8] = {}, yii[4];
    for (int k = 0; k < 4; ++k) {
        ypp[k * 4 + k] = ypc[k] + ypl[k];
        ypi[k * 2 + mid[k]] = -ypl[k];
    }
    yii[0] = 2.0 * yl1 + ylc;
    yii[3] = 2.0 * yl2 + ylc;
    yii[1] = yii[2] = -ylc;
    cplx yiiInv[4];
    if (!invertSmall(2, yii, yiiInv)) return s;
    // Y = Ypp − Ypi·Yii⁻¹·Yip (Yip = Ypiᵀ)
    cplx yr[16];
    for (int a = 0; a < 4; ++a)
        for (int b = 0; b < 4; ++b) {
            cplx acc = 0.0;
            for (int p = 0; p < 2; ++p)
                for (int q = 0; q < 2; ++q)
                    acc += ypi[a * 2 + p] * yiiInv[p * 2 + q] * ypi[b * 2 + q];
            yr[a * 4 + b] = ypp[a * 4 + b] - acc;
        }
    const double sr[4] = { std::sqrt(zRef1_ohm), std::sqrt(zRef2_ohm),
                           std::sqrt(zRef1_ohm), std::sqrt(zRef2_ohm) };
    cplx ip[16], im[16];
    for (int a = 0; a < 4; ++a)
        for (int b = 0; b < 4; ++b) {
            const cplx yn = sr[a] * yr[a * 4 + b] * sr[b];
            const double id = a == b ? 1.0 : 0.0;
            ip[a * 4 + b] = id + yn;
            im[a * 4 + b] = id - yn;
        }
    cplx ipInv[16];
    if (!invertSmall(4, ip, ipInv)) return s;
    for (int a = 0; a < 4; ++a)
        for (int b = 0; b < 4; ++b) {
            cplx acc = 0.0;
            for (int k = 0; k < 4; ++k) acc += im[a * 4 + k] * ipInv[k * 4 + b];
            s.s[a][b] = acc;
        }
    s.valid = true;
    return s;
}

} // namespace tline
} // namespace ofd
