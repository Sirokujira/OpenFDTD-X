// NeedleDesign.h — ニードル法による多層薄膜の設計 (層の挿入) — Qt 非依存。
//
// 膜厚だけを動かす最適化 (ThinFilmStack::optimizeThickness) は層数を変えられ
// ないので、出発点の構成で届かない目標には届かない。ニードル法は「今の設計の
// 深さ z に、厚さ δ → 0 の材料 m の薄い層を差し込んだら良くなるか」を
//     P_m(z) = d(F²)/dδ |_{δ=0}          (F = メリット関数)
// で調べ、P が負の場所に層を入れて膜厚を追い込む、を繰り返す。P がどこでも
// 負でなくなったら、薄い層の挿入ではもう改善しない (最適な設計)。
//
// 出典:
//   [1] A. V. Tikhonravov, M. K. Trubetskov, G. W. DeBell,
//       "Application of the needle optimization technique to the design of
//       optical coatings", Appl. Opt. 35, 5493 (1996).
//   [2] Sh. A. Furman, A. V. Tikhonravov, "Basics of Optics of Multilayer
//       Systems", Editions Frontières (1992).
//
// ── 約束 ──────────────────────────────────────────────────────────────────
//   - 使う材料は**呼び出し側が渡した一覧だけ** (新しい材料を持ち込まない)。
//   - 採用するのは Merit が minGain 以上改善した挿入だけなので、結果が
//     出発点より悪くなることは無い。
//   - 乱数を使わない (同じ入力なら同じ結果)。
//   - 大域最適の保証は無い (出発点に依存する局所的な手法)。
#ifndef OFD_OPTICS_NEEDLEDESIGN_H
#define OFD_OPTICS_NEEDLEDESIGN_H

#include <functional>
#include <vector>

#include "ThinFilmStack.h"

namespace ofd {
namespace optics {

// 1 波長での材料一覧の光学定数。mats[m] の d_nm は使わない
struct NeedlePalette {
    double n0 = 1.0;
    double nsub = 1.5, ksub = 0.0;
    std::vector<FilmLayer> mats;
};
// λ [nm] での材料一覧。作れない λ は false (評価から除外)
using PaletteAtLambda = std::function<bool(double lambda_nm, NeedlePalette &out)>;

struct NeedleLayer {
    int    mat = 0;        // 材料一覧の添字
    double d_nm = 0.0;
};

// 評価点を展開し終えた問題。**材料のコールバックはここでしか呼ばない**ので、
// 作った後は別スレッドへ値で渡してよい (材料カタログを共有しない)
struct NeedleProblem {
    struct Point {
        double lambda_nm = 0.0;
        TargetBand target;
        NeedlePalette pal;
    };
    bool   valid = false;
    double aoi_deg = 0.0;
    int    materials = 0;
    int    skipped = 0;
    std::vector<Point> points;
};
NeedleProblem buildNeedleProblem(const PaletteAtLambda &pal,
                                 const std::vector<TargetBand> &targets,
                                 double aoi_deg);

// メリット関数 (optics::merit と同じ定義)。評価できなければ負の値
double needleMerit(const NeedleProblem &p, const std::vector<NeedleLayer> &stack);

// 摂動関数 P_m(z) の標本。at は層の添字、z_nm はその層の入射側の面からの深さ
struct NeedlePoint {
    int    at = 0;
    double z_nm = 0.0;
    int    mat = 0;
    double p = 0.0;        // d(F²)/dδ [1/nm]
};
// perLayer = 1 層あたりの区間数。層と同じ材料 (挿入しても膜厚が増えるだけ) は
// 標本に入れない
std::vector<NeedlePoint> needleProfile(const NeedleProblem &p,
                                       const std::vector<NeedleLayer> &stack,
                                       int perLayer);

struct NeedleOptions {
    int    maxInsertions = 20;    // 挿入の回数の上限
    int    maxLayers     = 40;    // 層数の上限
    double minThick_nm   = 5.0;   // これより薄い層は残さない (作れない層を作らない)
    double maxThick_nm   = 5000.0;
    double minGain       = 0.01;  // 1 回の挿入に求める Merit の相対改善
    int    perLayer      = 12;    // P を調べる 1 層あたりの区間数
    int    tryBest       = 4;     // 1 回に試す挿入位置の数 (P の小さい順)
};

enum class NeedleStop {
    Optimal,         // P < 0 の場所が無い (薄い層の挿入では改善しない)
    NoGain,          // P < 0 の場所はあるが minGain 以上の改善にならない
    LayerLimit,      // 層数の上限
    InsertionLimit   // 挿入回数の上限
};

struct NeedleResult {
    bool   valid = false;
    std::vector<NeedleLayer> stack;
    double meritStart = 0.0;
    double meritRefined = 0.0;         // 挿入の前に膜厚だけを追い込んだ値
    double meritEnd = 0.0;
    int    insertions = 0;
    NeedleStop stop = NeedleStop::NoGain;
    std::vector<double> history;       // 追い込み後と、採用した挿入ごとの Merit
};
NeedleResult needleOptimize(const NeedleProblem &p,
                            const std::vector<NeedleLayer> &start,
                            const NeedleOptions &opt = NeedleOptions());

// ── 材料の選び直し (層を増やさない離散探索) ────────────────────────────────
// 1 層ずつ、材料一覧の別の材料に替えて全層の膜厚を追い込み、Merit が最も
// 下がる入れ替えを 1 つ採用する、を改善しなくなるまで繰り返す。隣と同じ材料に
// なった層はまとめるので、層数が減ることはあっても増えない。
//   - 使う options は minThick / maxThick / minGain / tryBest と、入れ替え回数の
//     上限としての maxInsertions。tryBest は、短い追い込みで順位を付けた後に
//     最後まで追い込む候補の数
//   - 結果の insertions は入れ替えた回数。stop は NoGain (どの 1 層を替えても
//     minGain 以上の改善が無い) か InsertionLimit
//   - 1 層ずつの貪欲な探索なので、2 層を同時に替えないと良くならない組み合わせは
//     見つからない。結果が出発点より悪くなることは無く、乱数も使わない
NeedleResult materialOptimize(const NeedleProblem &p,
                              const std::vector<NeedleLayer> &start,
                              const NeedleOptions &opt = NeedleOptions());

} // namespace optics
} // namespace ofd

#endif // OFD_OPTICS_NEEDLEDESIGN_H
