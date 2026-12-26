// CoupledLines.h — 平行に並んだ 2 本の線路の結合 (近端/遠端クロストーク)。
// Qt 非依存 / C++17。TransmissionLineTab「クロストーク」の計算実体。
//
// 同じ幅 W の 2 本を間隔 S で置いた対称な結合線路を、偶モード (同相) と
// 奇モード (逆相) の 2 本の独立な線路に分けて解く。
//
// ── 断面の解き方 ───────────────────────────────────────────────────────────
//
// **ストリップライン** (厚みゼロで厳密 — Cohn 1955 の等角写像):
//     k_e = tanh(πW/2b)·tanh(π(W+S)/2b),  k_o = tanh(πW/2b)·coth(π(W+S)/2b)
//     Z₀e,o = (η₀/4)·K(k')/K(k)/√εr
//
// **マイクロストリップ** (厳密な閉形式は無い): 導体上の電荷分布を積分方程式で
//   直接解く。地板付き誘電体基板の表面に置いた線電荷 q の表面電位は
//     φ̂(κ) = q / (ε₀|κ|(1 + εr·coth|κ|h))
//   で、1/(1+ρe^{−2|κ|h}) の展開 (ρ = (εr−1)/(εr+1)) が影像電荷の級数になる。
//   未知数はチェビシェフ多項式 × 1/√(1−t²) (導体の縁の特異性を含む) なので、
//   項数を増やすと指数的に収束する。**経験式の係数を使わない**。
//   項数を倍にして 1e-7 まで変わらなくなるのを確かめ、届かなければ
//   valid = false を返す。
//
// ── S パラメータ ───────────────────────────────────────────────────────────
//
// ポート番号: 1 = 線路 A の手前、2 = 線路 A の奥、3 = 線路 B の手前、4 = 線路 B の奥。
//     S11 = (e11+o11)/2, S21 = (e21+o21)/2,
//     S31 = (e11−o11)/2 (近端 NEXT), S41 = (e21−o21)/2 (遠端 FEXT)
//
// ── 扱わないもの ───────────────────────────────────────────────────────────
//
// - 導体厚 (厚いと側面どうしの容量で奇モードの Z₀ が下がり、結合は強くなる)
// - 幅の違う 2 本・3 本以上・曲がり。導体損は TransmissionLine と同じ広線路近似
//   (線路の縁への電流の集中を含まないので過小評価)。
// - 分散。**マイクロストリップの FEXT は 2 モードの速度差で決まる**。
#ifndef OFD_CORE_COUPLEDLINES_H
#define OFD_CORE_COUPLEDLINES_H

#include "TransmissionLine.h"

namespace ofd {
namespace tline {

// 断面だけで決まる量 (周波数によらない)
struct CoupledStatic {
    bool   valid = false;
    double zEven_ohm = 0.0, zOdd_ohm = 0.0;
    double epsEven = 0.0, epsOdd = 0.0;    // 実効誘電率
};

// kind が Microstrip / Stripline のときだけ解く (他は valid = false)
CoupledStatic coupledStatic(const Line &line, double gap_mm);

// 積分方程式の解き方そのものを厳密解と比べるための入口 (ストリップライン)
CoupledStatic coupledStriplineNumeric(const Line &line, double gap_mm);

struct CoupledSParam {
    bool valid = false;
    std::complex<double> s11, s21, s31, s41;
};
CoupledSParam coupledSParameters(const Line &line, const CoupledStatic &st,
                                 double freq_Hz, double z0Ref_ohm);

} // namespace tline
} // namespace ofd

#endif // OFD_CORE_COUPLEDLINES_H
