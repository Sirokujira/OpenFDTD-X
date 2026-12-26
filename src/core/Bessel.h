// Bessel.h — 整数次の第 1 種ベッセル関数 Jₙ(x) — Qt 非依存。
//
// C++17 の `std::cyl_bessel_j` は MSVC に無いので、円形開口 (Airy パターン・
// 円形ピストン) を扱う箇所が見送られていた。その共通の土台。
//
// ── 計算法: ベッセルの積分表示を台形則で ──────────────────────────────────
//
//     Jₙ(x) = (1/π) ∫₀^π cos(nτ − x·sinτ) dτ
//
// 被積分関数は τ について偶関数で周期 2π なので、[0, π] の台形則 (端点は
// 半分の重み) は 1 周期全体の台形則と同じになり、**誤差が指数的に減る**。
// N 分割の誤差は ±J_{kN±n}(x) (k ≥ 1) の和で、次数が引数を十分超えた
// ベッセル関数は急減するので、N を |x| より余裕をもって大きく取れば
// 倍精度の丸めまで落ちる。
//
// 級数展開と違って**大きな引数でも桁落ちしない** (足すのは大きさ 1 以下の
// cos で、結果の絶対誤差は 1e-15 級)。ただし零点の近くでは相対誤差は
// 保証されない (絶対誤差で効く)。
//
// 外部コード・数表は使っていない。検証は selftest (零点・恒等式・
// 漸近形・Neumann の和 J₀² + 2ΣJₙ² = 1)。
#ifndef OFD_CORE_BESSEL_H
#define OFD_CORE_BESSEL_H

namespace ofd {
namespace bessel {

// 整数次 n (負も可: J₋ₙ = (−1)ⁿJₙ) の第 1 種ベッセル関数
double jn(int n, double x);
inline double j0(double x) { return jn(0, x); }
inline double j1(double x) { return jn(1, x); }

// jinc: 2J₁(x)/x (x → 0 で 1)。円形開口の遠方界の振幅
double jinc(double x);

// [lo, hi] にある Jₙ の零点を二分法で求める (lo と hi で符号が違うこと)。
// 符号が同じなら NaN を返す。
double jnZero(int n, double lo, double hi);

} // namespace bessel
} // namespace ofd

#endif // OFD_CORE_BESSEL_H
