// Optimizer.cpp — PSO / 実数値 GA / ベイズ最適化 (詳細は .h)
#include "Optimizer.h"

#include <algorithm>
#include <cmath>
#include <limits>

namespace ofd {
namespace optim {

namespace {

inline uint64_t splitmix64(uint64_t &x)
{
    x += 0x9E3779B97F4A7C15ull;
    uint64_t z = x;
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
    return z ^ (z >> 31);
}

inline bool isNan(double v) { return std::isnan(v); }

const double kPi = 3.14159265358979323846;

// ── ベイズ最適化の部品: GP (等方 RBF) ─────────────────────────────────────
// 下三角のコレスキー因子を 1 次元配列 (行優先・N×N) で持つ。
struct Gp {
    int d = 0;                              // 変数の数
    double ell = 0.3;                       // 長さ尺度 (正規化座標)
    double noise = 1e-6;                    // σn² (正規化した評価値に対して)
    std::vector<std::vector<double>> u;     // 学習点 [0,1]^d
    std::vector<double> y;                  // 正規化した評価値 (最小化の向き)
    std::vector<double> L;                  // コレスキー因子 (N×N)
    std::vector<double> alpha;              // K⁻¹ y

    int n() const { return static_cast<int>(y.size()); }
    double k(const std::vector<double> &a, const std::vector<double> &b) const {
        double s = 0.0;
        for (int j = 0; j < d; ++j) { const double t = a[j] - b[j]; s += t * t; }
        return std::exp(-0.5 * s / (ell * ell));
    }
    // K = L Lᵀ を作る。失敗 (正定値でない) なら false
    bool factor() {
        const int N = n();
        L.assign(static_cast<size_t>(N) * N, 0.0);
        for (int i = 0; i < N; ++i)
            for (int j = 0; j <= i; ++j) {
                double s = k(u[i], u[j]) + (i == j ? noise : 0.0);
                for (int m = 0; m < j; ++m) s -= L[i * N + m] * L[j * N + m];
                if (i == j) {
                    if (!(s > 0.0)) return false;
                    L[i * N + i] = std::sqrt(s);
                } else {
                    L[i * N + j] = s / L[j * N + j];
                }
            }
        solveAlpha();
        return true;
    }
    // L z = b (前進代入)
    void forward(const std::vector<double> &b, std::vector<double> &z) const {
        const int N = n();
        z.assign(static_cast<size_t>(N), 0.0);
        for (int i = 0; i < N; ++i) {
            double s = b[i];
            for (int m = 0; m < i; ++m) s -= L[i * N + m] * z[m];
            z[i] = s / L[i * N + i];
        }
    }
    void solveAlpha() {
        const int N = n();
        std::vector<double> z;
        forward(y, z);
        alpha.assign(static_cast<size_t>(N), 0.0);
        for (int i = N - 1; i >= 0; --i) {       // Lᵀ α = z (後退代入)
            double s = z[i];
            for (int m = i + 1; m < N; ++m) s -= L[m * N + i] * alpha[m];
            alpha[i] = s / L[i * N + i];
        }
    }
    // 対数周辺尤度 (定数項を除く): −½ yᵀα − Σ log L_ii
    double logMarginal() const {
        double s = 0.0;
        for (int i = 0; i < n(); ++i) s += y[i] * alpha[i];
        double ld = 0.0;
        for (int i = 0; i < n(); ++i) ld += std::log(L[i * n() + i]);
        return -0.5 * s - ld;
    }
    // 予測平均と分散 (分散は下限 1e-12)
    void predict(const std::vector<double> &x, double *mean, double *var) const {
        const int N = n();
        std::vector<double> ks(static_cast<size_t>(N));
        double m = 0.0;
        for (int i = 0; i < N; ++i) { ks[i] = k(x, u[i]); m += ks[i] * alpha[i]; }
        std::vector<double> v;
        forward(ks, v);
        double vv = 1.0;
        for (double t : v) vv -= t * t;
        *mean = m;
        *var = std::max(vv, 1e-12);
    }
    // 1 点足す (コレスキー因子を 1 行延ばす)。失敗したら false
    bool append(const std::vector<double> &x, double yv) {
        const int N = n();
        std::vector<double> ks(static_cast<size_t>(N));
        for (int i = 0; i < N; ++i) ks[i] = k(x, u[i]);
        std::vector<double> l;
        forward(ks, l);
        double dd = 1.0 + noise;
        for (double t : l) dd -= t * t;
        if (!(dd > 0.0)) return false;
        std::vector<double> L2(static_cast<size_t>(N + 1) * (N + 1), 0.0);
        for (int i = 0; i < N; ++i)
            for (int j = 0; j <= i; ++j) L2[i * (N + 1) + j] = L[i * N + j];
        for (int j = 0; j < N; ++j) L2[N * (N + 1) + j] = l[j];
        L2[N * (N + 1) + N] = std::sqrt(dd);
        L.swap(L2);
        u.push_back(x);
        y.push_back(yv);
        solveAlpha();
        return true;
    }
};

// 標準正規分布の密度と分布関数
inline double normPdf(double z) { return std::exp(-0.5 * z * z) / std::sqrt(2.0 * kPi); }
inline double normCdf(double z) { return 0.5 * std::erfc(-z / std::sqrt(2.0)); }

} // namespace

Optimizer::Optimizer(const std::vector<Variable> &vars, const Options &opt)
    : m_vars(vars), m_opt(opt)
{
    m_valid = !vars.empty() && opt.population >= 2 && opt.generations >= 1;
    for (const Variable &v : vars)
        if (!(v.hi > v.lo)) m_valid = false;
    if (opt.method == Method::ParticleSwarm && !(opt.c1 + opt.c2 > 4.0))
        m_valid = false;   // 収縮係数が定義されない
    if (!m_valid) return;

    m_state = opt.seed;
    seedPopulation();
}

double Optimizer::rnd()
{
    return static_cast<double>(splitmix64(m_state) >> 11)
         * (1.0 / 9007199254740992.0);
}

double Optimizer::clampVar(int j, double v) const
{
    const Variable &b = m_vars[static_cast<size_t>(j)];
    return std::min(b.hi, std::max(b.lo, v));
}

bool Optimizer::better(double a, double b) const
{
    if (isNan(a)) return false;          // NaN は必ず負ける
    if (isNan(b)) return true;
    return m_opt.maximize ? (a > b) : (a < b);
}

// ラテン超方格: 各変数の範囲を count 等分し、各区画から 1 点ずつ (変数ごとに
// 区画の順番を並べ替える)。useInit なら 1 点目を初期値にする。
void Optimizer::latinHypercube(int count, bool useInit)
{
    const int n = static_cast<int>(m_vars.size());
    m_pending.assign(static_cast<size_t>(count), std::vector<double>(n, 0.0));
    for (int j = 0; j < n; ++j) {
        std::vector<int> perm(static_cast<size_t>(count));
        for (int i = 0; i < count; ++i) perm[i] = i;
        for (int i = count - 1; i > 0; --i) {           // Fisher–Yates
            const int r = static_cast<int>(rnd() * (i + 1)) % (i + 1);
            std::swap(perm[i], perm[r]);
        }
        const Variable &b = m_vars[static_cast<size_t>(j)];
        for (int i = 0; i < count; ++i)
            m_pending[i][j] = b.lo + (b.hi - b.lo) * (perm[i] + rnd()) / count;
    }
    if (useInit)
        for (int j = 0; j < n; ++j)
            if (m_vars[j].hasInit) m_pending[0][j] = clampVar(j, m_vars[j].init);
}

void Optimizer::seedPopulation()
{
    if (m_opt.method == Method::Bayesian) {
        latinHypercube(m_opt.population, true);
        return;
    }
    const int n = static_cast<int>(m_vars.size());
    const int P = m_opt.population;
    m_pending.assign(static_cast<size_t>(P), std::vector<double>(n, 0.0));

    for (int i = 0; i < P; ++i)
        for (int j = 0; j < n; ++j) {
            const Variable &b = m_vars[static_cast<size_t>(j)];
            // 1 個体目は初期値が指定されていればそこから始める
            // (利用者が「今の設計」を起点にできるように)
            m_pending[static_cast<size_t>(i)][static_cast<size_t>(j)] =
                (i == 0 && b.hasInit) ? clampVar(j, b.init)
                                      : b.lo + (b.hi - b.lo) * rnd();
        }

    if (m_opt.method == Method::ParticleSwarm) {
        m_vel.assign(static_cast<size_t>(P), std::vector<double>(n, 0.0));
        m_pbest = m_pending;
        m_pbestVal.assign(static_cast<size_t>(P),
                          std::numeric_limits<double>::quiet_NaN());
    }
}

void Optimizer::tell(const std::vector<double> &values)
{
    if (!m_valid || done()) return;
    if (values.size() != m_pending.size()) return;   // 数が合わなければ進めない

    for (size_t i = 0; i < values.size(); ++i) {
        if (isNan(values[i])) continue;
        ++m_evaluations;
        if (m_opt.method == Method::Bayesian) {
            m_hx.push_back(m_pending[i]);
            m_hy.push_back(values[i]);
        }
        if (!m_hasBest || better(values[i], m_bestValue)) {
            m_best = m_pending[i];
            m_bestValue = values[i];
            m_hasBest = true;
        }
    }

    ++m_generation;
    if (done()) { m_pending.clear(); return; }

    if (m_opt.method == Method::ParticleSwarm) stepPso(values);
    else if (m_opt.method == Method::Genetic)  stepGa(values);
    else                                       stepBayes();
}

// ── PSO (Clerc–Kennedy の収縮係数) ─────────────────────────────────────────
void Optimizer::stepPso(const std::vector<double> &values)
{
    const int n = static_cast<int>(m_vars.size());
    const int P = m_opt.population;
    const double phi = m_opt.c1 + m_opt.c2;
    const double chi = 2.0 / std::fabs(2.0 - phi
                                       - std::sqrt(phi * phi - 4.0 * phi));

    // 個体最良の更新
    for (int i = 0; i < P; ++i) {
        const size_t u = static_cast<size_t>(i);
        if (isNan(m_pbestVal[u]) || better(values[u], m_pbestVal[u])) {
            if (!isNan(values[u])) {
                m_pbest[u] = m_pending[u];
                m_pbestVal[u] = values[u];
            }
        }
    }

    for (int i = 0; i < P; ++i) {
        const size_t u = static_cast<size_t>(i);
        for (int j = 0; j < n; ++j) {
            const size_t w = static_cast<size_t>(j);
            const double r1 = rnd(), r2 = rnd();
            // 個体最良がまだ無い (全部 NaN だった) 粒子は自分自身を使う
            const double p = isNan(m_pbestVal[u]) ? m_pending[u][w]
                                                  : m_pbest[u][w];
            const double g = m_hasBest ? m_best[w] : m_pending[u][w];
            double v = chi * (m_vel[u][w]
                              + m_opt.c1 * r1 * (p - m_pending[u][w])
                              + m_opt.c2 * r2 * (g - m_pending[u][w]));
            double x = m_pending[u][w] + v;
            const double xc = clampVar(j, x);
            if (xc != x) v = 0.0;        // 吸収壁: 壁に当たった成分は止める
            m_vel[u][w] = v;
            m_pending[u][w] = xc;
        }
    }
}

// ── 実数値 GA (トーナメント + SBX + 多項式突然変異 + エリート保存) ─────────
void Optimizer::stepGa(const std::vector<double> &values)
{
    const int n = static_cast<int>(m_vars.size());
    const int P = m_opt.population;
    const double pm = (m_opt.mutationRate >= 0.0)
                          ? m_opt.mutationRate : 1.0 / n;

    auto tournament = [&]() -> const std::vector<double>& {
        const int a = static_cast<int>(rnd() * P) % P;
        const int b = static_cast<int>(rnd() * P) % P;
        const size_t ua = static_cast<size_t>(a), ub = static_cast<size_t>(b);
        return better(values[ua], values[ub]) ? m_pending[ua] : m_pending[ub];
    };

    std::vector<std::vector<double>> next;
    next.reserve(static_cast<size_t>(P));
    // エリート: これまでの最良を必ず 1 個体残す (最良値が悪化しない)
    if (m_hasBest) next.push_back(m_best);

    while (static_cast<int>(next.size()) < P) {
        std::vector<double> c1 = tournament();
        std::vector<double> c2 = tournament();

        if (rnd() < m_opt.crossoverRate) {
            for (int j = 0; j < n; ++j) {
                const size_t w = static_cast<size_t>(j);
                // SBX (Deb & Agrawal 1995)
                if (rnd() > 0.5) continue;
                if (std::fabs(c1[w] - c2[w]) < 1e-14) continue;
                const double u = rnd();
                const double beta = (u <= 0.5)
                    ? std::pow(2.0 * u, 1.0 / (m_opt.etaC + 1.0))
                    : std::pow(1.0 / (2.0 * (1.0 - u)), 1.0 / (m_opt.etaC + 1.0));
                const double x1 = c1[w], x2 = c2[w];
                c1[w] = clampVar(j, 0.5 * ((1.0 + beta) * x1 + (1.0 - beta) * x2));
                c2[w] = clampVar(j, 0.5 * ((1.0 - beta) * x1 + (1.0 + beta) * x2));
            }
        }
        // 多項式突然変異 (Deb & Goyal 1996)
        auto mutate = [&](std::vector<double> &c) {
            for (int j = 0; j < n; ++j) {
                if (rnd() >= pm) continue;
                const size_t w = static_cast<size_t>(j);
                const Variable &b = m_vars[w];
                const double span = b.hi - b.lo;
                const double u = rnd();
                const double delta = (u < 0.5)
                    ? std::pow(2.0 * u, 1.0 / (m_opt.etaM + 1.0)) - 1.0
                    : 1.0 - std::pow(2.0 * (1.0 - u), 1.0 / (m_opt.etaM + 1.0));
                c[w] = clampVar(j, c[w] + delta * span);
            }
        };
        mutate(c1);
        mutate(c2);

        next.push_back(c1);
        if (static_cast<int>(next.size()) < P) next.push_back(c2);
    }

    m_pending.swap(next);
}

// ── ベイズ最適化 (GP + EI、kriging believer でバッチ) ──────────────────────
void Optimizer::stepBayes()
{
    const int n = static_cast<int>(m_vars.size());
    const int P = m_opt.population;
    // 有効な点が 2 つ未満なら代理モデルが作れない → ラテン超方格をもう一度
    if (m_hy.size() < 2) { latinHypercube(P, false); return; }

    // 学習に使う点: 評価値の良い順に最大 kMaxTrain 点
    const size_t kMaxTrain = 200;
    std::vector<size_t> idx(m_hy.size());
    for (size_t i = 0; i < idx.size(); ++i) idx[i] = i;
    std::stable_sort(idx.begin(), idx.end(), [&](size_t a, size_t b) {
        return better(m_hy[a], m_hy[b]);
    });
    if (idx.size() > kMaxTrain) idx.resize(kMaxTrain);

    Gp gp;
    gp.d = n;
    double mu = 0.0, s2 = 0.0;
    for (size_t i : idx) mu += m_hy[i];
    mu /= idx.size();
    for (size_t i : idx) s2 += (m_hy[i] - mu) * (m_hy[i] - mu);
    double sd = std::sqrt(s2 / idx.size());
    if (!(sd > 0.0)) sd = 1.0;
    const double sign = m_opt.maximize ? -1.0 : 1.0;   // 内部は最小化
    for (size_t i : idx) {
        std::vector<double> u(static_cast<size_t>(n));
        for (int j = 0; j < n; ++j) {
            const Variable &b = m_vars[j];
            u[j] = (m_hx[i][j] - b.lo) / (b.hi - b.lo);
        }
        gp.u.push_back(u);
        gp.y.push_back(sign * (m_hy[i] - mu) / sd);
    }

    // 長さ尺度は対数周辺尤度の最大で選ぶ (格子)。因子分解できなければ
    // ノイズ項を 10 倍ずつ増やす (同じ点が重なったときなど)
    static const double kEll[] = { 0.03, 0.05, 0.08, 0.12, 0.18, 0.27,
                                   0.4, 0.6, 0.9, 1.4, 2.0, 3.0 };
    double bestLml = -std::numeric_limits<double>::infinity();
    double bestEll = 0.3, bestNoise = 1e-6;
    for (double ell : kEll) {
        gp.ell = ell;
        for (double noise = 1e-6; noise <= 1e-2; noise *= 10.0) {
            gp.noise = noise;
            if (!gp.factor()) continue;
            const double lml = gp.logMarginal();
            if (lml > bestLml) { bestLml = lml; bestEll = ell; bestNoise = noise; }
            break;
        }
    }
    gp.ell = bestEll;
    gp.noise = bestNoise;
    if (!std::isfinite(bestLml) || !gp.factor()) { latinHypercube(P, false); return; }

    double fbest = gp.y[0];
    for (double v : gp.y) fbest = std::min(fbest, v);
    const std::vector<double> ubest = gp.u[0];   // 良い順に並べたので先頭が最良
    const int nCand = 512 + 64 * n;
    const int nLocal = 64 * n;
    const double xi = 0.01;                       // 探索寄りの余裕 (正規化単位)

    std::vector<std::vector<double>> next;
    next.reserve(static_cast<size_t>(P));
    std::vector<double> c(static_cast<size_t>(n));
    for (int k = 0; k < P; ++k) {
        double bestEi = -1.0;
        std::vector<double> pick(static_cast<size_t>(n));
        for (int t = 0; t < nCand + nLocal; ++t) {
            for (int j = 0; j < n; ++j) {
                if (t < nCand) {
                    c[j] = rnd();
                } else {
                    // 最良点の近傍 (幅 0.05 の正規乱数を Box–Muller で)
                    const double r1 = std::max(rnd(), 1e-300), r2 = rnd();
                    const double g = std::sqrt(-2.0 * std::log(r1))
                                   * std::cos(2.0 * kPi * r2);
                    c[j] = std::min(1.0, std::max(0.0, ubest[j] + 0.05 * g));
                }
            }
            double m = 0.0, v = 0.0;
            gp.predict(c, &m, &v);
            const double s = std::sqrt(v);
            const double z = (fbest - m - xi) / s;
            const double ei = (fbest - m - xi) * normCdf(z) + s * normPdf(z);
            if (ei > bestEi) { bestEi = ei; pick = c; }
        }
        // 元の単位へ戻して提案に加える
        std::vector<double> x(static_cast<size_t>(n));
        for (int j = 0; j < n; ++j) {
            const Variable &b = m_vars[j];
            x[j] = clampVar(j, b.lo + pick[j] * (b.hi - b.lo));
        }
        next.push_back(x);
        // kriging believer: 予測平均を仮の観測値として足し、次の点を選ぶ
        if (k + 1 < P) {
            double m = 0.0, v = 0.0;
            gp.predict(pick, &m, &v);
            if (!gp.append(pick, m)) {
                // 足せない (既にある点とほぼ重なる) — 残りは一様乱数で埋める
                while (static_cast<int>(next.size()) < P) {
                    std::vector<double> r(static_cast<size_t>(n));
                    for (int j = 0; j < n; ++j) {
                        const Variable &b = m_vars[j];
                        r[j] = b.lo + (b.hi - b.lo) * rnd();
                    }
                    next.push_back(r);
                }
                break;
            }
        }
    }
    m_pending.swap(next);
}

} // namespace optim
} // namespace ofd
