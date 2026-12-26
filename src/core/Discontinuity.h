// Discontinuity.h — マイクロストリップの不連続部 (直角ベンド・幅のステップ)。
// Qt 非依存 / C++17。TransmissionLineTab「不連続部」の計算実体。
//
// どちらも「直列 L1 — 並列 C — 直列 L2」の T 形等価回路で表す。
//
// ── 使っている式と、その素性 ───────────────────────────────────────────────
//
// **直角ベンド** (Kirschning, Jansen, Koster 1983 — 共振器法の実測に合わせた式。
//   W/h = 0.2〜6、εr = 2.36〜10.4、f·h ≤ 12 GHz·mm で誤差 0.3% 程度):
//     直角:          C/W [pF/m] = (10.35εr + 2.5)·W/h + (2.6εr + 5.64)
//                    L/h [nH/m] = 220·(1 − 1.35·exp(−0.18·(W/h)^1.39))
//     50% 留め切り:  C/W [pF/m] = (3.93εr + 0.62)·W/h + (7.6εr + 3.80)
//                    L/h [nH/m] = 440·(1 − 1.062·exp(−0.177·(W/h)^0.947))
//   L は**片側の腕ごと**の値 (L1 = L2 = L)。細い線路では L が負になるが、
//   これは基準面 (腕の中心線の交点) に対する補正量なので誤りではない。
//
// **幅のステップ** (Gupta, Garg, Bahl 1979。W1 > W2 を広い側として):
//     C_S / √(W1·W2) [pF/m] = (10.1·log10 εr + 2.33)·W1/W2 − 12.6·log10 εr − 3.17
//                               (εr ≤ 10、1.5 ≤ W1/W2 ≤ 3.5 で誤差 10% 未満)
//     L_S / h [nH/m] = 40.5·(W1/W2 − 1) − 75·log10(W1/W2) + 0.2·(W1/W2 − 1)²
//                               (W1/W2 ≤ 5、W2/h = 1 で誤差 5% 未満)
//   L_S は両側の単位長インダクタンス L_Wi = Z₀,i·√ε_eff,i / c₀ の比で分ける:
//     L1 = L_S·L_W1/(L_W1 + L_W2)、L2 = L_S·L_W2/(L_W1 + L_W2)
//
// ── S パラメータ ───────────────────────────────────────────────────────────
//
// T 形回路の ABCD 行列から、ポート 1 / 2 をそれぞれ基準インピーダンス
// Z_ref1 / Z_ref2 (実数) で見た S を作る。ステップでは両側の線路の Z₀ を
// 基準にするので、寄生分を 0 にすると S11 は理想的な段差の反射
// (Z₀₂ − Z₀₁)/(Z₀₂ + Z₀₁) に戻る。
//
// ── 扱わないもの (絶対規則 5) ──────────────────────────────────────────────
//
// - マイクロストリップ以外の断面 (式がマイクロストリップのもの)。
// - 導体厚・放射損 (等価回路は無損失)。T 分岐・クロス・ギャップ。
// - 適用範囲外の値は計算はするが inRange = false にし、画面は参考値と明示する。
//   ステップで C_S ≤ 0 になる幅の比 (式の外挿が破綻する) は valid = false。
#ifndef OFD_CORE_DISCONTINUITY_H
#define OFD_CORE_DISCONTINUITY_H

#include <complex>

namespace ofd {
namespace tline {

struct DiscEquiv {
    bool   valid = false;
    bool   inRange = false;   // 式の適用範囲 (上の注記) に入っているか
    double c_pF = 0.0;        // 並列容量
    double l1_nH = 0.0;       // ポート 1 側の直列インダクタンス
    double l2_nH = 0.0;       // ポート 2 側の直列インダクタンス
};

// 直角ベンド。w_mm / h_mm はマイクロストリップの線路幅 / 基板厚、
// freq_Hz は適用範囲 (f·h) の判定だけに使う。
DiscEquiv bendEquiv(double epsr, double w_mm, double h_mm, bool mitered,
                    double freq_Hz);

// 幅 w1_mm (ポート 1 側) から w2_mm (ポート 2 側) へのステップ。
// どちらが広くてもよい (式は広い側を W1 として当て、L1 / L2 を戻す)。
// z01 / z02 と eps1 / eps2 は両側の線路の Z₀ と実効誘電率。
DiscEquiv stepEquiv(double epsr, double w1_mm, double w2_mm, double h_mm,
                    double z01_ohm, double eps1, double z02_ohm, double eps2);

struct DiscSParam {
    bool valid = false;
    std::complex<double> s11, s21, s22;   // 相反なので S12 = S21
};

// T 形回路を周波数 f で、ポート 1 / 2 を基準 zRef1 / zRef2 で見た S
DiscSParam discSParameters(const DiscEquiv &e, double freq_Hz,
                           double zRef1_ohm, double zRef2_ohm);

} // namespace tline
} // namespace ofd

#endif // OFD_CORE_DISCONTINUITY_H
