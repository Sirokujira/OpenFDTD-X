// ThinFilmStack.cpp — 特性行列法 (Abeles 行列) の実装。
//
// 記号は Macleod "Thin-Film Optical Filters" 4th ed. Ch.2 に合わせる。
// 層 j の特性行列 (自由空間アドミッタンス単位):
//
//     M_j = [ cos δ_j          (i/η_j) sin δ_j ]
//           [ i η_j sin δ_j     cos δ_j        ]
//
//     δ_j = 2π d_j q_j / λ,   q_j = Ñ_j cos θ_j = sqrt(Ñ_j² − (n0 sin θ0)²)
//     η_j = q_j            (s 偏波)
//     η_j = Ñ_j² / q_j     (p 偏波)
//
// 全体は [B; C] = (Π_j M_j)·[1; η_sub] で、
//     r = (η0 B − C)/(η0 B + C),  R = |r|²
//     T = 4 η0 Re(η_sub) / |η0 B + C|²
//     A = 1 − R − T
// 無損失なら R + T = 1 が厳密に成り立つ。
//
// q の分岐は Im(q) ≤ 0 (Ñ = n − i k 規約で減衰する向き) を選ぶ。層の行列は
// q → −q に対して不変なので分岐が効くのは基板 (η_sub) だけであり、全反射時に
// Re(η_sub) = 0 → T = 0、|r| = 1 となって正しく振る舞う。
#include "optics/ThinFilmStack.h"

#include "core/Optimizer.h"

#include <algorithm>
#include <cmath>
#include <complex>
#include <limits>
#include <random>

