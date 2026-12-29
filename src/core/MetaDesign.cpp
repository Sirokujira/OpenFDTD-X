// MetaDesign.cpp
#include "MetaDesign.h"
#include "Project.h"
#include "../io/GdsIO.h"

#include <QHash>

#include <algorithm>
#include <cmath>
#include <complex>
#include <utility>

namespace ofd {

namespace {

const double kPi = 3.14159265358979323846;
const double kDeg = kPi / 180.0;

struct Pick { double size = 0.0, phase = 0.0, t0 = 0.0; };

double wrap180(double d) { return d - 360.0 * std::round(d / 360.0); }

// ライブラリの点と、その間を 1 nm 刻みで線形補間した候補。位相が大きく飛ぶ区間
// (展開が信用できない) と、失敗した点をまたぐ区間は補間しない。
QVector<Pick> candidates(const MetaPhaseLibrary &lib)
{
    QVector<Pick> out;
    for (int i = 0; i < lib.points.size(); ++i) {
        const MetaPhasePoint &a = lib.points[i];
        if (!a.ok) continue;
        out.push_back({ a.size_nm, a.phase_deg, a.t0 * a.copol });
        if (i + 1 >= lib.points.size()) continue;
        const MetaPhasePoint &b = lib.points[i + 1];
        if (!b.ok || std::fabs(b.phase_deg - a.phase_deg) > 120.0) continue;
        const int n = qBound(1, int(std::ceil(b.size_nm - a.size_nm - 1e-9)), 200);
        for (int k = 1; k < n; ++k) {
            const double w = double(k) / n;
            out.push_back({ a.size_nm + w * (b.size_nm - a.size_nm),
                            a.phase_deg + w * (b.phase_deg - a.phase_deg),
                            a.t0 * a.copol + w * (b.t0 * b.copol - a.t0 * a.copol) });
        }
    }
    return out;
}

struct Assignment {
    double offset = 0.0;
    double efficiency = 0.0, rms = 0.0;
    QVector<Pick> picks;           // targets と 1:1
};

// 目標の波面への寄与 √T cos(φ − φ目標 − offset) が最大の寸法を選ぶ。offset は
// 光の働きを変えないので、1° 刻みで全部試して効率が最大のものを使う。
Assignment assign(const QVector<double> &targets, const QVector<Pick> &cand)
{
    Assignment out;
    if (targets.isEmpty() || cand.isEmpty()) return out;
    auto bin = [](double deg) {
        const int b = int(std::lround(deg - 360.0 * std::floor(deg / 360.0)));
        return b % 360;
    };
    // 位相 1° ごとに最良の候補とその寄与
    QVector<int> best(360, 0);
    QVector<std::complex<double>> gain(360);
    for (int b = 0; b < 360; ++b) {
        double top = -2.0;
        for (int c = 0; c < cand.size(); ++c) {
            const double g = std::sqrt(std::max(cand[c].t0, 0.0))
                             * std::cos((cand[c].phase - b) * kDeg);
            if (g > top + 1e-12) { top = g; best[b] = c; }
        }
        const Pick &p = cand[best[b]];
        gain[b] = std::polar(std::sqrt(std::max(p.t0, 0.0)), (p.phase - b) * kDeg);
    }
    QVector<double> hist(360, 0.0);
    for (const double t : targets) hist[bin(t)] += 1.0;
    double top = -1.0;
    int off = 0;
    for (int o = 0; o < 360; ++o) {
        std::complex<double> s = 0.0;
        for (int b = 0; b < 360; ++b) s += hist[b] * gain[(b + o) % 360];
        if (std::norm(s) > top * (1.0 + 1e-12)) { top = std::norm(s); off = o; }
    }
    out.offset = off;
    std::complex<double> sum = 0.0;
    double sq = 0.0;
    out.picks.reserve(targets.size());
    for (const double t : targets) {
        const Pick &p = cand[best[bin(t + off)]];
        const double err = wrap180(p.phase - t - off);
        sum += std::polar(std::sqrt(std::max(p.t0, 0.0)), err * kDeg);
        sq += err * err;
        out.picks.push_back(p);
    }
    const double n = targets.size();
    out.efficiency = std::norm(sum) / (n * n);
    out.rms = std::sqrt(sq / n);
    return out;
}

bool specOk(const MetaDesignSpec &s)
{
    // NaN は比較がすべて偽になるので、正の条件の否定で弾く
    if (!(s.period_nm > 0.0 && s.lambda_nm > 0.0 && s.exitIndex > 0.0)) return false;
    if (!std::isfinite(s.period_nm) || !std::isfinite(s.lambda_nm)
        || !std::isfinite(s.exitIndex) || !std::isfinite(s.incident)
        || !std::isfinite(s.incidentY)) return false;
    switch (s.kind) {
    case MetaPhaseKind::Lens:
        return s.focal_um > 0.0 && std::isfinite(s.focal_um);
    case MetaPhaseKind::Steering:
        // 入射光の向きのままなら曲げるものが無い
        return std::fabs(s.angle_deg) < 90.0
               && std::hypot(s.exitIndex * std::sin(s.angle_deg * kDeg) - s.incident,
                             s.incidentY) > 1e-9;
    case MetaPhaseKind::Vortex:
        return s.charge != 0 && std::abs(s.charge) <= 20;
    }
    return false;
}

} // namespace

double metaTargetPhase_deg(const MetaDesignSpec &s, double x, double y)
{
    const double k = 360.0 * s.exitIndex / s.lambda_nm;   // [deg/nm]
    switch (s.kind) {
    case MetaPhaseKind::Lens: {
        const double f = s.focal_um * 1e3, r2 = x * x + y * y;
        return -k * r2 / (std::sqrt(r2 + f * f) + f);     // = k (f − √(r²+f²)) (桁落ち回避)
    }
    case MetaPhaseKind::Steering:
        return k * std::sin(s.angle_deg * kDeg) * x;
    case MetaPhaseKind::Vortex:
        return s.charge * std::atan2(y, x) / kDeg;
    }
    return 0.0;
}

double metaIncidentPhase_deg(const MetaDesignSpec &s, double x, double y)
{
    return 360.0 / s.lambda_nm * (s.incident * x + s.incidentY * y);
}

MetaDesign designMetasurface(const MetaDesignSpec &s, const MetaPhaseLibrary &lib)
{
    MetaDesign d;
    const double ap = s.aperture_um * 1e3;
    if (!specOk(s) || !(ap >= 2.0 * s.period_nm) || !std::isfinite(ap)) {
        d.error = MetaDesignError::BadSpec;
        return d;
    }
    const double across = ap / s.period_nm;
    if (0.25 * kPi * across * across > kMetaMaxSites) {
        d.error = MetaDesignError::TooMany;
        return d;
    }
    const double kp = 360.0 * s.exitIndex / s.lambda_nm * s.period_nm;
    const double kx = metaIncidentPhase_deg(s, s.period_nm, 0.0);
    const double ky = std::fabs(metaIncidentPhase_deg(s, 0.0, s.period_nm));
    const double ki = std::max(std::fabs(kx), ky);
    if (s.kind == MetaPhaseKind::Lens)
        d.step_deg = kp * (0.5 * ap) / std::hypot(0.5 * ap, s.focal_um * 1e3) + ki;
    else if (s.kind == MetaPhaseKind::Steering)      // 波面と、構造の位相の両方
        d.step_deg = std::max({ kp * std::fabs(std::sin(s.angle_deg * kDeg)),
                                std::fabs(kp * std::sin(s.angle_deg * kDeg) - kx), ky });
    else
        d.step_deg = ki;
    if (d.step_deg >= 180.0) {
        d.error = MetaDesignError::Undersampled;
        return d;
    }
    const QVector<Pick> cand = candidates(lib);
    if (cand.isEmpty()) {
        d.error = MetaDesignError::NoLibrary;
        return d;
    }
    const int n = int(std::floor(across + 1e-9));
    QVector<double> targets;
    for (int j = 0; j < n; ++j) {
        for (int i = 0; i < n; ++i) {
            MetaSite q;
            q.x_nm = (i - 0.5 * (n - 1)) * s.period_nm;
            q.y_nm = (j - 0.5 * (n - 1)) * s.period_nm;
            if (std::hypot(q.x_nm, q.y_nm) > 0.5 * ap) continue;
            q.target_deg = metaTargetPhase_deg(s, q.x_nm, q.y_nm)
                           - metaIncidentPhase_deg(s, q.x_nm, q.y_nm);
            targets.push_back(q.target_deg);
            d.sites.push_back(q);
        }
    }
    const Assignment a = assign(targets, cand);
    for (int i = 0; i < d.sites.size(); ++i) {
        d.sites[i].size_nm = a.picks[i].size;
        d.sites[i].phase_deg = a.picks[i].phase - a.offset;
        d.sites[i].t0 = a.picks[i].t0;
    }
    d.offset_deg = a.offset;
    d.efficiency = a.efficiency;
    d.rmsError_deg = a.rms;
    return d;
}

QString MetaDesign::toCsv() const
{
    QString s = QStringLiteral("x_nm,y_nm,size_nm,target_deg,phase_deg,T0\n");
    for (const MetaSite &q : sites)
        s += QStringLiteral("%1,%2,%3,%4,%5,%6\n")
                 .arg(q.x_nm, 0, 'g', 10).arg(q.y_nm, 0, 'g', 10)
                 .arg(q.size_nm, 0, 'g', 8).arg(q.target_deg, 0, 'f', 3)
                 .arg(q.phase_deg, 0, 'f', 3).arg(q.t0, 0, 'g', 6);
    return s;
}

namespace {

// 最大値の両側で半分に落ちる位置の間隔 (線形補間)。範囲内で落ちなければ 0
double fullWidthHalf(const QVector<QPointF> &c, int at)
{
    if (at < 0) return 0.0;
    const double half = 0.5 * c[at].y();
    auto cross = [&](int dir, double *x) {
        for (int i = at; i + dir >= 0 && i + dir < c.size(); i += dir) {
            const QPointF &a = c[i], &b = c[i + dir];
            if (b.y() > half) continue;
            *x = a.x() + (b.x() - a.x()) * (a.y() - half) / (a.y() - b.y());
            return true;
        }
        return false;
    };
    double lo = 0.0, hi = 0.0;
    return cross(-1, &lo) && cross(1, &hi) ? hi - lo : 0.0;
}

int peakIndex(const QVector<QPointF> &c)
{
    int at = -1;
    for (int i = 0; i < c.size(); ++i)
        if (at < 0 || c[i].y() > c[at].y()) at = i;
    return at;
}

using cplx = std::complex<double>;
struct Src { double x, y; cplx real, ideal; };

// 点の集まりが作る (x, y, z) の強度。
// first = 選んだ寸法、second = 理想 (透過率 1・位相誤差 0)
std::pair<double, double> pointSum(const QVector<Src> &src, double k, double x, double z,
                                   double y = 0.0)
{
    double ur = 0.0, ui = 0.0, vr = 0.0, vi = 0.0;
    for (const Src &q : src) {
        const double dx = q.x - x, dy = q.y - y;
        const double r2 = dx * dx + dy * dy + z * z;
        const double ph = k * std::sqrt(r2), a = z / r2;
        const double c = a * std::cos(ph), s = a * std::sin(ph);
        ur += q.real.real() * c - q.real.imag() * s;
        ui += q.real.real() * s + q.real.imag() * c;
        vr += q.ideal.real() * c - q.ideal.imag() * s;
        vi += q.ideal.real() * s + q.ideal.imag() * c;
    }
    return { ur * ur + ui * ui, vr * vr + vi * vi };
}

// 構造を出た光 (入射光の位相を含む)
Src source(const MetaDesignSpec &s, const MetaSite &q)
{
    const double in = metaIncidentPhase_deg(s, q.x_nm, q.y_nm);
    return { q.x_nm, q.y_nm,
             std::polar(std::sqrt(std::max(q.t0, 0.0)), (q.phase_deg + in) * kDeg),
             std::polar(1.0, (q.target_deg + in) * kDeg) };
}

// y = 0 の面からは ±y の点が同じ距離にあるのでまとめる
QVector<Src> pairedSources(const MetaDesignSpec &s, const MetaDesign &d)
{
    QVector<Src> all;
    all.reserve(d.sites.size());
    QHash<qint64, int> at;
    for (const MetaSite &q : d.sites) {
        const Src e = source(s, q);
        const qint64 pos = std::llround(2.0 * q.x_nm / s.period_nm) * (qint64(1) << 32)
                           + std::llround(2.0 * std::fabs(q.y_nm) / s.period_nm);
        const auto it = at.constFind(pos);
        if (it == at.constEnd()) {
            at.insert(pos, all.size());
            all.push_back(e);
        } else {
            all[it.value()].real += e.real;
            all[it.value()].ideal += e.ideal;
        }
    }
    return all;
}

struct Focus { double x = 0.0, y = 0.0, z = 0.0, peak = 0.0; };

// 光が全体に方向余弦 (sx, sy) だけ傾いて出るレンズの、最も強い位置 (規格化前の強度)。
// 中心を通る光線に沿って探し、続けて横に探す。
Focus tiltedFocus(const MetaDesignSpec &s, const MetaDesign &d, double sx, double sy)
{
    QVector<Src> src;
    if (sy == 0.0) src = pairedSources(s, d);
    else for (const MetaSite &q : d.sites) src.push_back(source(s, q));
    const double k = 2.0 * kPi * s.exitIndex / s.lambda_nm;
    const double a = 0.5 * s.aperture_um * 1e3, z0 = s.focal_um * 1e3;
    const double hyp = std::hypot(a, z0), cosA = std::sqrt(1.0 - sx * sx - sy * sy);
    const double slope = sx / cosA, slopeY = sy / cosA;
    const double depth = s.lambda_nm / (s.exitIndex * (1.0 - z0 / hyp));
    const double spot = s.lambda_nm * hyp / (s.exitIndex * a);
    auto search = [](double lo, double hi, int n, auto &&f) {
        QVector<double> v(n + 1);
        int at = 0;
        for (int i = 0; i <= n; ++i) {
            v[i] = f(lo + (hi - lo) * i / n);
            if (v[i] > v[at]) at = i;
        }
        double off = 0.0;                            // 両隣との放物線で補間
        if (at > 0 && at < n) {
            const double den = v[at - 1] - 2.0 * v[at] + v[at + 1];
            if (den < 0.0) off = 0.5 * (v[at - 1] - v[at + 1]) / den;
        }
        return lo + (hi - lo) * (at + off) / n;
    };
    Focus r;
    r.z = search(std::max(z0 - 1.5 * depth, 0.2 * z0), z0 + 1.5 * depth, 24,
                 [&](double z) { return pointSum(src, k, slope * z, z, slopeY * z).first; });
    r.x = search(slope * r.z - spot, slope * r.z + spot, 12,
                 [&](double x) { return pointSum(src, k, x, r.z, slopeY * r.z).first; });
    if (sy != 0.0)
        r.y = search(slopeY * r.z - spot, slopeY * r.z + spot, 12,
                     [&](double y) { return pointSum(src, k, r.x, r.z, y).first; });
    r.peak = pointSum(src, k, r.x, r.z, r.y).first;
    return r;
}

} // namespace

MetaField metaDesignField(const MetaDesignSpec &s, const MetaDesign &d, bool lateral)
{
    MetaField f;
    if (d.error != MetaDesignError::None || d.sites.isEmpty()) return f;
    const double k = 2.0 * kPi * s.exitIndex / s.lambda_nm;       // [rad/nm]
    const double ap = s.aperture_um * 1e3;
    const double lobe = s.lambda_nm / (s.exitIndex * ap);         // 回折広がり [rad]
    const int n = d.sites.size();
    f.valid = true;

    if (s.kind == MetaPhaseKind::Lens) {
        const double z0 = s.focal_um * 1e3;
        const QVector<Src> all = lateral ? pairedSources(s, d) : QVector<Src>();
        QVector<Src> rings;
        QHash<qint64, int> ringOf;        // 光軸上では r だけで決まるので円環にまとめる
        for (const MetaSite &q : d.sites) {
            const Src e = source(s, q);
            const double r2 = q.x_nm * q.x_nm + q.y_nm * q.y_nm;
            const qint64 key = std::llround(4.0 * r2 / (s.period_nm * s.period_nm));
            const auto it = ringOf.constFind(key);
            if (it == ringOf.constEnd()) {
                ringOf.insert(key, rings.size());
                rings.push_back({ std::sqrt(r2), 0.0, e.real, e.ideal });
            } else {
                rings[it.value()].real += e.real;
                rings[it.value()].ideal += e.ideal;
            }
        }
        const double sinA = 0.5 * ap / std::hypot(0.5 * ap, z0);
        const double spot = s.lambda_nm / (s.exitIndex * sinA);   // λ/NA
        const int m = n > 50000 ? 40 : 60;                        // 片側の点数
        const double norm = pointSum(rings, k, 0.0, z0).second;
        f.unit = norm;
        // 垂直入射の配置は x → −x で対称なので片側だけ計算して折り返す
        if (lateral) {
            f.cut.resize(2 * m + 1);
            f.ideal.resize(2 * m + 1);
        }
        for (int i = 0; lateral && i <= m; ++i) {
            const double x = 3.0 * spot * i / m;
            auto v = pointSum(all, k, -x, z0);
            for (const int g : { -1, 1 }) {
                if (g > 0 && s.oblique()) v = pointSum(all, k, x, z0);
                f.cut[m + g * i] = { g * x * 1e-3, v.first / norm };
                f.ideal[m + g * i] = { g * x * 1e-3, v.second / norm };
            }
        }
        // 焦点深度 (λ/(n(1−cosα)) 程度) の前後。レンズの面までは行かない
        const double cosA = z0 / std::hypot(0.5 * ap, z0);
        const double depth = s.lambda_nm / (s.exitIndex * (1.0 - cosA));
        const double lo = std::max(z0 - 1.5 * depth, 0.2 * z0), hi = z0 + 1.5 * depth;
        for (int i = 0; i <= 2 * m; ++i) {
            const double z = lo + (hi - lo) * i / (2 * m);
            const auto v = pointSum(rings, k, 0.0, z);
            f.axial.push_back({ z * 1e-3, v.first / norm });
            f.axialIdealPeak = std::max(f.axialIdealPeak, v.second / norm);
        }
        f.focus_um = f.axial[peakIndex(f.axial)].x();
    } else {
        // 遠方の xz 面内では y の位相差が無いので、列ごとの和を先に取る
        const int cols = int(std::floor(ap / s.period_nm + 1e-9));
        QVector<cplx> col(cols), colIdeal(cols);
        for (const MetaSite &q : d.sites) {
            const int i = qBound(0, int(std::lround(q.x_nm / s.period_nm + 0.5 * (cols - 1))),
                                 cols - 1);
            const Src e = source(s, q);
            col[i] += e.real;
            colIdeal[i] += e.ideal;
        }
        auto intensity = [&](const QVector<cplx> &c, double sinT) {
            // 列ごとの位相は等差なので Horner 法で足す (全体の位相は強度に効かない)
            const cplx step = std::polar(1.0, -k * sinT * s.period_nm);
            cplx u = 0.0;
            for (int i = cols - 1; i >= 0; --i) u = u * step + c[i];
            return std::norm(u);
        };
        const bool steer = s.kind == MetaPhaseKind::Steering;
        f.angular = true;
        // 周期 p の点列は sinθ が λ/(np) ずれた方向を区別できない。目標は必ずこの
        // 範囲の内側にある (隣との位相差 < 180° と同じ条件)
        const double zone = std::asin(std::min(1.0, 0.5 * s.lambda_nm
                                                        / (s.exitIndex * s.period_nm)));
        const double range = steer ? zone
                                   : std::min((4.0 + 2.0 * std::abs(s.charge)) * lobe, zone);
        const int m = qBound(100, int(std::ceil(range / lobe * 16.0)), 20000);
        double norm = steer ? double(n) * n : 0.0;                // 理想は全点が同位相
        for (int i = -m; i <= m; ++i) {
            const double t = range * i / m, sn = std::sin(t);
            f.cut.push_back({ t / kDeg, intensity(col, sn) });
            f.ideal.push_back({ t / kDeg, intensity(colIdeal, sn) });
            if (!steer) norm = std::max(norm, f.ideal.last().y());
        }
        f.unit = norm;
        for (QPointF &p : f.cut) p.ry() /= norm;
        for (QPointF &p : f.ideal) p.ry() /= norm;
        f.center = f.cut[m].y();
    }
    const int at = peakIndex(f.cut);
    if (at < 0) return f;
    f.peak = f.cut[at].y();
    f.peakPos = f.cut[at].x();
    f.fwhm = fullWidthHalf(f.cut, at);
    f.idealFwhm = fullWidthHalf(f.ideal, peakIndex(f.ideal));
    return f;
}

double rcwaLosslessIndex(const OpticalOpts &o, int layer, double freqHz)
{
    if (layer < 1 || layer > o.rcwaLayerList.size()) return 0.0;
    const RcwaLayer &l = o.rcwaLayerList[layer - 1];
    std::complex<double> eps(l.eps1, l.eps1i);
    const double w = 2.0 * kPi * freqHz;
    bool first = true;
    std::complex<double> poles = 0.0;
    for (const RcwaPole &q : o.rcwaPoles) {
        if (q.layer != layer || q.side != 1) continue;
        eps = q.einf;                  // einf は最後の極の値 (カーネルと同じ)
        first = false;
        if (q.ae_rad_s != 0.0)
            poles += q.ae_rad_s * q.ae_rad_s
                     / std::complex<double>(q.ce_rad_s * q.ce_rad_s - w * w, -q.be_rad_s * w);
    }
    if (!first) eps += poles;
    if (!(eps.real() > 0.0) || !std::isfinite(eps.real())
        || !(std::fabs(eps.imag()) <= 1e-6 * eps.real())) return 0.0;
    return std::sqrt(eps.real());
}

QVector<MetaSpectralPoint> metaDesignSpectrum(const MetaDesignSpec &s, const MetaDesign &d,
                                              const QVector<MetaSpectralLibrary> &libs)
{
    QVector<MetaSpectralPoint> out;
    if (d.sites.isEmpty()) return out;
    for (const MetaSpectralLibrary &e : libs) {
        MetaSpectralPoint r;
        r.lambda_nm = e.freqHz > 0.0 ? 2.99792458e17 / e.freqHz : 0.0;
        // 配置の位相は変わらず波数だけが変わったとみなした焦点・角度を中心に調べる
        MetaDesignSpec q = s;
        q.lambda_nm = r.lambda_nm;
        q.exitIndex = e.exitIndex;
        const double kr = (e.exitIndex / r.lambda_nm) / (s.exitIndex / s.lambda_nm);
        q.focal_um = s.focal_um * kr;
        // 構造の位相の傾きは変わらず、入射光の傾きだけが波長で変わる
        const double same = s.incident * r.lambda_nm / s.lambda_nm;
        const double sameY = s.incidentY * r.lambda_nm / s.lambda_nm;
        const double tilt = (e.incident - same) / e.exitIndex;
        const double tiltY = (e.incidentY - sameY) / e.exitIndex;
        const double sn = std::sin(s.angle_deg * kDeg) / kr + tilt;
        q.angle_deg = std::fabs(sn) < 1.0 ? std::asin(sn) / kDeg : 90.0;
        // レンズと渦光は、全体の傾き tilt を除いた形で調べて後から向きを足す。y 方向の
        // 傾きは偏向でも除く (残りは xz 面内の断面で調べられる)
        q.incident = s.kind == MetaPhaseKind::Steering ? e.incident : same;
        q.incidentY = sameY;
        bool ok = r.lambda_nm > 0.0 && e.exitIndex > 0.0 && specOk(q)
                  && std::hypot(tilt, tiltY) < 0.9;
        // 遠方の計算で区別できる角度の外へ出たら求められない
        if (s.kind == MetaPhaseKind::Steering)
            ok = ok && std::fabs(sn) < 0.5 * q.lambda_nm / (q.exitIndex * q.period_nm)
                 && std::hypot(sn, tiltY) < 1.0;

        // その波長での寸法 → 透過 (候補と同じ補間。信用できない区間は使わない)
        MetaDesign m = d;
        QHash<double, int> seen;
        const QVector<MetaPhasePoint> &pts = e.lib.points;
        QVector<Pick> picks;
        for (int i = 0; ok && i < m.sites.size(); ++i) {
            MetaSite &t = m.sites[i];
            auto it = seen.constFind(t.size_nm);
            if (it == seen.constEnd()) {
                int k = 0;
                while (k < pts.size() && pts[k].size_nm < t.size_nm - 1e-6) ++k;
                Pick p;
                if (k < pts.size() && pts[k].ok && std::fabs(pts[k].size_nm - t.size_nm) <= 1e-6) {
                    p = { t.size_nm, pts[k].phase_deg, pts[k].t0 * pts[k].copol };
                } else if (k > 0 && k < pts.size() && pts[k].ok && pts[k - 1].ok
                           && std::fabs(pts[k].phase_deg - pts[k - 1].phase_deg) <= 120.0) {
                    const MetaPhasePoint &a = pts[k - 1], &b = pts[k];
                    const double w = (t.size_nm - a.size_nm) / (b.size_nm - a.size_nm);
                    p = { t.size_nm, a.phase_deg + w * (b.phase_deg - a.phase_deg),
                          a.t0 * a.copol + w * (b.t0 * b.copol - a.t0 * a.copol) };
                } else {
                    ok = false;
                    break;
                }
                it = seen.insert(t.size_nm, picks.size());
                picks.push_back(p);
            }
            t.phase_deg = picks[it.value()].phase;
            t.t0 = picks[it.value()].t0;
            t.target_deg = metaTargetPhase_deg(q, t.x_nm, t.y_nm)
                           - metaIncidentPhase_deg(q, t.x_nm, t.y_nm);
        }
        if (ok) {
            const MetaField f = metaDesignField(q, m, false);
            r.ok = f.valid;
            if (s.kind == MetaPhaseKind::Lens && std::hypot(tilt, tiltY) > 1e-9) {
                MetaDesignSpec t = q;
                t.incident = e.incident;
                t.incidentY = e.incidentY;
                const Focus g = tiltedFocus(t, m, tilt, std::fabs(tiltY) > 1e-9 ? tiltY : 0.0);
                r.position = g.z * 1e-3;
                r.shift = g.x * 1e-3;
                r.shiftY = g.y * 1e-3;
                r.peak = g.peak / (f.unit * f.axialIdealPeak);
            } else if (s.kind == MetaPhaseKind::Lens) {
                r.position = f.focus_um;
                r.peak = f.axial[peakIndex(f.axial)].y() / f.axialIdealPeak;
            } else {
                r.position = f.peakPos;
                if (std::fabs(tiltY) > 1e-9) r.shiftY = std::asin(tiltY) / kDeg;
                if (s.kind == MetaPhaseKind::Vortex) {
                    r.position = std::fabs(f.peakPos);
                    if (std::fabs(tilt) > 1e-9) {
                        const double u = std::sin(r.position * kDeg);
                        r.shift = std::asin(tilt) / kDeg;
                        r.position = 0.5 * (std::asin(std::min(tilt + u, 1.0))
                                            - std::asin(std::max(tilt - u, -1.0))) / kDeg;
                    }
                }
                r.peak = f.peak;
            }
        }
        out.push_back(r);
    }
    return out;
}

MetaSteeringCell designSteeringCell(const MetaDesignSpec &s, const MetaPhaseLibrary &lib)
{
    MetaSteeringCell c;
    if (s.kind != MetaPhaseKind::Steering || !specOk(s) || s.incidentY != 0.0) {
        c.error = MetaDesignError::BadSpec;
        return c;
    }
    // n sinθ − n_i sinθ_i = ±λ/(N p)
    const double ratio = s.lambda_nm / s.period_nm;
    const double bend = s.exitIndex * std::sin(s.angle_deg * kDeg) - s.incident;
    const int n = int(std::lround(std::min(ratio / std::fabs(bend), 1e6)));
    c.order = bend > 0.0 ? 1 : -1;
    const double sn = n > 0 ? (s.incident + c.order * ratio / n) / s.exitIndex : 1.0;
    // N = 2 では +1 次と −1 次の位相が同じになり、向きを選べない
    if (n < 3 || !(std::fabs(sn) < 1.0)) {
        c.error = MetaDesignError::Undersampled;
        return c;
    }
    if (n > 100) {
        c.error = MetaDesignError::TooMany;
        return c;
    }
    const QVector<Pick> cand = candidates(lib);
    if (cand.isEmpty()) {
        c.error = MetaDesignError::NoLibrary;
        return c;
    }
    c.angle_deg = std::asin(sn) / kDeg;
    QVector<double> targets;
    for (int i = 0; i < n; ++i) targets.push_back(c.order * 360.0 * (i + 0.5) / n);
    const Assignment a = assign(targets, cand);
    for (const Pick &p : a.picks) c.sizes_nm.push_back(p.size);
    c.efficiency = a.efficiency;
    return c;
}

double metaLensEdgeSin(const MetaDesignSpec &s)
{
    const double a = 0.5 * s.aperture_um;
    return a / std::hypot(a, s.focal_um);
}

namespace {

// 垂直入射で構造 n 個の 1 周期。n·unit = 周期 / p (対角は unit = 1/√2)
MetaSteeringCell normalCell(const MetaDesignSpec &s, const MetaPhaseLibrary &lib, int n,
                            bool diagonal)
{
    const double ratio = s.lambda_nm / s.period_nm;
    MetaDesignSpec q = s;                    // 寸法の並びは n だけで決まる
    q.kind = MetaPhaseKind::Steering;
    q.exitIndex = ratio;
    q.angle_deg = std::asin(1.0 / n) / kDeg;
    MetaSteeringCell c = designSteeringCell(q, lib);
    if (c.error != MetaDesignError::None) return c;
    c.azimuth_deg = diagonal ? 45.0 : 0.0;
    c.angle_deg = std::asin(ratio / (s.exitIndex * c.span())) / kDeg;
    return c;
}

} // namespace

QVector<MetaSteeringCell> metaLensCells(const MetaDesignSpec &s, const MetaPhaseLibrary &lib,
                                        int maxCells, int maxExtra, bool diagonal)
{
    QVector<MetaSteeringCell> out;
    if (s.kind != MetaPhaseKind::Lens || !specOk(s) || !(s.aperture_um > 0.0)
        || s.oblique()) return out;
    const int step = diagonal ? 2 : 1;                     // 対角は偶数個
    const double unit = diagonal ? std::sqrt(0.5) : 1.0;
    const double ratio = s.lambda_nm / (s.exitIndex * s.period_nm * unit);   // = N sinθ
    // 縁より急 (N が小さい) な側から。3 未満は向きを選べない
    int first = std::max(diagonal ? 4 : 3,
                         int(std::floor(std::min(ratio / metaLensEdgeSin(s), 1e6) + 1e-9))
                             / step * step);
    while (ratio / first >= 1.0) first += step;
    for (const int n : { first, (int(std::ceil(1.4 * first)) + step - 1) / step * step,
                         2 * first }) {
        if (n > (out.isEmpty() ? maxCells : maxExtra)) break;
        const MetaSteeringCell c = normalCell(s, lib, n, diagonal);
        if (c.error != MetaDesignError::None) break;
        out.push_back(c);
    }
    return out;
}

namespace {

// (sinθ, 透過率) の折れ線。θ = 0 は axis、最も急な点より先は端の値
struct AngleCurve {
    QVector<QPointF> v;
    AngleCurve(double axis, const QVector<QPointF> &samples) : v(samples)
    {
        v.push_back({ 0.0, axis });
        std::sort(v.begin(), v.end(),
                  [](const QPointF &a, const QPointF &b) { return a.x() < b.x(); });
    }
    double at(double x) const
    {
        for (int i = 1; i < v.size(); ++i)
            if (x <= v[i].x())
                return v[i - 1].y() + (v[i].y() - v[i - 1].y()) * (x - v[i - 1].x())
                                          / (v[i].x() - v[i - 1].x());
        return v.last().y();
    }
};

} // namespace

double metaLensEfficiency(const MetaDesignSpec &s, double axis, QVector<QPointF> samples)
{
    const AngleCurve c(axis, samples);
    // 面積の等しい円環ごとの平均
    const int n = 2000;
    double sum = 0.0;
    for (int i = 0; i < n; ++i) {
        const double r = 0.5 * s.aperture_um * std::sqrt((i + 0.5) / n);
        sum += c.at(r / std::hypot(r, s.focal_um));
    }
    return sum / n;
}

QVector<MetaSteeringCell> metaVortexCells(const MetaDesignSpec &s, const MetaPhaseLibrary &lib,
                                          int maxCells, int maxExtra, bool diagonal)
{
    QVector<MetaSteeringCell> out;
    if (s.kind != MetaPhaseKind::Vortex || !specOk(s) || !(s.aperture_um > 0.0)
        || s.oblique()) return out;
    const int step = diagonal ? 2 : 1;                     // 対角は偶数個
    const double unit = diagonal ? std::sqrt(0.5) : 1.0;
    const double ratio = s.lambda_nm / (s.exitIndex * s.period_nm * unit);   // = N sinθ
    int first = diagonal ? 4 : 3;           // 最も急な側。3 未満は向きを選べない
    while (ratio / first >= 1.0 && first <= maxCells) first += step;
    const double edge = kPi * s.aperture_um * 1e3 / (std::abs(s.charge) * s.period_nm * unit);
    if (first > maxCells || edge < first) return out;
    const int last = std::max(first, std::min({ maxExtra / step * step, 100,
                                  (int(std::ceil(std::min(edge, 1e6))) + step - 1) / step * step }));
    int prev = 0;
    for (const int n : { last, int(std::lround(std::sqrt(double(first) * last) / step)) * step,
                         first }) {
        if (n == prev) continue;
        prev = n;
        const MetaSteeringCell c = normalCell(s, lib, n, diagonal);
        if (c.error != MetaDesignError::None) return {};
        out.push_back(c);
    }
    return out;
}

double metaVortexShare(const MetaDesignSpec &s, double n)
{
    const double r = n * std::abs(s.charge) * s.period_nm / (kPi * s.aperture_um * 1e3);
    return std::min(1.0, r * r);
}

double metaVortexEfficiency(const MetaDesignSpec &s, double axis, QVector<QPointF> samples)
{
    const AngleCurve c(axis, samples);
    const double steepest = c.v.last().x();
    const double edge = std::abs(s.charge) * s.lambda_nm
                        / (kPi * s.exitIndex * s.aperture_um * 1e3);
    if (!(edge < steepest)) return 0.0;
    // 半径の 2 乗 u (縁 = 1) について u0〜1 を平均する。sinθ = edge / √u
    const double u0 = (edge / steepest) * (edge / steepest);
    const int n = 2000;
    double sum = 0.0;
    for (int i = 0; i < n; ++i)
        sum += c.at(edge / std::sqrt(u0 + (1.0 - u0) * (i + 0.5) / n));
    return sum / n * (1.0 - u0);
}

double metaAveragedEfficiency(const MetaDesignSpec &s, double axis,
                              const QVector<MetaSteeringCell> &cells, const QVector<double> &t)
{
    if (cells.isEmpty() || cells.size() != t.size()) return 0.0;
    QVector<QPointF> v[2];                                 // 縦横、対角
    for (int i = 0; i < cells.size(); ++i)
        v[cells[i].diagonal()].push_back({ std::fabs(std::sin(cells[i].angle_deg * kDeg)), t[i] });
    const bool vortex = s.kind == MetaPhaseKind::Vortex;
    if (vortex && !v[0].isEmpty() && !v[1].isEmpty()) {
        // 渦光の中心は最も急な角度より内側を透過 0 と数える。その境目を縦横に合わせる
        const AngleCurve c(axis, v[1]);
        const double steepest = AngleCurve(axis, v[0]).v.last().x();
        QVector<QPointF> w = { { steepest, c.at(steepest) } };
        for (const QPointF &q : v[1]) if (q.x() < steepest) w.push_back(q);
        v[1] = w;
    }
    double sum = 0.0;
    int n = 0;
    for (const QVector<QPointF> &q : v)
        if (!q.isEmpty()) {
            sum += (vortex ? metaVortexEfficiency : metaLensEfficiency)(s, axis, q);
            ++n;
        }
    return sum / n;
}

namespace {

// 開口を面積の等しい小片に分け、構造が与える傾き (gx, gy) を渡す
// (out = 出る光が伝搬する)
template <class F> void eachBend(const MetaDesignSpec &s, F f)
{
    const int nr = 1000, na = 120;
    const double a = 0.5 * s.aperture_um * 1e3, focal = s.focal_um * 1e3;
    for (int i = 0; i < nr; ++i) {
        const double r = a * std::sqrt((i + 0.5) / nr);
        const bool lens = s.kind == MetaPhaseKind::Lens;
        const double q = lens ? -s.exitIndex * r / std::hypot(r, focal)
                              : s.charge * s.lambda_nm / (2.0 * kPi * r);
        for (int j = 0; j < na; ++j) {
            const double b = 2.0 * kPi * (j + 0.5) / na;
            const double qx = lens ? q * std::cos(b) : -q * std::sin(b);
            const double qy = lens ? q * std::sin(b) : q * std::cos(b);
            f(qx - s.incident, qy - s.incidentY, std::fabs(q) < s.exitIndex);
        }
    }
}

// 向き 0〜3 = +x, +y, −x, −y。入射面について鏡像の向きは片方へまとめる
int bendAxis(const MetaDesignSpec &s, bool y, double g)
{
    const int d = (y ? 1 : 0) + (g < 0.0 ? 2 : 0);
    return (y ? s.incidentY : s.incident) == 0.0 ? d % 2 : d;
}

// 対角の向き 4〜7 = 45°, 135°, 225°, 315°。鏡像のまとめ方は bendAxis と同じ
int bendDiagonal(const MetaDesignSpec &s, double gx, double gy)
{
    const bool left = gx < 0.0 && s.incident != 0.0, down = gy < 0.0 && s.incidentY != 0.0;
    return 4 + (down ? (left ? 2 : 3) : (left ? 1 : 0));
}

// 向き 0〜7 の方位 [°]
double bendAzimuth(int d) { return d < 4 ? 90.0 * d : 90.0 * (d - 4) + 45.0; }

double cellBend(const MetaDesignSpec &s, const MetaSteeringCell &c)
{
    return s.lambda_nm / (s.period_nm * c.span());
}

} // namespace

bool MetaSteeringCell::diagonal() const
{
    return std::lround(azimuth_deg / 45.0) % 2 != 0;
}

double MetaSteeringCell::span() const
{
    return sizes_nm.size() * (diagonal() ? std::sqrt(0.5) : 1.0);
}

MetaObliqueCheck metaVortexGaps(const MetaDesignSpec &s, const QVector<MetaSteeringCell> &cells)
{
    MetaObliqueCheck out;
    double shortest[2] = {}, longest[2] = {};              // 縦横、対角の周期 / p
    for (const MetaSteeringCell &c : cells) {
        const int d = c.diagonal();
        longest[d] = std::max(longest[d], c.span());
        shortest[d] = shortest[d] > 0.0 ? std::min(shortest[d], c.span()) : c.span();
    }
    // 縦横で解いた最も短い周期より内側は、どの向きも透過 0 と数えている
    out.center = metaVortexShare(s, shortest[0]);
    const int n = longest[1] > 0.0 ? 2 : 1;
    for (int d = 0; d < n; ++d) {
        out.gentle += (1.0 - metaVortexShare(s, longest[d])) / n;
        out.steep += std::max(0.0, metaVortexShare(s, shortest[d]) - out.center) / n;
    }
    return out;
}

QVector<MetaSteeringCell> metaObliqueCells(const MetaDesignSpec &s, const MetaPhaseLibrary &lib,
                                           int maxCells, int maxExtra, int maxDiagonal,
                                           int maxDiagonalExtra)
{
    QVector<MetaSteeringCell> out;
    if (s.kind == MetaPhaseKind::Steering || !specOk(s) || !(s.aperture_um > 0.0)
        || !s.oblique()) return out;
    const double ratio = s.lambda_nm / s.period_nm;            // = N |G|
    // 向きごとの |G| の分布 (重み Gx²/G² または Gy²/G²、対角は sin²2ψ)
    std::vector<std::pair<double, double>> seen[8];
    double sum[8] = {}, all = 0.0;
    eachBend(s, [&](double gx, double gy, bool ok) {
        const double g = std::hypot(gx, gy);
        all += 1.0;
        if (!ok || !(g > 0.0)
            || (s.kind == MetaPhaseKind::Vortex && g > ratio / 3.0 * (1.0 + 1e-9))) return;
        for (const bool y : { false, true }) {
            const double v = y ? gy : gx, w = v * v / (g * g);
            const int d = bendAxis(s, y, v);
            seen[d].push_back({ g, w });
            sum[d] += w;
        }
        if (maxDiagonal > 0) {
            const double w = std::pow(2.0 * gx * gy / (g * g), 2.0);
            const int d = bendDiagonal(s, gx, gy);
            seen[d].push_back({ g, w });
            sum[d] += w;
        }
    });
    MetaDesignSpec q = s;                                      // 寸法の並びは入射角によらない
    q.kind = MetaPhaseKind::Steering;
    q.incident = q.incidentY = 0.0;
    q.exitIndex = ratio;                                       // N ≥ 3 なら必ず向きが決まる
    for (int d = 0; d < 8; ++d) {
        if (!(sum[d] >= 0.02 * all) || sum[d] == 0.0) continue;    // 効かない向きは解かない
        std::sort(seen[d].begin(), seen[d].end());
        auto quantile = [&](double f) {
            double acc = 0.0;
            for (const auto &e : seen[d]) if ((acc += e.second) >= f * sum[d]) return e.first;
            return seen[d].back().first;
        };
        const bool diag = d >= 4;
        // 構造 n 個の 1 周期の長さ = n·unit (対角は 1 個おきに列がずれるので n は偶数)
        const double unit = diag ? std::sqrt(0.5) : 1.0;
        const int step = diag ? 2 : 1, most = diag ? maxDiagonal : maxCells;
        // 進む向き: 入射光の傾きを曲げる向きの座標で見て g を足す
        const double az = bendAzimuth(d) * kDeg;
        const double cx = diag ? std::cos(az) : d == 0 ? 1.0 : d == 2 ? -1.0 : 0.0;
        const double cy = diag ? std::sin(az) : d == 1 ? 1.0 : d == 3 ? -1.0 : 0.0;
        const double along = s.incident * cx + s.incidentY * cy;
        const double side = s.incidentY * cx - s.incident * cy;
        auto bend = [&](int n) { return ratio / (n * unit); };
        auto leaves = [&](int n) {
            return std::hypot(along + bend(n), side) < s.exitIndex * (1.0 - 1e-6);
        };
        auto count = [&](double f) { return std::min(ratio / (quantile(f) * unit), 1e6); };
        int first = std::max(diag ? 4 : 3, int(std::floor(count(0.99) + 1e-9)) / step * step);
        while (first <= most && !leaves(first)) first += step;
        if (first > most) continue;
        const int longest = diag ? maxDiagonalExtra : maxExtra;
        const int last = std::max(first, std::min({ longest / step * step, 100,
                             (int(std::ceil(count(0.01) - 1e-9)) + step - 1) / step * step }));
        int prev = 0;
        for (const int n : { first, int(std::lround(std::sqrt(double(first) * last) / step)) * step,
                             last }) {
            if (n == prev || !leaves(n)) continue;
            prev = n;
            q.angle_deg = std::asin(1.0 / n) / kDeg;
            MetaSteeringCell c = designSteeringCell(q, lib);
            if (c.error != MetaDesignError::None) return {};
            c.azimuth_deg = bendAzimuth(d);
            c.angle_deg = std::asin((along + bend(n)) / s.exitIndex) / kDeg;
            out.push_back(c);
        }
    }
    return out;
}

MetaObliqueCheck metaObliqueEfficiency(const MetaDesignSpec &s, double axis,
                                       const QVector<MetaSteeringCell> &cells,
                                       const QVector<double> &t)
{
    MetaObliqueCheck out;
    if (cells.isEmpty() || cells.size() != t.size()) return out;
    const double ratio = s.lambda_nm / s.period_nm;
    QVector<QPointF> v[8];
    for (int i = 0; i < cells.size(); ++i) {
        const int d = int(std::lround(cells[i].azimuth_deg / 45.0)) % 8;
        v[d % 2 ? 4 + d / 2 : d / 2].push_back({ cellBend(s, cells[i]), t[i] });
    }
    std::vector<AngleCurve> curve;
    double gentlest[8] = {};
    for (int d = 0; d < 8; ++d) {
        curve.emplace_back(axis, v[d]);
        gentlest[d] = curve[d].v.value(1).x();                 // [0] は |G| = 0
    }
    double all = 0.0;
    eachBend(s, [&](double gx, double gy, bool ok) {
        const double g = std::hypot(gx, gy);
        all += 1.0;
        if (!ok || (s.kind == MetaPhaseKind::Vortex && g > ratio / 3.0 * (1.0 + 1e-9))) {
            out.center += 1.0;
            return;
        }
        if (!(g > 0.0)) { out.efficiency += axis; return; }
        const int dx = bendAxis(s, false, gx), dy = bendAxis(s, true, gy);
        const int dd = bendDiagonal(s, gx, gy);
        double wx = gx * gx / (g * g), wy = 1.0 - wx, wd = 0.0;
        if (!v[dd].isEmpty()) {
            // 近い方の軸と対角を cos²(2δ) でつなぐ (δ = 軸からの角度、0〜45°)
            const bool x = wx >= wy;
            const double onAxis = std::pow(wx - wy, 2.0);
            wx = x ? onAxis : 0.0;
            wy = x ? 0.0 : onAxis;
            wd = 1.0 - onAxis;
        } else {
            out.axesOnly += 1.0 - std::pow(wx - wy, 2.0);      // 対角が持つはずだった重み
        }
        // 解いていない向きは、解いてある方で代用する
        if (wd > 0.0) {
            if (v[dx].isEmpty()) { wd += wx; wx = 0.0; }
            if (v[dy].isEmpty()) { wd += wy; wy = 0.0; }
        } else if (v[dx].isEmpty()) { wx = 0.0; wy = v[dy].isEmpty() ? 0.0 : 1.0; }
        else if (v[dy].isEmpty()) { wx = 1.0; wy = 0.0; }
        if (wx + wy + wd == 0.0) {
            int n = 0;
            double m = 0.0;
            for (int d = 0; d < 8; ++d) if (!v[d].isEmpty()) { m += curve[d].at(g); ++n; }
            out.efficiency += m / n;
            return;
        }
        for (const auto &e : { std::make_pair(dx, wx), std::make_pair(dy, wy),
                               std::make_pair(dd, wd) }) {
            if (e.second == 0.0) continue;
            out.efficiency += e.second * curve[e.first].at(g);
            if (g < gentlest[e.first] * (1.0 - 1e-9)) out.gentle += e.second;
            if (g > curve[e.first].v.last().x() * (1.0 + 1e-9)) out.steep += e.second;
        }
    });
    out.efficiency /= all;
    out.gentle /= all;
    out.steep /= all;
    out.center /= all;
    out.axesOnly /= all;
    return out;
}

int rcwaMatrixSize(const OpticalOpts &o)
{
    return 2 * (2 * o.rcwaNx + 1) * (2 * o.rcwaNy + 1);
}

namespace {
// 対角の 1 周期 (長さ n·p/√2、幅 √2·p) で、単位セルの次数 h と同じ細かさになる次数
int diagonalOrder(int h, int n) { return int(std::ceil(h * n * std::sqrt(0.5) - 1e-9)); }
}

int rcwaMetaCellMatrix(const OpticalOpts &o, int n, bool diagonal)
{
    const bool fmm = o.solver == OpticalSolver::FMM;     // FMM は両方向とも fmmHarmonics
    const int nx = fmm ? o.fmmHarmonics : o.rcwaNx, ny = fmm ? o.fmmHarmonics : o.rcwaNy;
    return diagonal ? 2 * (2 * diagonalOrder(nx, n) + 1) * (2 * diagonalOrder(ny, 2) + 1)
                    : 2 * (2 * nx * n + 1) * (2 * ny + 1);
}

int rcwaMetaMaxCells(const OpticalOpts &o, int limit, bool diagonal)
{
    const int step = diagonal ? 2 : 1;
    int n = 0;
    while (n < 1000 && rcwaMetaCellMatrix(o, n + step, diagonal) <= limit) n += step;
    return n;
}

int rcwaMetaMaxHarmonics(int n, int limit)
{
    int k = 0;
    while (k < 1000 && 2.0 * (2.0 * (k + 1) * n + 1) * (2 * (k + 1) + 1) <= limit) ++k;
    return k;
}

int metaParallelRuns(int matrix, int threads, int cores)
{
    const double each = 40.0 + 3.7e-4 * matrix * double(matrix);       // [MB]
    const int byMemory = int(std::min(16.0, 4096.0 / each));
    return std::max(1, std::min({ threads, cores, byMemory }));
}

double metaSweepRemaining(QVector<double> ages, int queued, double each)
{
    if (ages.isEmpty()) return queued * each;
    for (double &a : ages) a = std::max(0.0, each - a);    // 空くまでの時間
    for (int i = 0; i < queued; ++i) *std::min_element(ages.begin(), ages.end()) += each;
    return *std::max_element(ages.begin(), ages.end());
}

double metaCheckRemaining(const QVector<int> &running, const QVector<double> &ages,
                          const QVector<int> &queued, double rate)
{
    auto cost = [rate](int n) { return rate * n * double(n) * n; };
    QVector<double> free;                                  // 各実行が空くまでの時間
    for (int i = 0; i < running.size(); ++i)
        free.push_back(std::max(0.0, cost(running[i]) - ages.value(i)));
    if (free.isEmpty()) free.push_back(0.0);
    for (const int n : queued) *std::min_element(free.begin(), free.end()) += cost(n);
    return *std::max_element(free.begin(), free.end());
}

int applyRcwaMetaSupercell(OpticalOpts &o, int layer, const QVector<double> &sizes, bool diagonal)
{
    if (sizes.isEmpty()) return 1;
    if (diagonal && sizes.size() % 2) return 1;
    if (layer < 2 || layer > o.rcwaLayerList.size() - 1) return 2;
    const int n = sizes.size();
    const double p = o.metaPeriod_nm, h = std::sqrt(0.5);
    const double lx = diagonal ? n * h * p : n * p, ly = diagonal ? 2.0 * h * p : p;
    // i 番目の単位セルにある形状の置き場所
    auto place = [&](RcwaShape q, int i) {
        if (!diagonal) {
            q.cx_nm += i * p;
            return q;
        }
        // 単位セル (i, 0) を −45° 回した座標に写し、周期に折り返す。これで i 番目は
        // i 列目に来て、1 個おきに半周期ずれる
        const double x = q.cx_nm + i * p, y = q.cy_nm;
        const double u = (x + y) * h, w = (y - x) * h;
        q.cx_nm = u - lx * std::floor(u / lx + 1e-12);
        q.cy_nm = w - ly * std::floor(w / ly + 1e-12);
        if (q.rect) {
            q.angle_deg -= 45.0;
            // 軸に平行になった矩形は全幅が周期以下でないと書けない。周期より長い矩形は
            // 折り返すと周期全体を覆うので、周期ちょうどに切っても同じ
            const double a = std::fabs(std::remainder(q.angle_deg, 180.0));
            const bool along = a < 1e-9, across = std::fabs(a - 90.0) < 1e-9;
            if (along || across) {
                q.rx_nm = std::min(q.rx_nm, along ? lx : ly);
                q.ry_nm = std::min(q.ry_nm, along ? ly : lx);
            }
        }
        return q;
    };
    QVector<RcwaShape> shapes;
    for (int i = 0; i < n; ++i) {
        const bool cross = o.metaShape == 2;
        RcwaLatticeCell c;
        if (!rcwaMetaCell(o.metaShape, o.metaPeriod_nm, cross ? o.metaDiameter_nm : sizes[i],
                          cross ? sizes[i] : o.metaCrossL_nm, o.metaCrossW_nm, layer, &c))
            return 1;
        for (const RcwaShape &sh : c.shapes) shapes.push_back(place(sh, i));
    }
    // 他の層の模様は単位セルごとに繰り返す。形状の無い層の縞・矩形 (fill) は
    // 周期に比例して伸びてしまうので、同じ寸法の矩形に置き換える。
    for (int l = 2; l < o.rcwaLayerList.size(); ++l) {
        if (l == layer) continue;
        bool shaped = false;
        for (const RcwaShape &sh : o.rcwaShapes) shaped = shaped || sh.layer == l;
        RcwaLayer &q = o.rcwaLayerList[l - 1];
        const double fy = q.fill_y;
        if (shaped || (q.fill >= 1.0 && fy >= 1.0)) continue;
        if (!(q.fill > 0.0 && fy > 0.0)) {     // 全面 ε2
            q.eps1 = q.eps2;
            q.eps1i = q.eps2i;
            for (const RcwaPole &e : o.rcwaPoles) if (e.layer == l) return 3;
            continue;
        }
        RcwaShape r;
        r.layer = l;
        r.rect = true;
        r.rx_nm = q.fill * o.metaPeriod_nm;
        r.ry_nm = fy * o.metaPeriod_nm;
        r.cx_nm = 0.5 * r.rx_nm;
        r.cy_nm = 0.5 * r.ry_nm;
        o.rcwaShapes.push_back(r);
    }
    // 他の層の形状
    for (const RcwaShape &sh : o.rcwaShapes) {
        if (sh.layer == layer) continue;
        if (diagonal && !sh.rect && sh.ellipse && sh.rx_nm != sh.ry_nm) return 3;
        for (int i = 0; i < n; ++i) shapes.push_back(place(sh, i));
    }
    if (diagonal)                          // 書けない形が残るなら、縦横だけで解いてもらう
        for (const RcwaShape &sh : shapes)
            if (!isValidRcwaShape(sh, o.rcwaLayerList.size(), lx, ly)) return 3;
    // FMM は Nx の代わりに fmmHarmonics を使うので RCWA へそろえる
    const int nx = o.solver == OpticalSolver::FMM ? o.fmmHarmonics : o.rcwaNx;
    if (o.solver == OpticalSolver::FMM) o.rcwaNy = o.fmmHarmonics;
    o.solver = OpticalSolver::RCWA;
    o.rcwaNx = diagonal ? diagonalOrder(nx, n) : nx * n;
    if (diagonal) o.rcwaNy = diagonalOrder(o.rcwaNy, 2);
    o.rcwaPeriodX = lx;
    o.rcwaPeriodY = ly;
    o.rcwa2d = true;
    o.rcwaRaster = std::min(1024, o.rcwaRaster * n);
    o.rcwaShapes = shapes;
    return 0;
}

GdsLibrary metaDesignToGds(const MetaDesign &d, int metaShape, double crossW_nm)
{
    GdsLibrary lib;
    lib.name = QStringLiteral("METASURFACE");
    lib.userUnit = 1e-4;           // 1 µm ユーザー単位 / 0.1 nm データベース単位
    lib.dbUnit_m = 1e-10;          // (1 nm では小さな円の輪郭が崩れる)
    GdsStructure st;
    st.name = QStringLiteral("META");
    const int nv = 32;
    const double a = 2.0 * kPi / nv;
    const double grow = std::sqrt(a / std::sin(a));   // 正多角形の面積を円に合わせる
    for (const MetaSite &q : d.sites) {
        GdsPolygon p;
        p.layer = 1;
        auto add = [&](double dx, double dy) {
            p.x_m.push_back((q.x_nm + dx) * 1e-9);
            p.y_m.push_back((q.y_nm + dy) * 1e-9);
        };
        if (metaShape == 2) {
            const double l = 0.5 * q.size_nm, w = 0.5 * crossW_nm;
            const double v[12][2] = { { l, -w }, { l, w }, { w, w }, { w, l }, { -w, l },
                                      { -w, w }, { -l, w }, { -l, -w }, { -w, -w },
                                      { -w, -l }, { w, -l }, { w, -w } };
            for (const auto &e : v) add(e[0], e[1]);
        } else {
            const double r = 0.5 * q.size_nm * grow;
            for (int k = 0; k < nv; ++k) add(r * std::cos(k * a), r * std::sin(k * a));
        }
        p.x_m.push_back(p.x_m.first());
        p.y_m.push_back(p.y_m.first());
        st.polygons.push_back(p);
    }
    lib.structures = { st };
    return lib;
}

} // namespace ofd
