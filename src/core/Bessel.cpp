// Bessel.cpp — 整数次の第 1 種ベッセル関数 (計算法はヘッダ参照)
#include "Bessel.h"

#include <cmath>
#include <cstdlib>
#include <limits>

namespace ofd {
namespace bessel {

namespace {
const double kPi = 3.14159265358979323846;
} // namespace

double jn(int n, double x)
{
    if (!std::isfinite(x)) return std::numeric_limits<double>::quiet_NaN();
    // 原点は厳密に決まる (台形則だと cos の和の丸めが 1e-17 級で残り、
    // 処理系の libm によって J₁(0) が 0 にならない — macOS CI で発見)
    if (x == 0.0) return n == 0 ? 1.0 : 0.0;
    // 分割数: 誤差項 J_{N−|n|}(x) が無視できるよう、次数を引数より十分上に取る
    const int an = std::abs(n);
    const int N = 2 * static_cast<int>(std::ceil(std::fabs(x))) + 2 * an + 64;
    const double h = kPi / N;
    double s = 0.5 * (1.0 + std::cos(n * kPi));   // 端点 τ = 0 と τ = π (半分の重み)
    for (int k = 1; k < N; ++k) {
        const double t = k * h;
        s += std::cos(n * t - x * std::sin(t));
    }
    return s / N;
}

double jinc(double x)
{
    const double a = std::fabs(x);
    // 原点近くは J₁ を x で割ると丸め誤差が拡大するので級数で
    // (2J₁(x)/x = 1 − x²/8 + x⁴/192 − …。|x| < 0.01 で打ち切り誤差 1e-16 未満)
    if (a < 1.0e-2) {
        const double x2 = x * x;
        return 1.0 - x2 / 8.0 + x2 * x2 / 192.0;
    }
    return 2.0 * j1(x) / x;
}

double jnZero(int n, double lo, double hi)
{
    double flo = jn(n, lo), fhi = jn(n, hi);
    if (flo == 0.0) return lo;
    if (fhi == 0.0) return hi;
    if ((flo > 0.0) == (fhi > 0.0)) return std::numeric_limits<double>::quiet_NaN();
    for (int it = 0; it < 200 && hi - lo > 4.0 * std::numeric_limits<double>::epsilon() * hi;
         ++it) {
        const double mid = 0.5 * (lo + hi);
        const double fm = jn(n, mid);
        if (fm == 0.0) return mid;
        if ((fm > 0.0) == (flo > 0.0)) { lo = mid; flo = fm; }
        else                           { hi = mid; }
    }
    return 0.5 * (lo + hi);
}

} // namespace bessel
} // namespace ofd
