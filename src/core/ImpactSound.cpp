// ImpactSound.cpp — 床衝撃音の素床レベルの予測 (EN 12354-2 Annex B)
#include "ImpactSound.h"

#include <cmath>

namespace ofd {
namespace impact {

BareFloor bareFloorLnw(double mass_kgm2)
{
    BareFloor b;
    if (!(mass_kgm2 > 0.0) || !std::isfinite(mass_kgm2)) return b;
    b.lnEqW_dB = 164.0 - 35.0 * std::log10(mass_kgm2);
    b.inRange = mass_kgm2 >= 100.0 && mass_kgm2 <= 600.0;
    b.valid = true;
    return b;
}

double surfaceMass(double thickness_mm, double density_kgm3)
{
    return thickness_mm * 1.0e-3 * density_kgm3;
}

} // namespace impact
} // namespace ofd
