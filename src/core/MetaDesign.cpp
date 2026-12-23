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
        out.push_back({ a.size_nm, a.phase_deg, a.t0 });
        if (i + 1 >= lib.points.size()) continue;
        const MetaPhasePoint &b = lib.points[i + 1];
        if (!b.ok || std::fabs(b.phase_deg - a.phase_deg) > 120.0) continue;
        const int n = qBound(1, int(std::ceil(b.size_nm - a.size_nm - 1e-9)), 200);
        for (int k = 1; k < n; ++k) {
            const double w = double(k) / n;
            out.push_back({ a.size_nm + w * (b.size_nm - a.size_nm),
                            a.phase_deg + w * (b.phase_deg - a.phase_deg),
                            a.t0 + w * (b.t0 - a.t0) });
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
        || !std::isfinite(s.exitIndex)) return false;
    switch (s.kind) {
    case MetaPhaseKind::Lens:
        return s.focal_um > 0.0 && std::isfinite(s.focal_um);
    case MetaPhaseKind::Steering:
        return std::fabs(s.angle_deg) > 0.0 && std::fabs(s.angle_deg) < 90.0;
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
    if (s.kind == MetaPhaseKind::Lens)
        d.step_deg = kp * (0.5 * ap) / std::hypot(0.5 * ap, s.focal_um * 1e3);
    else if (s.kind == MetaPhaseKind::Steering)
        d.step_deg = kp * std::fabs(std::sin(s.angle_deg * kDeg));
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
            q.target_deg = metaTargetPhase_deg(s, q.x_nm, q.y_nm);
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

} // namespace

