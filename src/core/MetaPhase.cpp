// MetaPhase.cpp
#include "MetaPhase.h"

#include <algorithm>
#include <cmath>
#include <complex>

namespace ofd {

namespace {
const double kPi = 3.14159265358979323846;
bool sameFreq(double a, double b) { return std::fabs(a - b) <= 1e-6 * std::fabs(b); }
}

int MetaPhaseLibrary::validCount() const
{
    int n = 0;
    for (const MetaPhasePoint &p : points) if (p.ok) ++n;
    return n;
}

double MetaPhaseLibrary::coverage_deg() const
{
    bool any = false;
    double lo = 0.0, hi = 0.0;
    for (const MetaPhasePoint &p : points) {
        if (!p.ok) continue;
        lo = any ? std::min(lo, p.phase_deg) : p.phase_deg;
        hi = any ? std::max(hi, p.phase_deg) : p.phase_deg;
        any = true;
    }
    return hi - lo;
}

double MetaPhaseLibrary::maxStep_deg() const
{
    double worst = 0.0;
    const MetaPhasePoint *prev = nullptr;
    for (const MetaPhasePoint &p : points) {
        if (!p.ok) continue;
        if (prev) worst = std::max(worst, std::fabs(p.phase_deg - prev->phase_deg));
        prev = &p;
    }
    return worst;
}

double MetaPhaseLibrary::minT0() const
{
    bool any = false;
    double lo = 0.0;
    for (const MetaPhasePoint &p : points) {
        if (!p.ok) continue;
        lo = any ? std::min(lo, p.t0) : p.t0;
        any = true;
    }
    return lo;
}

QString MetaPhaseLibrary::toCsv() const
{
    QString s = QStringLiteral("size_nm,status,T0,phase_deg\n");
    for (const MetaPhasePoint &p : points) {
        s += QString::number(p.size_nm, 'g', 10);
        s += p.ok ? QStringLiteral(",ok,%1,%2\n").arg(p.t0, 0, 'g', 10)
                                                 .arg(p.phase_deg, 0, 'g', 10)
                  : QStringLiteral(",failed,,\n");   // 値を作らない
    }
    return s;
}

MetaPhaseLibrary buildMetaPhaseLibrary(const QVector<MetaPhaseRun> &runs,
                                       double freqHz, bool te,
                                       double theta_deg, double phi_deg)
{
    // 偏波の横成分の向き (カーネルの規約: 法線入射では TE = E//y, TM = E//x)
    const double ph = (theta_deg == 0.0) ? 0.0 : phi_deg * kPi / 180.0;
    const double ux = te ? -std::sin(ph) : std::cos(ph);
    const double uy = te ?  std::cos(ph) : std::sin(ph);

    MetaPhaseLibrary lib;
    bool have = false;
    double prev = 0.0;
    for (const MetaPhaseRun &r : runs) {
        MetaPhasePoint pt;
        pt.size_nm = r.size_nm;
        bool gotT = false;
        for (const rcwa::OrderPoint &o : r.orders.points)
            if (o.m == 0 && o.n == 0 && o.te == te && sameFreq(o.freqHz, freqHz)) {
                pt.t0 = o.t;
                gotT = true;
            }
        for (const rcwa::AmplitudePoint &a : r.amps.points) {
            if (a.m != 0 || a.n != 0 || a.te != te || !sameFreq(a.freqHz, freqHz))
                continue;
            const std::complex<double> v = a.t[0] * ux + a.t[1] * uy;
            if (!gotT || !(std::abs(v) > 1e-9)) continue;   // 振幅 0 に位相は無い
            double deg = std::arg(v) * 180.0 / kPi;
            if (have) deg += 360.0 * std::round((prev - deg) / 360.0);
            pt.phase_deg = prev = deg;
            // 0 次光の電場は s 成分 (TE、水平) と p 成分に分かれる
            const double all = std::norm(a.t[0]) + std::norm(a.t[1]) + std::norm(a.t[2]);
            const double s = std::norm(a.t[1] * std::cos(ph) - a.t[0] * std::sin(ph)) / all;
            pt.copol = te ? s : 1.0 - s;
            if (pt.copol > 1.0 - 1e-9) pt.copol = 1.0;       // 対称な場合の丸め誤差
            pt.ok = have = true;
        }
        lib.points.push_back(pt);
    }
    return lib;
}

} // namespace ofd
