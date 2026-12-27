// FlankingTransmission.h — 側路伝搬 (flanking) の経路合成。
// Qt 非依存 / C++14 相当の素の C++17。SoundproofTab「側路伝搬」ページの
// 合成 R'w と改善案の効果の計算実体。
//
// ── 合成則 (EN 12354-1) ────────────────────────────────────────────────────
//
// 各経路の音響透過損失 R_i [dB] は透過率 τ_i = 10^(−R_i/10) に対応し、
// 経路は**透過率で加算**される:
//
//     R'w = −10·log10( Σ_i 10^(−(R_i + ΔR_i)/10) )
//
// ΔR_i は改善策による経路 i の改善量 [dB]。**合成は必ず最も弱い経路より
// 悪くなる** (透過率が足し合わさるため) ので、最も弱い経路を直さない限り
// 全体は良くならない — 改善案の効果はこの性質がそのまま出る。
//
// ── 経路別 R の予測 (EN 12354-1:2000 の簡易法 §4.4 / ISO 12354-1:2017) ──────
//
// 側路経路 ij (要素 i から入り要素 j から出る) の重み付き透過損失:
//
//     R_ij,w = (R_i,w + R_j,w)/2 + ΔR_ij,w + K_ij + 10·log10( S_s / (l_0·l_f) )
//
// S_s は仕切壁の面積、l_f は接合部の共通辺の長さ、l_0 = 1 m。K_ij は接合部の
// 振動低減指数で、剛な接合部は附属書 E の経験式 (M = log10(m'_⊥ / m'_i)、
// m'_i は経路の要素 (接合部を貫く側)、m'_⊥ はそれに直交する要素の面密度):
//
//     十字接合  直進 K_13 = 8.7 + 17.1 M + 5.7 M²、曲がり K_12 = 8.7 + 5.7 M²
//     T 接合    直進 K_13 = 5.7 + 14.1 M + 5.7 M²、曲がり K_12 = 5.7 + 5.7 M²
//
// 要素の R_w が無いときは附属書 B の質量則 R_w = 37.5·log10(m') − 42
// (m' ≥ 150 kg/m² の均質な重い要素) を使う。
//
// ── ここで扱わないもの ────────────────────────────────────────────────────
// K_ij の下限 K_ij,min、弾性層を挟む接合部・軽量要素の K_ij、内装による改善量
// ΔR (上の改善案は別に足す)、周波数帯域ごとの詳細法。
#ifndef OFD_CORE_FLANKINGTRANSMISSION_H
#define OFD_CORE_FLANKINGTRANSMISSION_H

#include <vector>

namespace ofd {
namespace flanking {

// 1 経路。enabled = false の経路は合成に入らない。
struct Path {
    double R_dB = 0.0;        // 入力の音響透過損失
    double deltaR_dB = 0.0;   // 改善策による改善量 (>= 0)
    bool   enabled = true;
};

struct Combined {
    bool   valid = false;     // 有効な経路が 1 つも無ければ false
    double rw_dB = 0.0;       // 改善後の合成 R'w
    double base_dB = 0.0;     // 改善前 (ΔR をすべて 0 とした) 合成 R'w
    double gain_dB = 0.0;     // rw − base (改善量。0 以上)
    int    paths = 0;         // 合成に入った経路の数
    int    weakestIndex = -1; // 合成後に最も弱い (R+ΔR が最小の) 経路
};

Combined combine(const std::vector<Path> &paths);

// 接合部の種類 (いずれも剛な接合)
enum class Junction { Cross, Tee };

// 振動低減指数 K_ij [dB]。straight = 接合部を直進する経路 (K_13)、
// false = 曲がる経路 (K_12)。mPerp / mPath は面密度 [kg/m²] (正でなければ NaN)。
double kij(Junction j, bool straight, double mPerp_kgm2, double mPath_kgm2);

// 質量則 R_w = 37.5·log10(m') − 42。m' < 150 kg/m² は式の範囲外なので NaN。
double massLawRw(double m_kgm2);

// 側路経路の R_ij,w (簡易法)。S_s [m²]・l_f [m] が正でなければ NaN。
double pathRw(double Ri_dB, double Rj_dB, double Kij_dB,
              double partitionArea_m2, double junctionLength_m,
              double deltaR_dB = 0.0);

} // namespace flanking
} // namespace ofd

#endif // OFD_CORE_FLANKINGTRANSMISSION_H
