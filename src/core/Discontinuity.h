// Discontinuity.h — マイクロストリップの不連続部 (直角ベンド・幅のステップ・
//                   ギャップ・開放端)。
// Qt 非依存 / C++17。TransmissionLineTab「不連続部」の計算実体。
//
// ベンドとステップは「直列 L1 — 並列 C — 直列 L2」の T 形等価回路、ギャップは
// 「並列 C_P — 直列 C_S — 並列 C_P」の π 形等価回路で表す。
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
// **開放端** (Kirschning, Jansen, Koster 1981 — 延長長 Δl。W/h 0.01〜100、
//   εr 1〜50 で誤差 2.5% 未満):
//     Δl/h = Q1·Q3·Q5 / Q4
//     Q1 = 0.434907·(εe^0.81 + 0.26)/(εe^0.81 − 0.189)·(u^0.8544 + 0.236)/(u^0.8544 + 0.87)
//     Q2 = 1 + u^0.371/(2.358εr + 1)
//     Q3 = 1 + 0.5274·atan(0.084·u^(1.9413/Q2)) / εe^0.9236
//     Q4 = 1 + 0.0377·atan(0.067·u^1.456)·(6 − 5·exp(0.036(1 − εr)))
//     Q5 = 1 − 0.218·exp(−7.5u)          (u = W/h、εe = 実効誘電率)
//   容量に直すと C_end = Δl·√εe / (c₀·Z₀)。
//
// **対称ギャップ** (Kirschning, Jansen, Koster 1983。両側が同じ幅 W、間隔 s。
//   W/h 0.1〜3、εr 6〜13、s/h ≥ 0.2、0.2〜18 GHz で容量性アドミタンスの誤差
//   0.1 mS 未満):
//     C_S [pF] = 500·h[m]·exp(−1.86·s/h)·Q1·(1 + 4.19·(1 − exp(−0.785·√(h/W))))
//     C_P = C_end·(Q2 + Q3)/(Q2 + 1)
//     Q1 = 0.04598·(0.03 + (W/h)^1.23)·(0.272 + 0.07εr)
//     Q2 = 0.107·(W/h + 9)·(s/h)^3.23 + 2.09·(s/h)^1.05·(1.5 + 0.3W/h)/(1 + 0.6W/h)
//     Q3 = exp(−0.5978) − 0.55
//   (幅の違う非対称ギャップの式の W2/W1 = 1 の場合。間隔を広げると C_S → 0、
//    C_P → C_end となり、2 つの独立した開放端に戻る。)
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
// - 導体厚・放射損 (等価回路は無損失)。T 分岐・クロス (3 / 4 ポート)。
// - 幅の違う非対称ギャップ (画面の入力が 1 本の線路の幅しか持たないため)。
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

// ── 開放端・ギャップ ─────────────────────────────────────────────────────
// 開放端の延長長 Δl [mm] (Kirschning-Jansen-Koster)。eps_eff は線路の実効誘電率。
// 範囲外の入力 (幅・厚さが正でない、εe ≤ 0.189^(1/0.81)) は 0 を返す。
double openEndDl_mm(double epsr, double w_mm, double h_mm, double eps_eff);
// 比較用: Hammerstad の開放端 Δl [mm] (W/h < 20 で誤差 1.7% 未満)
double openEndDlHammerstad_mm(double epsr, double w_mm, double h_mm);

struct GapEquiv {
    bool   valid = false;
    bool   inRange = false;
    double cs_pF = 0.0;       // 直列容量 (両端の結合)
    double cp_pF = 0.0;       // 各端の並列容量 (対称なので両側同じ)
    double cend_pF = 0.0;     // 同じ線路の開放端容量 (ギャップが無限大の極限)
    double dl_mm = 0.0;       // 開放端の延長長
};

// 幅 w_mm の線路に間隔 s_mm のギャップ。z0 / eps_eff はその線路の値、
// freq_Hz は適用範囲の判定だけに使う。
GapEquiv gapEquiv(double epsr, double w_mm, double h_mm, double s_mm,
                  double z0_ohm, double eps_eff, double freq_Hz);

// π 形回路を周波数 f で、両ポートとも基準 zRef で見た S
DiscSParam gapSParameters(const GapEquiv &g, double freq_Hz, double zRef_ohm);

} // namespace tline
} // namespace ofd

#endif // OFD_CORE_DISCONTINUITY_H
