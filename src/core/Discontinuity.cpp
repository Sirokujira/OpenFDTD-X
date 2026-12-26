// Discontinuity.cpp — マイクロストリップの不連続部 (式の素性はヘッダ参照)
#include "Discontinuity.h"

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
    g.valid = g.cs_pF > 0.0 && g.cp_pF > 0.0;
    g.inRange = u >= 0.1 && u <= 3.0 && epsr >= 6.0 && epsr <= 13.0 && sh >= 0.2
                && freq_Hz >= 0.2e9 && freq_Hz <= 18.0e9;
    return g;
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

} // namespace tline
} // namespace ofd
