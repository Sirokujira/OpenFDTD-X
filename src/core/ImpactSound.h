// ImpactSound.h — 床衝撃音の素床レベルの予測 (EN 12354-2 Annex B)。
// Qt 非依存。SoundproofTab「床衝撃音」ページの計算実体。
//
// ── 式 ────────────────────────────────────────────────────────────────────
//
// 均質な重い床 (コンクリートスラブ等) の等価規準化床衝撃音レベル:
//
//     Ln,eq,0,w = 164 − 35·log10(m' / 1 kg/m²)   [dB]
//
// m' は床の面密度。適用範囲は 100 ≤ m' ≤ 600 kg/m² (EN 12354-2:2000 Annex B /
// ISO 12354-2:2017 Annex C)。軽量床 (木造など) と範囲外の面密度は対象外。
//
// ── ここで扱わないもの ────────────────────────────────────────────────────
//
// 現場の L'n,w = Ln,eq,0,w − ΔLw + K の側路補正 K (床と側壁の面密度から表で
// 決まる) は含まない。結果は「床そのもの」の値で、側路を通る分は入らない。
#ifndef OFD_CORE_IMPACTSOUND_H
#define OFD_CORE_IMPACTSOUND_H

namespace ofd {
namespace impact {

struct BareFloor {
    bool   valid = false;     // m' が正で式を評価できた
    bool   inRange = false;   // 100 ≤ m' ≤ 600 kg/m² (式の適用範囲)
    double lnEqW_dB = 0.0;    // Ln,eq,0,w [dB]
};

// m' [kg/m²] から素床の Ln,eq,0,w を出す。
BareFloor bareFloorLnw(double mass_kgm2);

// 厚さ [mm] と密度 [kg/m³] から面密度 [kg/m²]。
double surfaceMass(double thickness_mm, double density_kgm3);

} // namespace impact
} // namespace ofd

#endif // OFD_CORE_IMPACTSOUND_H
