// MonteCarlo.h — 製造ばらつきのサンプリングと結果統計 — Qt 非依存 / C++17
//
// ToleranceStats.h が扱うのは **入力変数の解析的な分布** で、性能 (FoM) の
// 分布は「各サンプルについてソルバーを回して初めて得られる」ものだった。
// ここはその不足を埋める 2 つの計算実体を持つ:
//
//   ① サンプリング — 入力分布から N 個の標本を作る (乱数 / ラテン超方格)
//   ② 結果統計     — 得られた FoM 標本から平均・σ・分位点・歩留まりを出す
//
// 乱数は決定論的 (seed を与えれば同じ標本列)。再現できない解析結果を出さない
// ため、および selftest が厳密な期待値と突き合わせられるようにするため。
//
// 出典:
//   [1] M. D. McKay, R. J. Beckman, W. J. Conover, "A Comparison of Three
//       Methods for Selecting Values of Input Variables in the Analysis of
//       Output from a Computer Code", Technometrics 21(2), 239-245 (1979).
//       — ラテン超方格 (LHS): 各変数の [0,1) を N 等分し、各層から 1 点ずつ
//         取って層ごとに独立に並べ替える。
//   [2] JCGM 100:2008 (GUM) §4.3.7 — 一様分布の標準偏差 a/√3。
//   [3] Johnson, Kotz, Balakrishnan, "Continuous Univariate Distributions",
//       Vol. 1, 2nd ed., Wiley (1994), Ch. 18 — Rayleigh の分位点。
//   [4] I. M. Sobol', "On the distribution of points in a cube and the
//       approximate evaluation of integrals", USSR Comput. Math. Math. Phys.
//       7(4), 86-112 (1967) / S. Joe, F. Y. Kuo, "Constructing Sobol' sequences
//       with better two-dimensional projections", SIAM J. Sci. Comput. 30,
//       2635-2654 (2008) — Sobol' 列と、方向数の初期値の選び方 (2D 射影の t 値)。
//       初期値の表は公開表を写さず、同じ考え方で自前に探索した (MonteCarlo.cpp)。
#ifndef OFD_CORE_MONTECARLO_H
#define OFD_CORE_MONTECARLO_H

#include <cstdint>
#include <vector>

#include "ToleranceStats.h"

namespace ofd {
namespace montecarlo {

// サンプリング法。Sobol は低食い違い列 [4] (変数は kSobolMaxDims 個まで)。
enum class Method { Random, Latin, Sobol };

// Sobol' 列で扱える変数の数 (方向数の表の次元数)。超えると sample() は空を返す。
constexpr int kSobolMaxDims = 16;

// 分位関数 Q(p) (0 < p < 1)。分布ごとの逆 CDF。
// 連続分布でなければ center を返す (標本が動かない = ばらつき無し)。
double quantile(const tolstat::Variable &v, double p);

// N 標本 × M 変数の行列 (row-major: sample i の変数 j は s[i*M + j])。
// vars が空、または n < 1 なら空を返す。
// Method::Latin は各変数について [0,1) を n 等分し、各層から 1 点を取って
// 層順を変数ごとに独立に並べ替える [1]。n が小さくても分布を覆える。
// Method::Sobol は Sobol' 列 (Gray 符号順) に seed から作るデジタルシフト (変数
// ごとの 32 ビット XOR) を掛け、各点を区間の中央 (+0.5/2^32) に置く。シフトは
// 「2^k 点で各変数の [0,1) の 2^k 等分に 1 点ずつ」の性質を保ち、0 ちょうどを避ける。
std::vector<double> sample(const std::vector<tolstat::Variable> &vars,
                           int n, Method method, std::uint64_t seed);

// FoM 標本の要約。
struct Stats {
    bool   valid = false;
    int    count = 0;
    double mean = 0.0;
    double stdDev = 0.0;      // 標本標準偏差 (n-1 で割る不偏推定)
    double min = 0.0, max = 0.0;
    double median = 0.0;
    double p3sigmaLo = 0.0;   // 0.135 % 分位 (±3σ に相当する被覆の下側)
    double p3sigmaHi = 0.0;   // 99.865 % 分位
};

// 有限値だけを使って要約する (失敗したサンプルは NaN で渡してよい)。
// 有限値が 2 個未満なら valid = false (σ が定義できない)。
Stats summarize(const std::vector<double> &fom);

// 合格判定の向き
enum class Goal { LessOrEqual, GreaterOrEqual };

// 歩留まり = 判定を満たす標本の割合 [0,1]。有限値のみを母数にする。
// 有限値が 0 個なら count = 0 を返し、割合は 0 (「歩留まり 0 %」ではなく
// 「母数なし」— 呼び出し側は count で区別する)。
struct Yield {
    int    count = 0;      // 母数 (有限値の数)
    int    pass = 0;
    double fraction = 0.0;
};
Yield yieldOf(const std::vector<double> &fom, double threshold, Goal goal);

// 経験累積分布から等幅ヒストグラムを作る (描画用)。
// bins < 1 か有限値が無ければ空。返すのは各ビンの [中心, 個数]。
struct Bin { double center = 0.0; double count = 0.0; };
std::vector<Bin> histogram(const std::vector<double> &fom, int bins);

} // namespace montecarlo
} // namespace ofd

#endif // OFD_CORE_MONTECARLO_H