namespace ofd {
namespace optics {
namespace {

using cd = std::complex<double>;

const double kPi = 3.14159265358979323846;
// 光速 [nm/ps] (群遅延の単位換算に使う)
const double kC_nm_per_ps = 299792.458;

// q = Ñ cosθ。分岐は Im(q) ≤ 0、Im(q) = 0 のときは Re(q) ≥ 0。
cd qOf(const cd &N, double s0)
{
    cd q = std::sqrt(N * N - cd(s0 * s0, 0.0));
    if (q.imag() > 0.0)                          q = -q;
    else if (q.imag() == 0.0 && q.real() < 0.0)  q = -q;
    return q;
}

cd etaOf(const cd &N, const cd &q, Pol pol)
{
    return (pol == Pol::S) ? q : (N * N) / q;
}

bool finiteAngle(double aoi_deg)
{
    return aoi_deg >= 0.0 && aoi_deg < 90.0;
}

// 位相差を (−π, π] へ折り畳む (群遅延の中心差分で使う)
double wrapPi(double x)
{
    while (x >  kPi) x -= 2.0 * kPi;
    while (x <= -kPi) x += 2.0 * kPi;
    return x;
}

double quantityOf(const FilmResponse &s, const FilmResponse &p,
                  Quantity q, PolMode pol)
{
    const double vs = (q == Quantity::R) ? s.R : s.T;
    const double vp = (q == Quantity::R) ? p.R : p.T;
    switch (pol) {
    case PolMode::S: return vs;
    case PolMode::P: return vp;
    default:         return 0.5 * (vs + vp);
    }
}

// ── ターゲット帯域を λ グリッドへ展開したもの ──────────────────────────────
// メリット関数・感度・モンテカルロで共用する。層構成は λ ごとに 1 度だけ
// 取得し、以降 (膜厚摂動) は再取得しない。
struct Grid {
    std::vector<double>      lambda;
    std::vector<StackSample> sample;
    std::vector<int>         band;      // targets の index
    int  skipped = 0;
    int  nLayers = -1;                  // 全点で共通の層数 (不一致なら −1)
    bool ok = false;
};

Grid buildGrid(const StackAtLambda &stack,
               const std::vector<TargetBand> &targets)
{
    Grid g;
    if (!stack || targets.empty()) return g;
    for (size_t b = 0; b < targets.size(); ++b) {
        const TargetBand &t = targets[b];
        if (!(t.tol > 0.0) || !(t.weight > 0.0)) return g;
        if (!(t.lam0_nm > 0.0) || !(t.lam1_nm > 0.0)) return g;
        const int ns = std::max(1, t.samples);
        const double lo = std::min(t.lam0_nm, t.lam1_nm);
        const double hi = std::max(t.lam0_nm, t.lam1_nm);
        for (int i = 0; i < ns; ++i) {
            const double lam = (ns == 1) ? 0.5 * (lo + hi)
                                         : lo + (hi - lo) * i / (ns - 1);
            StackSample s;
            if (!stack(lam, s)) { ++g.skipped; continue; }
            if (g.nLayers < 0) g.nLayers = int(s.layers.size());
            else if (g.nLayers != int(s.layers.size())) { g.nLayers = -1; return g; }
            g.lambda.push_back(lam);
            g.sample.push_back(s);
            g.band.push_back(int(b));
        }
    }
    g.ok = !g.lambda.empty();
    return g;
}

// グリッド 1 点の対象量。膜厚は 2 通りに差し替えられる:
//   scale ≠ 空 … 公称膜厚に相対摂動を掛ける (製造誤差モンテカルロ)
//   absD  ≠ 0  … 絶対膜厚で置き換える     (膜厚最適化)
// 両方省略なら公称膜厚。
double gridQuantity(const Grid &g, size_t i, const std::vector<TargetBand> &t,
                    double aoi_deg, const std::vector<double> &scale,
                    const std::vector<double> *absD = nullptr,
                    const std::vector<double> *nScale = nullptr)
{
    StackSample s = g.sample[i];
    if (nScale && nScale->size() == s.layers.size())
        for (size_t j = 0; j < s.layers.size(); ++j)
            s.layers[j].n *= (*nScale)[j];
    if (absD && absD->size() == s.layers.size())
        for (size_t j = 0; j < s.layers.size(); ++j)
            s.layers[j].d_nm = (*absD)[j];
    if (!scale.empty() && scale.size() == s.layers.size())
        for (size_t j = 0; j < s.layers.size(); ++j)
            s.layers[j].d_nm *= scale[j];
    const TargetBand &tb = t[g.band[i]];
    const FilmResponse rs = filmResponse(s.n0, s.layers, s.nsub, s.ksub,
                                         g.lambda[i], aoi_deg, Pol::S);
    const FilmResponse rp = filmResponse(s.n0, s.layers, s.nsub, s.ksub,
                                         g.lambda[i], aoi_deg, Pol::P);
    if (!rs.valid || !rp.valid) return std::numeric_limits<double>::quiet_NaN();
    return quantityOf(rs, rp, tb.q, tb.pol);
}

// 出典 [3] のメリット関数
double meritOf(const Grid &g, const std::vector<TargetBand> &t, double aoi_deg,
               const std::vector<double> &scale, bool *allInTol,
               const std::vector<double> *absD = nullptr,
               const std::vector<double> *nScale = nullptr)
{
    double num = 0.0, den = 0.0;
    bool inTol = true;
    for (size_t i = 0; i < g.lambda.size(); ++i) {
        const TargetBand &tb = t[g.band[i]];
        const double q = gridQuantity(g, i, t, aoi_deg, scale, absD, nScale);
        if (!(q == q)) { if (allInTol) *allInTol = false;
                         return std::numeric_limits<double>::quiet_NaN(); }
        const double e = (q - tb.goal) / tb.tol;
        num += tb.weight * e * e;
        den += tb.weight;
        if (std::fabs(q - tb.goal) > tb.tol) inTol = false;
    }
    if (allInTol) *allInTol = inTol;
    return (den > 0.0) ? std::sqrt(num / den) : std::numeric_limits<double>::quiet_NaN();
}

// std::normal_distribution は処理系で分布アルゴリズムが異なり再現しないため、
// Box-Muller を自前で書く (mt19937 は規格で定義済みなので結果が一意)。
struct Gauss {
    std::mt19937 rng;
    bool   has = false;
    double spare = 0.0;
    explicit Gauss(unsigned seed) : rng(seed) {}
    double u01()
    {
        // (0,1) 開区間。log(0) を避ける
        return (rng() + 0.5) / 4294967296.0;
    }
    double operator()()
    {
        if (has) { has = false; return spare; }
        const double u1 = u01(), u2 = u01();
        const double r = std::sqrt(-2.0 * std::log(u1));
        const double th = 2.0 * kPi * u2;
        spare = r * std::sin(th);
        has = true;
        return r * std::cos(th);
    }
};

} // namespace

// ── 単一波長・単一偏波の応答 ────────────────────────────────────────────────
FilmResponse filmResponse(double n0, const std::vector<FilmLayer> &layers,
                          double nsub, double ksub, double lambda_nm,
                          double aoi_deg, Pol pol)
{
    FilmResponse out;
    if (!(lambda_nm > 0.0) || !(n0 > 0.0) || !(nsub > 0.0) || ksub < 0.0)
        return out;
    if (!finiteAngle(aoi_deg)) return out;

    const double th = aoi_deg * kPi / 180.0;
    const double c0 = std::cos(th);
    const double s0 = n0 * std::sin(th);
    if (!(c0 > 0.0)) return out;

    const double eta0 = (pol == Pol::S) ? (n0 * c0) : (n0 / c0);

    const cd Ns(nsub, -ksub);
    const cd qs = qOf(Ns, s0);
    if (std::abs(qs) < 1e-300) return out;          // 基板内で臨界角ちょうど
    const cd etas = etaOf(Ns, qs, pol);

    // 全反射 (無損失基板 + 臨界角超): 基板側の波はエバネッセントで正味の
    // 電力輸送が無く、T は厳密に 0。T = 4·η0·Re(ηs)/|den|² は Re(ηs) が
    // 厳密に 0 になることを前提にしているが、複素平方根・複素除算の実装差で
    // 微小な非零が残る処理系がある (Apple clang / arm64 で実測: macOS だけ
    // T が 0 にならず CI が落ちた)。丸め残差に頼らず入力から判定する。
    const bool tir = (ksub == 0.0) && (s0 > nsub);

    cd B(1.0, 0.0), C = etas;
    for (int j = int(layers.size()) - 1; j >= 0; --j) {
        const FilmLayer &L = layers[j];
        if (!(L.n > 0.0) || L.k < 0.0 || L.d_nm < 0.0) return out;
        const cd Nj(L.n, -L.k);
        const cd qj = qOf(Nj, s0);
        if (std::abs(qj) < 1e-300) return out;
        const cd etaj = etaOf(Nj, qj, pol);
        const cd delta = (2.0 * kPi * L.d_nm / lambda_nm) * qj;
        cd cosd, sind;
        if (delta.imag() == 0.0) {                  // 無損失層の高速経路
            cosd = cd(std::cos(delta.real()), 0.0);
            sind = cd(std::sin(delta.real()), 0.0);
        } else {
            cosd = std::cos(delta);
            sind = std::sin(delta);
        }
        const cd nb = cosd * B + (cd(0.0, 1.0) * sind / etaj) * C;
        const cd nc = (cd(0.0, 1.0) * etaj * sind) * B + cosd * C;
        B = nb;
        C = nc;
    }

    const cd den = eta0 * B + C;
    const double d2 = std::norm(den);
    if (!(d2 > 0.0)) return out;
    const cd r = (eta0 * B - C) / den;

    out.R = std::norm(r);
    out.T = tir ? 0.0 : (4.0 * eta0 * etas.real() / d2);
    if (out.T < 0.0) out.T = 0.0;                   // 残る丸め誤差の保険
    out.A = 1.0 - out.R - out.T;
    if (out.A < 0.0) out.A = 0.0;                   // 無損失系の丸め誤差
    out.phase_rad = std::arg(r);
    out.valid = true;
    return out;
}

// ── スペクトル ──────────────────────────────────────────────────────────────
std::vector<SpectrumPoint> spectrum(const StackAtLambda &stack,
                                    double lamMin_nm, double lamMax_nm,
                                    int points, double aoi_deg,
                                    bool withGroupDelay)
{
    std::vector<SpectrumPoint> out;
    if (!stack || !(lamMin_nm > 0.0) || !(lamMax_nm > 0.0)) return out;
    if (!finiteAngle(aoi_deg)) return out;
    const double lo = std::min(lamMin_nm, lamMax_nm);
    const double hi = std::max(lamMin_nm, lamMax_nm);
    const int n = std::max(1, points);

    auto evalAt = [&](double lam, FilmResponse &rs, FilmResponse &rp) {
        StackSample s;
        if (!stack(lam, s)) return false;
        rs = filmResponse(s.n0, s.layers, s.nsub, s.ksub, lam, aoi_deg, Pol::S);
        rp = filmResponse(s.n0, s.layers, s.nsub, s.ksub, lam, aoi_deg, Pol::P);
        return rs.valid && rp.valid;
    };

    out.reserve(size_t(n));
    for (int i = 0; i < n; ++i) {
        const double lam = (n == 1) ? 0.5 * (lo + hi)
                                    : lo + (hi - lo) * i / (n - 1);
        FilmResponse rs, rp;
        if (!evalAt(lam, rs, rp)) continue;
        SpectrumPoint p;
        p.lambda_nm = lam;
        p.Rs = rs.R; p.Ts = rs.T; p.As = rs.A;
        p.Rp = rp.R; p.Tp = rp.T; p.Ap = rp.A;
        if (withGroupDelay) {
            // τ_g = (λ²/2πc)·dφ/dλ を中心差分で。位相差は (−π,π] へ折り畳む
            // ので、h が大きすぎると折り返しで誤る。h = λ×1e-4 (最低 0.01nm)。
            const double h = std::max(0.01, lam * 1e-4);
            FilmResponse as, ap, bs, bp;
            if (evalAt(lam - h, as, ap) && evalAt(lam + h, bs, bp)) {
                const double k = lam * lam / (2.0 * kPi * kC_nm_per_ps);
                p.gds_ps = k * wrapPi(bs.phase_rad - as.phase_rad) / (2.0 * h);
                p.gdp_ps = k * wrapPi(bp.phase_rad - ap.phase_rad) / (2.0 * h);
                p.gdValid = true;
            }
        }
        out.push_back(p);
    }
    return out;
}

// ── 入射角掃引 ──────────────────────────────────────────────────────────────
std::vector<AnglePoint> angleSweep(const StackAtLambda &stack, double lambda_nm,
                                   double aoiMin_deg, double aoiMax_deg,
                                   int points)
{
    std::vector<AnglePoint> out;
    if (!stack || !(lambda_nm > 0.0)) return out;
    StackSample s;
    if (!stack(lambda_nm, s)) return out;
    const int n = std::max(1, points);
    const double lo = std::min(aoiMin_deg, aoiMax_deg);
    const double hi = std::max(aoiMin_deg, aoiMax_deg);
    out.reserve(size_t(n));
    for (int i = 0; i < n; ++i) {
        const double a = (n == 1) ? 0.5 * (lo + hi) : lo + (hi - lo) * i / (n - 1);
        if (!finiteAngle(a)) continue;
        const FilmResponse rs = filmResponse(s.n0, s.layers, s.nsub, s.ksub,
                                             lambda_nm, a, Pol::S);
        const FilmResponse rp = filmResponse(s.n0, s.layers, s.nsub, s.ksub,
                                             lambda_nm, a, Pol::P);
        if (!rs.valid || !rp.valid) continue;
        AnglePoint p;
        p.aoi_deg = a;
        p.Rs = rs.R; p.Ts = rs.T; p.As = rs.A;
        p.Rp = rp.R; p.Tp = rp.T; p.Ap = rp.A;
        out.push_back(p);
    }
    return out;
}

// ── 層内の電界分布 (s 偏波) ──────────────────────────────────────────────────
FieldProfile fieldProfileS(double n0, const std::vector<FilmLayer> &layers,
                           double nsub, double ksub, double lambda_nm,
                           double aoi_deg, int pointsPerWave,
                           double front_nm, double back_nm)
{
    FieldProfile out;
    const FilmResponse fr = filmResponse(n0, layers, nsub, ksub, lambda_nm,
                                         aoi_deg, Pol::S);
    if (!fr.valid) return out;
    if (front_nm < 0.0 || back_nm < 0.0) return out;
    const int ppw = std::max(4, pointsPerWave);

    const double th = aoi_deg * kPi / 180.0;
    const double c0 = std::cos(th);
    const double s0 = n0 * std::sin(th);
    const double eta0 = n0 * c0;                  // s 偏波
    const cd Ns(nsub, -ksub);
    const cd qs = qOf(Ns, s0);
    const size_t N = layers.size();

    // 各界面の (E, H)。基板側の界面で E = 1, H = ηs と置き、filmResponse と
    // 同じ漸化式で表面へ戻る。back[j] は層 j の基板側の面の値。
    std::vector<cd> eB(N + 1), hB(N + 1);
    std::vector<cd> qL(N), etaL(N);
    cd E(1.0, 0.0), H = qs;
    eB[N] = E; hB[N] = H;
    for (int j = int(N) - 1; j >= 0; --j) {
        const FilmLayer &L = layers[j];
        qL[j] = qOf(cd(L.n, -L.k), s0);
        etaL[j] = qL[j];
        const cd delta = (2.0 * kPi * L.d_nm / lambda_nm) * qL[j];
        const cd cs = std::cos(delta), sn = std::sin(delta);
        const cd nE = cs * E + (cd(0.0, 1.0) * sn / etaL[j]) * H;
        const cd nH = (cd(0.0, 1.0) * etaL[j] * sn) * E + cs * H;
        E = nE; H = nH;
        eB[j] = E; hB[j] = H;                    // eB[j] = 層 j の入射側の面
    }
    // eB[j] は層 j の入射側、eB[j+1] は層 j の基板側
    const cd ePlus = (eta0 * eB[0] + hB[0]) / (2.0 * eta0);
    const double inc2 = std::norm(ePlus);
    if (!(inc2 > 0.0)) return out;

    // 均質な媒質の中で、基板側の面 (E_b, H_b) から入射側へ u 戻った位置の E
    auto back2front = [&](const cd &Eb, const cd &Hb, const cd &q,
                          const cd &eta, double u) {
        const cd delta = (2.0 * kPi * u / lambda_nm) * q;
        return std::cos(delta) * Eb + (cd(0.0, 1.0) * std::sin(delta) / eta) * Hb;
    };
    auto push = [&](double z, int region, const cd &e) {
        FieldPoint p;
        p.z_nm = z;
        p.region = region;
        p.e2 = std::norm(e) / inc2;
        out.pts.push_back(p);
    };

    // 入射媒質 (z = −front … 0)。表面の (E, H) から前へ戻る
    if (front_nm > 0.0) {
        const int n = std::max(16, int(std::ceil(n0 * c0 * front_nm / lambda_nm * ppw)));
        for (int i = 0; i <= n; ++i) {
            const double u = front_nm * double(n - i) / n;
            push(-u, -1, back2front(eB[0], hB[0], cd(eta0, 0.0), cd(eta0, 0.0), u));
        }
    }
    // 層
    double z0 = 0.0;
    out.boundary_nm.push_back(0.0);
    out.layerA.assign(N, 0.0);
    for (size_t j = 0; j < N; ++j) {
        const double d = layers[j].d_nm;
        int n = std::max(16, int(std::ceil(std::abs(qL[j]) * d / lambda_nm * ppw)));
        if (n % 2) ++n;                          // Simpson 則は偶数区間
        std::vector<double> e2(n + 1);
        for (int i = 0; i <= n; ++i) {
            const double t = d * double(i) / n;  // 層の入射側から測った深さ
            const cd e = back2front(eB[j + 1], hB[j + 1], qL[j], etaL[j], d - t);
            push(z0 + t, int(j), e);
            e2[i] = out.pts.back().e2;
        }
        if (layers[j].k > 0.0 && d > 0.0) {
            double sum = e2[0] + e2[n];
            for (int i = 1; i < n; ++i) sum += (i % 2 ? 4.0 : 2.0) * e2[i];
            const double integral = sum * (d / n) / 3.0;
            out.layerA[j] = (2.0 * kPi / lambda_nm) * 2.0 * layers[j].n
                            * layers[j].k * integral / eta0;
        }
        z0 += d;
        out.boundary_nm.push_back(z0);
    }
    // 基板 (透過波のみ)。E(w) = E_s·exp(−i·2π·q_s·w/λ)
    if (back_nm > 0.0) {
        const int n = std::max(16, int(std::ceil(std::abs(qs) * back_nm / lambda_nm * ppw)));
        for (int i = 0; i <= n; ++i) {
            const double w = back_nm * double(i) / n;
            const cd e = eB[N] * std::exp(cd(0.0, -2.0 * kPi * w / lambda_nm) * qs);
            push(z0 + w, int(N), e);
        }
    }
    out.R = fr.R;
    out.T = fr.T;
    out.A = fr.A;
    out.valid = true;
    return out;
}

// ── メリット関数 ────────────────────────────────────────────────────────────
MeritResult merit(const StackAtLambda &stack,
                  const std::vector<TargetBand> &targets, double aoi_deg)
{
    MeritResult out;
    if (!finiteAngle(aoi_deg)) return out;
    const Grid g = buildGrid(stack, targets);
    out.skipped = g.skipped;
    if (!g.ok) return out;
    const double m = meritOf(g, targets, aoi_deg, std::vector<double>(), nullptr);
    if (!(m == m)) return out;
    out.merit = m;
    out.used  = int(g.lambda.size());
    out.valid = true;
    return out;
}

// ── 膜厚感度 ────────────────────────────────────────────────────────────────
SensitivityResult thicknessSensitivity(const StackAtLambda &stack,
                                       const std::vector<TargetBand> &targets,
                                       double aoi_deg, double delta_nm)
{
    SensitivityResult out;
    if (!finiteAngle(aoi_deg) || !(delta_nm > 0.0)) return out;
    const Grid g = buildGrid(stack, targets);
    if (!g.ok || g.nLayers <= 0) return out;

    const size_t np = g.lambda.size();
    std::vector<double> base(np);
    for (size_t i = 0; i < np; ++i) {
        base[i] = gridQuantity(g, i, targets, aoi_deg, std::vector<double>());
        if (!(base[i] == base[i])) return out;
    }

    out.dQ_pctPerNm.assign(size_t(g.nLayers), 0.0);
    for (int j = 0; j < g.nLayers; ++j) {
        double acc = 0.0;
        int cnt = 0;
        for (size_t i = 0; i < np; ++i) {
            StackSample s = g.sample[i];
            const double d0 = s.layers[size_t(j)].d_nm;
            const TargetBand &tb = targets[g.band[i]];
            auto evalAtD = [&](double d, double &q) {
                s.layers[size_t(j)].d_nm = d;
                const FilmResponse rs = filmResponse(s.n0, s.layers, s.nsub,
                                                     s.ksub, g.lambda[i],
                                                     aoi_deg, Pol::S);
                const FilmResponse rp = filmResponse(s.n0, s.layers, s.nsub,
                                                     s.ksub, g.lambda[i],
                                                     aoi_deg, Pol::P);
                if (!rs.valid || !rp.valid) return false;
                q = quantityOf(rs, rp, tb.q, tb.pol);
                return true;
            };
            double qm = 0.0, qp = 0.0;
            const double dm = std::max(0.0, d0 - delta_nm);
            const double dp = d0 + delta_nm;
            if (!evalAtD(dm, qm) || !evalAtD(dp, qp)) { out.dQ_pctPerNm.clear();
                                                        return out; }
            const double span = dp - dm;
            if (span > 0.0) { acc += std::fabs(qp - qm) / span * 100.0; ++cnt; }
        }
        out.dQ_pctPerNm[size_t(j)] = (cnt > 0) ? acc / cnt : 0.0;
    }

    int worst = 0;
    for (size_t j = 1; j < out.dQ_pctPerNm.size(); ++j)
        if (out.dQ_pctPerNm[j] > out.dQ_pctPerNm[size_t(worst)]) worst = int(j);
    out.worst = out.dQ_pctPerNm.empty() ? -1 : worst;
    out.valid = !out.dQ_pctPerNm.empty();
    return out;
}

// ── 膜厚最適化 (Nelder–Mead) ────────────────────────────────────────────────
OptimizeResult optimizeThickness(const StackAtLambda &stack,
                                 const std::vector<TargetBand> &targets,
                                 double aoi_deg,
                                 const std::vector<double> &d0_nm,
                                 const OptimizeOptions &opt)
{
    OptimizeResult out;
    if (!finiteAngle(aoi_deg) || d0_nm.empty()) return out;
    if (!(opt.minThick_nm >= 0.0) || !(opt.maxThick_nm > opt.minThick_nm))
        return out;
    const Grid g = buildGrid(stack, targets);
    if (!g.ok || g.nLayers <= 0 || size_t(g.nLayers) != d0_nm.size()) return out;

    const size_t n = d0_nm.size();
    auto clampD = [&](std::vector<double> &d) {
        for (double &v : d) {
            if (!(v == v)) v = opt.minThick_nm;                  // NaN 対策
            v = std::min(std::max(v, opt.minThick_nm), opt.maxThick_nm);
        }
    };
    auto f = [&](std::vector<double> d) {
        clampD(d);
        const double m = meritOf(g, targets, aoi_deg, std::vector<double>(),
                                 nullptr, &d);
        // 評価不能な点はシンプレックスから自然に排除されるよう大きな値にする
        return (m == m) ? m : std::numeric_limits<double>::max();
    };

    std::vector<double> start = d0_nm;
    clampD(start);
    const double f0 = f(start);
    if (!(f0 < std::numeric_limits<double>::max())) return out;

    // ── GA (大域探索) ────────────────────────────────────────────────────
    // 探索そのものは core/Optimizer の実数値 GA に任せる。ここは変数の箱を
    // 作って ask / tell を回すだけ (探索アルゴリズムを二重に持たない)。
    if (opt.method == OptimizeMethod::Genetic) {
        if (opt.population < 2 || opt.generations < 1) return out;
        const double range = (opt.gaRange > 0.0) ? opt.gaRange : 0.5;
        std::vector<ofd::optim::Variable> vars(n);
        for (size_t j = 0; j < n; ++j) {
            vars[j].lo = std::max(opt.minThick_nm, start[j] * (1.0 - range));
            vars[j].hi = std::min(opt.maxThick_nm, start[j] * (1.0 + range));
            if (!(vars[j].hi > vars[j].lo)) {   // 箱が潰れる層は動かさない
                vars[j].lo = start[j];
                vars[j].hi = std::nextafter(start[j],
                                            std::numeric_limits<double>::max());
            }
            // 1 個体目を初期膜厚にする。エリート保存と合わせて、
            // **結果が初期値より悪くなることが原理的に起こらない**
            vars[j].init = start[j];
            vars[j].hasInit = true;
        }
        ofd::optim::Options oo;
        oo.method = ofd::optim::Method::Genetic;
        oo.population = opt.population;
        oo.generations = opt.generations;
        oo.maximize = false;
        oo.seed = opt.seed;
        ofd::optim::Optimizer ga(vars, oo);
        if (!ga.valid()) return out;
        while (!ga.done()) {
            const std::vector<std::vector<double>> &pts = ga.ask();
            std::vector<double> vals(pts.size(), 0.0);
            for (size_t i = 0; i < pts.size(); ++i) {
                const double m = f(pts[i]);
                // 評価不能は NaN で返す (Optimizer が「最悪」として扱う)。
                // 大きな有限値で埋めると、それが良い点として残りうる
                vals[i] = (m < std::numeric_limits<double>::max())
                              ? m : std::numeric_limits<double>::quiet_NaN();
            }
            ga.tell(vals);
        }
        if (!ga.hasBest()) return out;
        out.valid = true;
        out.d_nm = ga.best();
        clampD(out.d_nm);
        out.meritStart = f0;
        out.meritEnd = f(out.d_nm);
        out.iterations = ga.generation();
        out.converged = false;      // GA は収束判定を持たない
        return out;
    }

    // 初期シンプレックス: 各軸を initStep の相対量 (下限に張り付く層は
    // 絶対量) だけずらした n+1 頂点。乱数を使わないので再現する。
    std::vector<std::vector<double>> simplex(n + 1, start);
    std::vector<double> fv(n + 1, 0.0);
    const double step = (opt.initStep > 0.0) ? opt.initStep : 0.10;
    for (size_t j = 0; j < n; ++j) {
        double h = std::fabs(start[j]) * step;
        if (!(h > 0.0)) h = std::max(1.0, step * opt.minThick_nm);
        // 上限に張り付いている軸は内側へずらす
        if (start[j] + h > opt.maxThick_nm) h = -h;
        simplex[j + 1][j] = start[j] + h;
    }
    for (size_t i = 0; i <= n; ++i) fv[i] = f(simplex[i]);

    const double kRefl = 1.0, kExp = 2.0, kCon = 0.5, kShrink = 0.5;
    int iter = 0;
    for (; iter < opt.maxIter; ++iter) {
        // 並べ替え (best = 0)
        for (size_t i = 1; i <= n; ++i)
            for (size_t k = i; k > 0 && fv[k] < fv[k - 1]; --k) {
                std::swap(fv[k], fv[k - 1]);
                simplex[k].swap(simplex[k - 1]);
            }
        if (fv[n] - fv[0] <= opt.tolMerit) { out.converged = true; break; }

        // 最悪点を除く重心
        std::vector<double> cen(n, 0.0);
        for (size_t i = 0; i < n; ++i)
            for (size_t j = 0; j < n; ++j) cen[j] += simplex[i][j] / double(n);

        auto along = [&](double t) {
            std::vector<double> p(n);
            for (size_t j = 0; j < n; ++j)
                p[j] = cen[j] + t * (cen[j] - simplex[n][j]);
            return p;
        };

        std::vector<double> xr = along(kRefl);
        const double fr = f(xr);
        if (fr < fv[0]) {                              // 拡大
            std::vector<double> xe = along(kExp);
            const double fe = f(xe);
            if (fe < fr) { simplex[n].swap(xe); fv[n] = fe; }
            else         { simplex[n].swap(xr); fv[n] = fr; }
        } else if (fr < fv[n - 1]) {                   // 反射を採用
            simplex[n].swap(xr); fv[n] = fr;
        } else {                                       // 縮小
            std::vector<double> xc = along(fr < fv[n] ? kCon : -kCon);
            const double fc = f(xc);
            if (fc < std::min(fr, fv[n])) { simplex[n].swap(xc); fv[n] = fc; }
            else {                                     // 全体収縮
                for (size_t i = 1; i <= n; ++i) {
                    for (size_t j = 0; j < n; ++j)
                        simplex[i][j] = simplex[0][j]
                                      + kShrink * (simplex[i][j] - simplex[0][j]);
                    fv[i] = f(simplex[i]);
                }
            }
        }
    }

    size_t best = 0;
    for (size_t i = 1; i <= n; ++i) if (fv[i] < fv[best]) best = i;
    if (!(fv[best] < std::numeric_limits<double>::max())) return out;

    out.d_nm = simplex[best];
    clampD(out.d_nm);
    out.meritStart = f0;
    out.meritEnd   = fv[best];
    out.iterations = iter;
    out.valid = true;
    return out;
}

// ── 光学モニタ ──────────────────────────────────────────────────────────────
namespace {

// 下の膜の上に屈折率 n の層を積むときの透過率 T(ψ) = K/(a + b·cosψ),
// ψ = 2δ − φ。B, C は下にある膜と基板の特性行列の積 (垂直入射・入射側は真空)
struct MonitorTrace {
    double K = 0, a = 0, b = 0, phi = 0;
    double T(double psi) const { return K / (a + b * std::cos(psi)); }
};

MonitorTrace monitorTrace(const cd &B, const cd &C, double n, double nsub)
{
    // 分母 η0·B' + C' = P·cosδ + i·Q·sinδ  (η0 = 1)
    const cd P = B + C, Q = C / n + n * B;
    MonitorTrace m;
    m.K = 4.0 * nsub;
    m.a = 0.5 * (std::norm(P) + std::norm(Q));
    const double u = 0.5 * (std::norm(P) - std::norm(Q));
    const double v = std::imag(P * std::conj(Q));
    m.b = std::hypot(u, v);
    m.phi = std::atan2(v, u);
    return m;
}

// 停止点 psi0 から eps の符号の向きへ進んで、信号が |eps| だけ離れる最初の
// 位相差 (0..π)。離れないなら π を返して *found = false
double monitorOvershoot(const MonitorTrace &m, double psi0, double eps,
                        bool *found)
{
    *found = true;
    if (eps == 0.0) return 0.0;
    const double dir = (eps > 0.0) ? 1.0 : -1.0;
    const double T0 = m.T(psi0);
    double best = 2.0 * kPi;
    for (double s : { -1.0, 1.0 }) {
        const double Tt = T0 + s * std::fabs(eps);
        if (!(Tt > 0.0) || !(m.b > 0.0)) continue;
        const double c = (m.K / Tt - m.a) / m.b;
        if (!(std::fabs(c) <= 1.0)) continue;
        for (double r : { std::acos(c), -std::acos(c) }) {
            double x = std::fmod(dir * (r - psi0), 2.0 * kPi);
            if (x < 0.0) x += 2.0 * kPi;
            best = std::min(best, x);
        }
    }
    if (best > kPi) { *found = false; return kPi; }
    return best;
}

void stackUp(cd &B, cd &C, const FilmLayer &L, double d_nm, double lambda_nm)
{
    const cd N(L.n, -L.k);
    const cd delta = (2.0 * kPi * d_nm / lambda_nm) * N;
    const cd co = std::cos(delta), si = std::sin(delta), i(0.0, 1.0);
    const cd nb = co * B + (i * si / N) * C;
    const cd nc = (i * N * si) * B + co * C;
    B = nb;
    C = nc;
}

bool monitorable(const StackSample &s, double lambda_nm)
{
    if (!(lambda_nm > 0.0) || !(s.nsub > 0.0) || s.ksub < 0.0) return false;
    for (const FilmLayer &L : s.layers)
        if (!(L.n > 0.0) || L.k < 0.0 || !(L.d_nm >= 0.0)) return false;
    return true;
}

// 吸収が無視できず、信号の振れが 1/T の正弦にならない層か
bool absorbingAt(const FilmLayer &L, double lambda_nm)
{
    return 4.0 * kPi * L.k * L.d_nm / lambda_nm > 0.01;
}

} // namespace

std::vector<double> opticalMonitorRun(const StackSample &design,
                                      double lambdaM_nm,
                                      const std::vector<double> &eps,
                                      const std::vector<char> &byThickness,
                                      const std::vector<double> &scale,
                                      int *blind,
                                      const std::vector<double> *nScale)
{
    std::vector<double> d;
    const size_t n = design.layers.size();
    if (blind) *blind = 0;
    if (!monitorable(design, lambdaM_nm) || eps.size() != n
        || byThickness.size() != n || scale.size() != n
        || (nScale && nScale->size() != n))
        return d;
    d.assign(n, 0.0);
    // 設計どおりに積んだ膜 (d) と、実際に積んだ膜 (a) を基板側から並べて追う
    const cd Ns(design.nsub, -design.ksub);
    cd Bd(1.0, 0.0), Cd = Ns, Ba = Bd, Ca = Ns;
    for (size_t jj = n; jj-- > 0; ) {
        const FilmLayer &L = design.layers[jj];
        FilmLayer La = L;                       // 実際に積む層
        const double ns = nScale ? (*nScale)[jj] : 1.0;
        La.n *= ns;
        if (byThickness[jj]) {
            d[jj] = L.d_nm * scale[jj];
        } else {
            const double toPhase = 4.0 * kPi * L.n / lambdaM_nm;   // 2δ / d
            const MonitorTrace td = monitorTrace(Bd, Cd, L.n, design.nsub);
            const MonitorTrace ta = monitorTrace(Ba, Ca, La.n, design.nsub);
            const double psi = toPhase * L.d_nm - td.phi;
            // 同じ位置に来るまでの厚さの差。1 周期の中で近い方を取る
            const double shift = std::remainder(ta.phi - td.phi, 2.0 * kPi);
            bool found = true;
            const double over = monitorOvershoot(ta, psi, eps[jj], &found);
            if (!found && blind) ++*blind;
            d[jj] = std::max(0.0, L.d_nm / ns
                                + (shift + (eps[jj] < 0.0 ? -over : over))
                                      / (toPhase * ns));
        }
        stackUp(Bd, Cd, L, L.d_nm, lambdaM_nm);
        stackUp(Ba, Ca, La, d[jj], lambdaM_nm);
    }
    return d;
}

// ── 製造誤差モンテカルロ ────────────────────────────────────────────────────
ToleranceResult monteCarlo(const StackAtLambda &stack,
                           const std::vector<TargetBand> &targets,
                           double aoi_deg, const ToleranceOptions &opt)
{
    ToleranceResult out;
    if (!finiteAngle(aoi_deg) || opt.trials <= 0 || opt.sigmaRel < 0.0
        || !(opt.sigmaIndex >= 0.0))
        return out;
    const Grid g = buildGrid(stack, targets);
    out.skipped = g.skipped;
    if (!g.ok || g.nLayers < 0) return out;

    if (!opt.indexGroup.empty() && opt.indexGroup.size() != size_t(g.nLayers))
        return out;

    bool nominalOk = false;
    const double m0 = meritOf(g, targets, aoi_deg, std::vector<double>(),
                              &nominalOk);
    if (!(m0 == m0)) return out;
    out.meritNominal = m0;
    out.nominalPass = nominalOk;

    // ── 光学モニタ / 併用の準備 ──
    const bool optical = (opt.monitor != FilmMonitor::Quartz);
    const size_t nL = size_t(g.nLayers);
    StackSample design;
    std::vector<char> byThickness(nL, 0);
    std::vector<double> eps(nL, 0.0);
    double errSum = 0.0;
    size_t errCount = 0;
    if (optical) {
        if (!(opt.sigmaSignal >= 0.0) || !(opt.monitorLambda_nm > 0.0)
            || !stack(opt.monitorLambda_nm, design)
            || design.layers.size() != nL
            || !monitorable(design, opt.monitorLambda_nm))
            return out;
        const double lm = opt.monitorLambda_nm;
        double sQ = opt.sigmaRel * (opt.systematic ? std::sqrt(2.0) : 1.0);
        // 幾何膜厚で止める層は、屈折率のずれがそのまま光学膜厚の誤差になる
        if (opt.sigmaIndex > 0.0) sQ = std::hypot(sQ, opt.sigmaIndex);
        cd B(1.0, 0.0), C(design.nsub, -design.ksub);
        for (size_t jj = nL; jj-- > 0; ) {
            const FilmLayer &L = design.layers[jj];
            if (absorbingAt(L, lm)) {
                byThickness[jj] = 1;
            } else {
                const MonitorTrace tr = monitorTrace(B, C, L.n, design.nsub);
                const double toPhase = 4.0 * kPi * L.n / lm;
                const double psi = toPhase * L.d_nm - tr.phi;
                bool f1 = true, f2 = true;
                const double x1 = monitorOvershoot(tr, psi, opt.sigmaSignal, &f1);
                const double x2 = monitorOvershoot(tr, psi, -opt.sigmaSignal, &f2);
                // 併用: 設計値で見積もった 1σ の膜厚誤差が小さい方で止める
                const double eOpt = std::sqrt(0.5 * (x1 * x1 + x2 * x2)) / toPhase;
                if (opt.monitor == FilmMonitor::Both && sQ * L.d_nm < eOpt)
                    byThickness[jj] = 1;
                else if (!f1 || !f2)
                    ++out.blindLayers;
            }
            stackUp(B, C, L, L.d_nm, lm);
        }
        for (char q : byThickness) (q ? out.quartzLayers : out.opticalLayers)++;
    }

    Gauss gauss(opt.seed);
    std::vector<double> scale(size_t(g.nLayers), 1.0);
    std::vector<double> merits;
    merits.reserve(size_t(opt.trials));
    double sum = 0.0;
    int passed = 0;
    // 等相関モデルの係数。ρ = 0 では共通成分を引かない (従来の乱数列を
    // そのまま保つため — 既定の結果を 1 ビットも変えない)
    const double rho = std::min(std::max(opt.correlation, 0.0), 1.0);
    const bool   corr = (rho > 0.0);
    const double wc = corr ? std::sqrt(rho) : 0.0;          // 共通成分の重み
    const double wi = corr ? std::sqrt(1.0 - rho) : 1.0;    // 独立成分の重み
    std::vector<double> nScale;
    if (opt.sigmaIndex > 0.0) nScale.assign(nL, 1.0);
    const std::vector<double> *pn = nScale.empty() ? nullptr : &nScale;
    for (int t = 0; t < opt.trials; ++t) {
        // 系統誤差 = 全層共通のレートドリフト (ランダム誤差と同じ 1σ)
        const double common = opt.systematic ? opt.sigmaRel * gauss() : 0.0;
        // 等相関の共通成分。ρ = 1 なら独立成分の重みが 0 になり、全層が
        // 同じ相対誤差になる
        const double shared = corr ? gauss() : 0.0;
        for (int j = 0; j < g.nLayers; ++j) {
            // ρ = 1 では層ごとの乱数を引かない (引くと使わない乱数で
            // 系列がずれるだけ)。ρ = 0 では従来と同じく z_j だけを引く
            const double zi = (wi > 0.0) ? gauss() : 0.0;
            const double e = opt.sigmaRel * (wc * shared + wi * zi);
            scale[size_t(j)] = std::max(0.0, 1.0 + common + e);
        }
        for (size_t j = 0; j < nScale.size(); ++j) {
            size_t first = j;                    // 同じ材料番号の最初の層
            if (!opt.indexGroup.empty())
                for (first = 0; opt.indexGroup[first] != opt.indexGroup[j]; ) ++first;
            nScale[j] = (first < j) ? nScale[first]
                                    : std::max(0.01, 1.0 + opt.sigmaIndex * gauss());
        }
        if (optical) {
            for (double &v : eps) v = opt.sigmaSignal * gauss();
            const std::vector<double> d = opticalMonitorRun(
                design, opt.monitorLambda_nm, eps, byThickness, scale, nullptr, pn);
            if (d.size() != nL) return out;
            for (size_t j = 0; j < nL; ++j) {
                const double d0 = design.layers[j].d_nm;
                scale[j] = (d0 > 0.0) ? d[j] / d0 : 1.0;
                if (d0 > 0.0) {
                    errSum += (scale[j] - 1.0) * (scale[j] - 1.0);
                    ++errCount;
                }
            }
        }
        bool inTol = false;
        const double m = meritOf(g, targets, aoi_deg, scale, &inTol, nullptr, pn);
        if (!(m == m)) return out;
        merits.push_back(m);
        sum += m;
        if (inTol) ++passed;
    }

    std::sort(merits.begin(), merits.end());
    out.trials    = opt.trials;
    out.passed    = passed;
    out.used      = int(g.lambda.size());
    out.yield     = double(passed) / double(opt.trials);
    out.meritMean = sum / double(opt.trials);
    if (errCount) out.thickRms = std::sqrt(errSum / double(errCount));
    // 90 パーセンタイル (最近傍順位法)
    {
        const size_t idx = size_t(std::min<double>(double(merits.size()) - 1.0,
                                                   std::floor(0.9 * (double(merits.size()) - 1.0) + 0.5)));
        out.meritP90 = merits[idx];
    }
    out.valid = true;
    return out;
}

} // namespace optics
} // namespace ofd
