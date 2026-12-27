// FlankingTransmission.cpp — 側路伝搬の経路合成 (詳細は .h)
#include "FlankingTransmission.h"

#include <cmath>
#include <limits>

namespace ofd {
namespace flanking {

Combined combine(const std::vector<Path> &paths)
{
    Combined out;
    double sum = 0.0, sumBase = 0.0;
    double weakest = 0.0;

    for (size_t i = 0; i < paths.size(); ++i) {
        const Path &p = paths[i];
        if (!p.enabled) continue;
        if (!std::isfinite(p.R_dB) || !std::isfinite(p.deltaR_dB)) continue;
        const double r = p.R_dB + p.deltaR_dB;
        sum     += std::pow(10.0, -r / 10.0);
        sumBase += std::pow(10.0, -p.R_dB / 10.0);
        // 合成後に最も弱い (透過率が最大の) 経路 — ここを直さない限り
        // 全体は良くならない、という説明のために持っておく
        if (out.paths == 0 || r < weakest) { weakest = r; out.weakestIndex = int(i); }
        ++out.paths;
    }
    if (out.paths == 0 || !(sum > 0.0) || !(sumBase > 0.0)) return out;

    out.rw_dB = -10.0 * std::log10(sum);
    out.base_dB = -10.0 * std::log10(sumBase);
    out.gain_dB = out.rw_dB - out.base_dB;
    out.valid = true;
    return out;
}

double kij(Junction j, bool straight, double mPerp_kgm2, double mPath_kgm2)
{
    if (!(mPerp_kgm2 > 0.0) || !(mPath_kgm2 > 0.0))
        return std::numeric_limits<double>::quiet_NaN();
    const double M = std::log10(mPerp_kgm2 / mPath_kgm2);
    const double base = (j == Junction::Cross) ? 8.7 : 5.7;
    const double lin = straight ? ((j == Junction::Cross) ? 17.1 : 14.1) : 0.0;
    return base + lin * M + 5.7 * M * M;
}

double massLawRw(double m_kgm2)
{
    if (!(m_kgm2 >= 150.0) || !std::isfinite(m_kgm2))
        return std::numeric_limits<double>::quiet_NaN();
    return 37.5 * std::log10(m_kgm2) - 42.0;
}

double pathRw(double Ri_dB, double Rj_dB, double Kij_dB,
              double partitionArea_m2, double junctionLength_m,
              double deltaR_dB)
{
    if (!(partitionArea_m2 > 0.0) || !(junctionLength_m > 0.0))
        return std::numeric_limits<double>::quiet_NaN();
    const double l0 = 1.0;   // 基準長さ [m]
    return 0.5 * (Ri_dB + Rj_dB) + deltaR_dB + Kij_dB
         + 10.0 * std::log10(partitionArea_m2 / (l0 * junctionLength_m));
}

} // namespace flanking
} // namespace ofd
