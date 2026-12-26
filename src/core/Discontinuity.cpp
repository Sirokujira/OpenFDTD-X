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

} // namespace tline
} // namespace ofd
