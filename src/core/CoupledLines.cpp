// CoupledLines.cpp — 平行に並んだ 2 本の線路の結合 (詳細は .h)
#include "CoupledLines.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <vector>

namespace ofd {
namespace tline {

namespace {

const double kPi = 3.14159265358979323846;
const double kC0 = 299792458.0;
const double kEps0 = 8.8541878128e-12;
const double kEta0 = 1.0 / (kEps0 * kC0);

// 核 φ(x) = −K0·(ln|x| + smooth(x))。K0 は 1/ε の次元 (下で割る)
struct Kernel {
    double k0;
    std::function<double(double)> smooth;
};

// 対称な 2 本の片側の単位長あたりの電荷 (両方を ±1 V にしたとき)。sign = +1 偶、−1 奇
double chargeOf(const Kernel &g, double w, double s, double sign, int n)
{
    const double a = 0.5 * w, c = 0.5 * (s + w);
    std::vector<double> t(n), A(size_t(n) * n), q(n, 1.0);
    for (int i = 0; i < n; ++i) t[i] = std::cos((i + 0.5) * kPi / n);
    // ∫ ln|t−t'|·T_m/√(1−t'²) = −(π/m)T_m(t) (m ≥ 1)、−π·ln2 (m = 0)
    std::vector<double> tab(size_t(2 * n));   // Σ_{m≥1} (2/m)·cos(mθi)cos(mθj) を差と和で
    for (int k = 0; k < 2 * n; ++k) {
        double v = 0.0;
        for (int m = 1; m < n; ++m) v += std::cos(kPi * m * k / n) / m;
        tab[size_t(k)] = v;
    }
    for (int i = 0; i < n; ++i)
        for (int j = 0; j <= i; ++j) {
            const double sing = -std::log(2.0) - tab[size_t(std::abs(i - j))]
                                - tab[size_t(i + j + 1)];
            const double d = a * (t[i] - t[j]), m = 2.0 * c + a * (t[i] + t[j]);
            const double self = std::log(a) + sing + g.smooth(d);
            const double img = std::log(m) + g.smooth(m);
            // 核は対称。Σ q_j = 全電荷 × n
            A[size_t(i) * n + j] = A[size_t(j) * n + i] = -g.k0 * (self + sign * img) / n;
        }
    // 部分ピボット付きの消去
    for (int k = 0; k < n; ++k) {
        int p = k;
        for (int i = k + 1; i < n; ++i)
            if (std::fabs(A[size_t(i) * n + k]) > std::fabs(A[size_t(p) * n + k])) p = i;
        if (!(std::fabs(A[size_t(p) * n + k]) > 0.0)) return 0.0;
        if (p != k) {
            for (int j = 0; j < n; ++j) std::swap(A[size_t(p) * n + j], A[size_t(k) * n + j]);
            std::swap(q[p], q[k]);
        }
        for (int i = k + 1; i < n; ++i) {
            const double f = A[size_t(i) * n + k] / A[size_t(k) * n + k];
            if (f == 0.0) continue;
            for (int j = k; j < n; ++j) A[size_t(i) * n + j] -= f * A[size_t(k) * n + j];
            q[i] -= f * q[k];
        }
    }
    double sum = 0.0;
    for (int i = n - 1; i >= 0; --i) {
        for (int j = i + 1; j < n; ++j) q[i] -= A[size_t(i) * n + j] * q[j];
        q[i] /= A[size_t(i) * n + i];
        sum += q[i];
    }
    return sum / n;
}

// 収束するまで項数を倍にする。届かなければ 0
double capacitance(const Kernel &g, double w, double s, double sign)
{
    double prev = 0.0;
    for (int n = 12; n <= 192; n *= 2) {
        const double q = chargeOf(g, w, s, sign, n);
        if (q > 0.0 && std::fabs(q - prev) < 1e-7 * q) return q;
        prev = q;
    }
    return 0.0;
}

// 地板付き基板の表面 (長さは h で規格化)
Kernel microstripKernel(double epsr)
{
    const double rho = (epsr - 1.0) / (epsr + 1.0);
    Kernel g;
    g.k0 = 1.0 / (kPi * kEps0 * (1.0 + epsr));
    g.smooth = [rho](double x) {
        // Σ_n (−ρ)^n [½ln(x²+(2n)²) − ½ln(x²+(2n+2)²)] から n = 0 の ln|x| を除いたもの
        auto a = [&](int n) {
            return 0.5 * std::log1p((8.0 * n + 4.0) / (x * x + 4.0 * n * n));
        };
        double sum = -0.5 * std::log(x * x + 4.0), p = 1.0;
        const int direct = 8 + int(std::fabs(x));   // ここまでは項が単調に減らない
        for (int n = 1; n < direct; ++n) {
            p *= -rho;
            const double term = -p * a(n);
            sum += term;
            if (std::fabs(term) < 1e-12) return sum;
        }
        // 残りは単調に減る交代級数 (Cohen–Rodriguez Villegas–Zagier の加速)
        const int m = 16;
        double d = std::pow(3.0 + std::sqrt(8.0), m), b = -1.0, tail = 0.0;
        d = 0.5 * (d + 1.0 / d);
        double c = -d, q = std::fabs(p);
        for (int k = 0; k < m; ++k) {
            q *= rho;
            c = b - c;
            tail += c * q * a(direct + k);
            b *= double(k + m) * double(k - m) / ((k + 0.5) * (k + 1.0));
        }
        sum -= (direct % 2 ? -1.0 : 1.0) * tail / d;
        return sum;
    };
    return g;
}

CoupledStatic fromCharges(double ce, double co, double ceAir, double coAir)
{
    CoupledStatic r;
    if (!(ce > 0.0) || !(co > 0.0) || !(ceAir > 0.0) || !(coAir > 0.0)) return r;
    r.epsEven = ce / ceAir;
    r.epsOdd = co / coAir;
    r.zEven_ohm = 1.0 / (kC0 * std::sqrt(ce * ceAir));
    r.zOdd_ohm = 1.0 / (kC0 * std::sqrt(co * coAir));
    r.valid = true;
    return r;
}

bool usable(const Line &L, double gap_mm)
{
    return L.w_mm > 0.0 && L.h_mm > 0.0 && gap_mm > 0.0 && L.epsr >= 1.0;
}

} // namespace

CoupledStatic coupledStriplineNumeric(const Line &L, double gap_mm)
{
    if (!usable(L, gap_mm)) return CoupledStatic();
    Kernel g;                                  // 長さは b で規格化
    g.k0 = 1.0 / (2.0 * kPi * kEps0);
    g.smooth = [](double x) {
        const double y = std::fabs(0.5 * kPi * x);
        return y < 1e-6 ? std::log(0.5 * kPi) : std::log(std::tanh(y) / std::fabs(x));
    };
    const double w = L.w_mm / L.h_mm, s = gap_mm / L.h_mm;
    const double ce = capacitance(g, w, s, 1.0), co = capacitance(g, w, s, -1.0);
    return fromCharges(L.epsr * ce, L.epsr * co, ce, co);
}

CoupledStatic coupledStatic(const Line &L, double gap_mm)
{
    CoupledStatic r;
    if (!usable(L, gap_mm)) return r;
    if (L.kind == Kind::Stripline) {
        const double A = 0.5 * kPi * L.w_mm / L.h_mm;
        const double B = 0.5 * kPi * (L.w_mm + gap_mm) / L.h_mm;
        if (B > 300.0) return r;               // cosh があふれる (幅が地板間隔の 200 倍)
        // 1 − k² を直に作る (広い線路や狭い間隔で k → 1 になり、引き算では桁が落ちる)
        const double sa = 1.0 / std::cosh(A), sb = 1.0 / std::cosh(B);
        const double ta = std::tanh(A), tb = std::tanh(B);
        const double kpe = std::sqrt(sa * sa + sb * sb - sa * sa * sb * sb);
        const double kpo = std::sqrt(std::sinh(B - A) * std::sinh(B + A)) * sa * sb / tb;
        // K(k')/K(k) = agm(1, k')/agm(1, k)
        const double z = 0.25 * kEta0 / std::sqrt(L.epsr);
        r.zEven_ohm = z * agm(1.0, kpe) / agm(1.0, ta * tb);
        r.zOdd_ohm = z * agm(1.0, kpo) / agm(1.0, ta / tb);
        r.epsEven = r.epsOdd = L.epsr;
        r.valid = r.zEven_ohm > 0.0 && r.zOdd_ohm > 0.0;
        return r;
    }
    if (L.kind != Kind::Microstrip) return r;
    const double w = L.w_mm / L.h_mm, s = gap_mm / L.h_mm;
    const Kernel sub = microstripKernel(L.epsr), air = microstripKernel(1.0);
    return fromCharges(capacitance(sub, w, s, 1.0), capacitance(sub, w, s, -1.0),
                       capacitance(air, w, s, 1.0), capacitance(air, w, s, -1.0));
}

CoupledSParam coupledSParameters(const Line &L, const CoupledStatic &st,
                                 double freq_Hz, double z0Ref_ohm)
{
    CoupledSParam r;
    if (!st.valid) return r;
    const SParam e = sParameters(fromStatic(L, st.zEven_ohm, st.epsEven, freq_Hz),
                                 L.length_mm, z0Ref_ohm);
    const SParam o = sParameters(fromStatic(L, st.zOdd_ohm, st.epsOdd, freq_Hz),
                                 L.length_mm, z0Ref_ohm);
    if (!e.valid || !o.valid) return r;
    r.s11 = 0.5 * (e.s11 + o.s11);
    r.s21 = 0.5 * (e.s21 + o.s21);
    r.s31 = 0.5 * (e.s11 - o.s11);
    r.s41 = 0.5 * (e.s21 - o.s21);
    r.valid = true;
    return r;
}

} // namespace tline
} // namespace ofd
