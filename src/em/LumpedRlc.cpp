// LumpedRlc.cpp — 集中定数 RLC のインピーダンス (実装)
#include "LumpedRlc.h"

#include <algorithm>
#include <cmath>

namespace ofd {
namespace em {

namespace {
const double kPi = 3.14159265358979323846;   // MSVC 対策 (M_PI を使わない)
}

RlcImpedance rlcImpedance(const RlcModel &m, double f_Hz)
{
    RlcImpedance z;
    if (f_Hz <= 0) return z;
    const bool hasR = m.r_ohm > 0;
    const bool hasL = m.l_H > 0;
    const bool hasC = m.c_F > 0;
    if (!hasR && !hasL && !hasC) return z;

    const double w = 2.0 * kPi * f_Hz;
    z.xL_ohm = hasL ? w * m.l_H : 0.0;
    z.xC_ohm = hasC ? 1.0 / (w * m.c_F) : 0.0;

    if (m.topology == RlcTopology::Series) {
        // Z = R + j(ωL − 1/ωC) — 不在の素子は短絡 (0 Ω)。
        // R も hasR で切る: 負値をそのまま二乗すると「絶対値ぶんの抵抗が
        // ある」ことになり、表が「—」なのに |Z| だけ増える食い違いになる
        const double r = hasR ? m.r_ohm : 0.0;
        const double x = z.xL_ohm - z.xC_ohm;
        z.resistance_ohm = r;
        z.reactance_ohm = x;
        z.magnitude_ohm = std::sqrt(r * r + x * x);
    } else {
        // Y = G + j(ωC − 1/ωL) — 不在の素子はアドミタンス 0 (開放)
        const double g = hasR ? 1.0 / m.r_ohm : 0.0;
        const double bC = hasC ? w * m.c_F : 0.0;
        const double bL = hasL ? 1.0 / (w * m.l_H) : 0.0;
        const double b = bC - bL;
        const double y2 = g * g + b * b;
        // 無損失並列 LC の共振点は |Y| = 0 = 開放。0 Ω (短絡) と偽らない
        if (y2 <= 0) return z;
        // Z = 1/Y = (G − jB)/|Y|²
        z.resistance_ohm = g / y2;
        z.reactance_ohm = -b / y2;
        z.magnitude_ohm = 1.0 / std::sqrt(y2);
    }
    z.valid = true;
    return z;
}

double rlcResonanceHz(double l_H, double c_F)
{
    if (l_H <= 0 || c_F <= 0) return 0.0;
    return 1.0 / (2.0 * kPi * std::sqrt(l_H * c_F));
}

RlcFit fitSeriesRlc(const std::vector<ZSample> &samples)
{
    RlcFit none;
    std::vector<ZSample> z;
    for (const ZSample &s : samples)
        if (s.f_Hz > 0 && std::isfinite(s.r_ohm) && std::isfinite(s.x_ohm)
            && std::hypot(s.r_ohm, s.x_ohm) > 0)
            z.push_back(s);
    if (z.empty()) return none;

    // X = ω·L − (1/ω)·S (S = 1/C)。R と X は独立に決まる
    double sw = 0, sr = 0, ll = 0, ls = 0, ss = 0, lx = 0, sx = 0;
    for (const ZSample &s : z) {
        const double w = 2.0 * kPi * s.f_Hz;
        const double g = 1.0 / (s.r_ohm * s.r_ohm + s.x_ohm * s.x_ohm);
        sw += g;           sr += g * s.r_ohm;
        ll += g * w * w;   ls -= g;            ss += g / (w * w);
        lx += g * w * s.x_ohm;                 sx -= g * s.x_ohm / w;
    }
    const double r = std::max(0.0, sr / sw);
    auto make = [&](double l, double s) {
        RlcFit f;
        f.model.r_ohm = r;
        f.model.l_H = std::max(0.0, l);
        f.model.c_F = s > 0 ? 1.0 / s : 0.0;
        f.valid = r > 0 || l > 0 || s > 0;
        for (const ZSample &q : z) {
            const double w = 2.0 * kPi * q.f_Hz;
            const double x = w * f.model.l_H - (s > 0 ? s / w : 0.0);
            f.maxRelError = std::max(f.maxRelError, std::hypot(r - q.r_ohm, x - q.x_ohm)
                                                        / std::hypot(q.r_ohm, q.x_ohm));
        }
        return f;
    };
    const RlcFit fl = make(lx / ll, 0), fc = make(0, sx / ss);
    RlcFit best = fc.maxRelError < fl.maxRelError ? fc : fl;
    const double det = ll * ss - ls * ls;
    if (z.size() > 1 && det > 1e-9 * ll * ss) {
        const double l = (lx * ss - sx * ls) / det, s = (sx * ll - lx * ls) / det;
        if (l > 0 && s > 0) {
            const RlcFit f = make(l, s);
            if (f.maxRelError < 0.5 * best.maxRelError && best.maxRelError > 1e-3) best = f;
        }
    }
    return best;
}

} // namespace em
} // namespace ofd
