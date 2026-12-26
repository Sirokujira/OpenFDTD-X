// LumpedRlc.h — 集中定数 RLC のインピーダンス (Qt 非依存 / C++17)
//
// 回路系電磁解析タブ (src/tabs/CircuitSolversTab.cpp) の「結果」ページで
// |Z(f)| 曲線と各周波数の値を出すための解析式。PEEC / FEM による寄生抽出は
// 未実装なので、**抽出結果ではなく利用者が与えた集中定数モデル**の
// インピーダンスであることを GUI 側で明示すること。
//
// 定義 (時間因子 e^{jωt}):
//   直列 RLC : Z = R + jωL + 1/(jωC)
//              |Z| = √(R² + (ωL − 1/ωC)²)
//   並列 RLC : Y = 1/R + 1/(jωL) + jωC
//              |Z| = 1/√((1/R)² + (ωC − 1/ωL)²)
//   共振周波数 f0 = 1/(2π√(LC))
// いずれも教科書式 (例: Pozar, "Microwave Engineering", 4th ed., §6.1)。
//
// 素子の「不在」の扱い:
//   直列回路で C ≤ 0 / L ≤ 0 は「その素子が無い = 短絡 (0 Ω)」、
//   並列回路で L ≤ 0 / C ≤ 0 は「その素子が無い = 開放 (アドミタンス 0)」。
//   R は直列では 0 Ω (短絡)、並列では G = 0 (開放) として扱う。
//
// 退化する 1 点: **無損失 (R 不在) の並列 LC は共振点で |Y| = 0** になる。
// これは開放 (|Z| = ∞) であって短絡ではないので、0 Ω を返さず valid = false に
// する (呼び出し側は「—」を出す / その点を書き出さない)。
#ifndef OFD_EM_LUMPEDRLC_H
#define OFD_EM_LUMPEDRLC_H

#include <vector>

namespace ofd {
namespace em {

enum class RlcTopology { Series = 0, Parallel = 1 };

struct RlcModel {
    double r_ohm = 0;
    double l_H = 0;
    double c_F = 0;
    RlcTopology topology = RlcTopology::Series;
};

struct RlcImpedance {
    double xL_ohm = 0;         // ωL  (L ≤ 0 なら 0)
    double xC_ohm = 0;         // 1/ωC (C ≤ 0 なら 0)
    double magnitude_ohm = 0;  // |Z|
    // 符号つきの複素インピーダンス Z = R' + jX' (S パラメータ変換に要る)。
    // X' > 0 が誘導性。**直列と並列で符号の出方が違う** (直列は
    // X' = ωL − 1/ωC、並列は X' = −B/|Y|² なので共振の上下が逆になる)。
    double resistance_ohm = 0; // Re Z
    double reactance_ohm = 0;  // Im Z
    bool   valid = false;      // f > 0 かつ素子が 1 つ以上あるか
                               // (無損失並列 LC の共振点は開放 = ∞ なので false)
};

// 周波数 f_Hz における |Z|。f_Hz ≤ 0 は valid=false。
RlcImpedance rlcImpedance(const RlcModel &m, double f_Hz);

// LC 共振周波数 f0 = 1/(2π√(LC)) [Hz]。L または C が 0 以下なら 0。
double rlcResonanceHz(double l_H, double c_F);

// ── 周波数特性 → 直列 RLC ────────────────────────────────────────────────
struct ZSample { double f_Hz, r_ohm, x_ohm; };

struct RlcFit {
    RlcModel model;            // 直列。使わない素子は 0
    double   maxRelError = 0;  // max |Zfit − Z| / |Z|
    bool     valid = false;
};

// Z(f) に直列 RLC を当てはめる (|Z| に対する相対誤差の最小二乗)。素子は R + L か
// R + C で足りるならそれを使い、誤差が半分より減るときだけ 3 つにする。
RlcFit fitSeriesRlc(const std::vector<ZSample> &z);

} // namespace em
} // namespace ofd

#endif // OFD_EM_LUMPEDRLC_H