MetaField metaDesignField(const MetaDesignSpec &s, const MetaDesign &d)
{
    MetaField f;
    if (d.error != MetaDesignError::None || d.sites.isEmpty()) return f;
    using cplx = std::complex<double>;
    const double k = 2.0 * kPi * s.exitIndex / s.lambda_nm;       // [rad/nm]
    const double ap = s.aperture_um * 1e3;
    const double lobe = s.lambda_nm / (s.exitIndex * ap);         // 回折広がり [rad]
    const int n = d.sites.size();
    f.valid = true;

    if (s.kind == MetaPhaseKind::Lens) {
        const double z0 = s.focal_um * 1e3;
        // 点の集まりが作る (x, z) の強度。
        // first = 選んだ寸法、second = 理想 (透過率 1・位相誤差 0)
        struct Src { double x, y; cplx real, ideal; };
        auto intensity = [&](const QVector<Src> &src, double x, double z) {
            cplx u = 0.0, v = 0.0;
            for (const Src &q : src) {
                const double dx = q.x - x;
                const double r2 = dx * dx + q.y * q.y + z * z;
                const cplx w = std::polar(z / r2, k * std::sqrt(r2));
                u += q.real * w;
                v += q.ideal * w;
            }
            return std::make_pair(std::norm(u), std::norm(v));
        };
        QVector<Src> all, rings;
        all.reserve(n);
        QHash<qint64, int> pairOf;
        QHash<qint64, int> ringOf;        // 光軸上では r だけで決まるので円環にまとめる
        for (const MetaSite &q : d.sites) {
            const Src e{ q.x_nm, q.y_nm,
                         std::polar(std::sqrt(std::max(q.t0, 0.0)), q.phase_deg * kDeg),
                         std::polar(1.0, q.target_deg * kDeg) };
            // 焦点面の断面 (y = 0) からは ±y の点が同じ距離にあるのでまとめる
            const qint64 pos = std::llround(2.0 * q.x_nm / s.period_nm) * (qint64(1) << 32)
                               + std::llround(2.0 * std::fabs(q.y_nm) / s.period_nm);
            const auto pr = pairOf.constFind(pos);
            if (pr == pairOf.constEnd()) {
                pairOf.insert(pos, all.size());
                all.push_back(e);
            } else {
                all[pr.value()].real += e.real;
                all[pr.value()].ideal += e.ideal;
            }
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
        const double norm = intensity(rings, 0.0, z0).second;
        // 配置は x → −x で対称なので片側だけ計算して折り返す
        f.cut.resize(2 * m + 1);
        f.ideal.resize(2 * m + 1);
        for (int i = 0; i <= m; ++i) {
            const double x = 3.0 * spot * i / m;
            const auto v = intensity(all, x, z0);
            for (const int g : { -1, 1 }) {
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
            f.axial.push_back({ z * 1e-3, intensity(rings, 0.0, z).first / norm });
        }
        f.focus_um = f.axial[peakIndex(f.axial)].x();
    } else {
        // 遠方の xz 面内では y の位相差が無いので、列ごとの和を先に取る
        const int cols = int(std::floor(ap / s.period_nm + 1e-9));
        QVector<cplx> col(cols), colIdeal(cols);
        for (const MetaSite &q : d.sites) {
            const int i = qBound(0, int(std::lround(q.x_nm / s.period_nm + 0.5 * (cols - 1))),
                                 cols - 1);
            col[i] += std::polar(std::sqrt(std::max(q.t0, 0.0)), q.phase_deg * kDeg);
            colIdeal[i] += std::polar(1.0, q.target_deg * kDeg);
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
        for (QPointF &p : f.cut) p.ry() /= norm;
        for (QPointF &p : f.ideal) p.ry() /= norm;
        f.center = f.cut[m].y();
    }
    const int at = peakIndex(f.cut);
    f.peak = f.cut[at].y();
    f.peakPos = f.cut[at].x();
    f.fwhm = fullWidthHalf(f.cut, at);
    f.idealFwhm = fullWidthHalf(f.ideal, peakIndex(f.ideal));
    return f;
}

MetaSteeringCell designSteeringCell(const MetaDesignSpec &s, const MetaPhaseLibrary &lib)
{
    MetaSteeringCell c;
    if (s.kind != MetaPhaseKind::Steering || !specOk(s)) {
        c.error = MetaDesignError::BadSpec;
        return c;
    }
    const double ratio = s.lambda_nm / (s.exitIndex * s.period_nm);   // = N sinθ
    const int n = int(std::lround(std::min(ratio / std::fabs(std::sin(s.angle_deg * kDeg)),
                                           1e6)));
    // N = 2 では +1 次と −1 次の位相が同じになり、向きを選べない
    if (n < 3 || ratio / n >= 1.0) {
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
    c.order = s.angle_deg > 0.0 ? 1 : -1;
    c.angle_deg = c.order * std::asin(ratio / n) / kDeg;
    QVector<double> targets;
    for (int i = 0; i < n; ++i) targets.push_back(c.order * 360.0 * (i + 0.5) / n);
    const Assignment a = assign(targets, cand);
    for (const Pick &p : a.picks) c.sizes_nm.push_back(p.size);
    c.efficiency = a.efficiency;
    return c;
}

int applyRcwaMetaSupercell(OpticalOpts &o, int layer, const QVector<double> &sizes)
{
    if (sizes.isEmpty()) return 1;
    if (layer < 2 || layer > o.rcwaLayerList.size() - 1) return 2;
    const int n = sizes.size();
    QVector<RcwaShape> shapes;
    for (int i = 0; i < n; ++i) {
        const bool cross = o.metaShape == 2;
        RcwaLatticeCell c;
        if (!rcwaMetaCell(o.metaShape, o.metaPeriod_nm, cross ? o.metaDiameter_nm : sizes[i],
                          cross ? sizes[i] : o.metaCrossL_nm, o.metaCrossW_nm, layer, &c))
            return 1;
        for (RcwaShape &sh : c.shapes) sh.cx_nm += i * o.metaPeriod_nm;
        shapes += c.shapes;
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
        for (int i = 0; i < n; ++i) {
            RcwaShape q = sh;
            q.cx_nm += i * o.metaPeriod_nm;
            shapes.push_back(q);
        }
    }
    // FMM は Nx の代わりに fmmHarmonics を使うので RCWA へそろえる
    const int nx = o.solver == OpticalSolver::FMM ? o.fmmHarmonics : o.rcwaNx;
    if (o.solver == OpticalSolver::FMM) o.rcwaNy = o.fmmHarmonics;
    o.solver = OpticalSolver::RCWA;
    o.rcwaNx = nx * n;
    o.rcwaPeriodX = n * o.metaPeriod_nm;
    o.rcwaPeriodY = o.metaPeriod_nm;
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
