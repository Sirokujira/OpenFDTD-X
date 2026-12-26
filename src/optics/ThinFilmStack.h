// ThinFilmStack.h — 多層薄膜の分光特性 (特性行列法 / Abeles 行列) — Qt 非依存
//
// 斜入射・s/p 偏波・吸収 (消衰係数 k) に対応した特性行列法で、反射率 R・
// 透過率 T・吸収率 A・反射位相・群遅延を計算する。さらに設計評価に使う
// メリット関数、膜厚感度、製造誤差モンテカルロを提供する。
// GUI 側 (src/tabs/ThinFilmTab.cpp) はこのヘッダのみを使う。
//
// 出典 (式はすべて公刊の標準形):
//   [1] H. A. Macleod, "Thin-Film Optical Filters", 4th ed., CRC Press (2010),
//       Chapter 2 — 特性行列、傾斜光学アドミッタンス η、R/T/A の定義。
//   [2] F. Abelès, Ann. Physique 12, 596 (1950) — 特性行列法の原論文。
//   [3] Sh. A. Furman, A. V. Tikhonravov, "Basics of Optics of Multilayer
//       Systems", Editions Frontières (1992), Ch. 1 — メリット関数の標準形。
//
// 規約 (Macleod [1] と同じ):
//   - 時間因子 exp(+iωt)、複素屈折率 Ñ = n − i·k (k ≥ 0 が損失)。
//   - 各層は完全にコヒーレント。基板は半無限 (裏面反射は含まない)。
//   - 入射媒質は無損失 (実屈折率)。
//   - アドミッタンスは自由空間アドミッタンス単位。s 偏波 η = Ñ·cosθ、
//     p 偏波 η = Ñ/cosθ。
//
// この規約下では無損失系で R + T = 1 が厳密に成り立つ (selftest で検証)。
#ifndef OFD_OPTICS_THINFILMSTACK_H
#define OFD_OPTICS_THINFILMSTACK_H

#include <functional>
#include <cstdint>
#include <vector>

namespace ofd {
namespace optics {

// 1 層 (複素屈折率 Ñ = n − i·k と物理膜厚)
struct FilmLayer {
    double n = 1.0;
    double k = 0.0;      // 消衰係数 (0 = 無損失)
    double d_nm = 0.0;   // 物理膜厚 [nm]
};

enum class Pol { S, P };

struct FilmResponse {
    bool   valid = false;
    double R = 0.0;           // 反射率 (0..1)
    double T = 0.0;           // 透過率 (0..1)
    double A = 0.0;           // 吸収率 = 1 − R − T (負にはしない)
    double phase_rad = 0.0;   // 反射係数 r の位相 arg(r)
};

// 単一波長・単一入射角・単一偏波の応答。layers は入射側 → 基板側の順。
// λ ≤ 0 / 入射角が [0,90) の外 / n0 ≤ 0 などでは valid = false を返す。
FilmResponse filmResponse(double n0, const std::vector<FilmLayer> &layers,
                          double nsub, double ksub, double lambda_nm,
                          double aoi_deg, Pol pol);

// ある波長における層構成一式。屈折率の分散は呼び出し側 (GUI) が
// MaterialDispersion などで解決してこの形に詰める。
struct StackSample {
    double n0   = 1.0;              // 入射媒質 (実屈折率)
    double nsub = 1.5, ksub = 0.0;  // 基板
    std::vector<FilmLayer> layers;  // 入射側 → 基板側
};

// λ [nm] における層構成を返すコールバック。材料データの有効範囲外などで
// 構成を作れないときは false を返す — その λ は評価から除外される
// (範囲外へ外挿した「それらしい値」を作らない)。
using StackAtLambda = std::function<bool(double lambda_nm, StackSample &out)>;

struct SpectrumPoint {
    double lambda_nm = 0;
    double Rs = 0, Rp = 0, Ts = 0, Tp = 0, As = 0, Ap = 0;
    // 反射の群遅延 [ps] (withGroupDelay = true のときのみ計算)。
    // τ_g = (λ²/2πc)·dφ/dλ を中心差分で求める (exp(+iωt) 規約)。
    double gds_ps = 0, gdp_ps = 0;
    bool   gdValid = false;
};

// λ グリッド上のスペクトル。stack が false を返した λ は結果に含めない
// (返る点数が points より少なくなり得る)。points ≤ 1 のときは中央 1 点。
std::vector<SpectrumPoint> spectrum(const StackAtLambda &stack,
                                    double lamMin_nm, double lamMax_nm,
                                    int points, double aoi_deg,
                                    bool withGroupDelay);

struct AnglePoint {
    double aoi_deg = 0;
    double Rs = 0, Rp = 0, Ts = 0, Tp = 0;
    // 吸収率。**SpectrumPoint と同じ FilmResponse::A をそのまま運ぶ**
    // (呼び出し側で 1 − R − T を組み直すと定義が二重になる)
    double As = 0, Ap = 0;
};

// 入射角掃引 (λ 固定)。stack が false を返す λ では空を返す。
std::vector<AnglePoint> angleSweep(const StackAtLambda &stack, double lambda_nm,
                                   double aoiMin_deg, double aoiMax_deg,
                                   int points);

// ── 層内の電界分布 (s 偏波) ──────────────────────────────────────────────────
// 特性行列を層の途中の厚さで打ち切ると、その位置の接線方向の E と H が出る
// (Macleod [1] §2.2 — 行列は均質な媒質内の任意の 2 面を結ぶ)。s 偏波では
// 電界は界面に平行なので接線成分がそのまま全電界になる。p 偏波は法線成分を
// 別に組み立てる必要があるので扱わない (垂直入射では s と p は同じ)。
//
// 値は入射波の接線電界 E0+ で割った |E/E0+|² (無次元)。z は膜の表面を 0 とし
// 基板へ向かって正。入射媒質側 (z < 0) は入射波と反射波の定在波、基板側は
// 透過波だけ (裏面反射は含まない — filmResponse と同じ前提)。
struct FieldPoint {
    double z_nm = 0;
    int    region = 0;   // −1 = 入射媒質, 0..N−1 = 層, N = 基板
    double e2 = 0;       // |E/E0+|²
};

struct FieldProfile {
    bool valid = false;
    std::vector<FieldPoint> pts;          // z 昇順。界面の点は両側に 1 つずつ入る
    std::vector<double> boundary_nm;      // 界面の z (N+1 個、先頭が 0)
    // 層ごとの吸収率 (入射電力に対する割合)。|E|² の分布を体積で積分した
    // A_j = (2π/λ)·2·n_j·k_j·∫|E/E0+|²dz / (n0·cosθ0) — 分布そのものから
    // 求めるので、合計が filmResponse の A = 1 − R − T と一致することが
    // 分布の検算になる (selftest)。積分は Simpson 則。
    std::vector<double> layerA;
    double R = 0, T = 0, A = 0;           // filmResponse (s 偏波) と同じ値
};

// pointsPerWave は層内の 1 波長 (|q|·d/λ) あたりの標本数の目安 (最低 16 点 / 層)。
// front_nm / back_nm は入射媒質側・基板側に描く長さ。入力が filmResponse で
// valid = false になる条件では valid = false を返す。
FieldProfile fieldProfileS(double n0, const std::vector<FilmLayer> &layers,
                           double nsub, double ksub, double lambda_nm,
                           double aoi_deg, int pointsPerWave = 64,
                           double front_nm = 0, double back_nm = 0);

// ── 設計評価 ────────────────────────────────────────────────────────────────
enum class Quantity { R, T };
enum class PolMode  { S, P, Average };   // Average = (s + p)/2 (無偏光)

// 設計ターゲット 1 行。goal / tol は 0..1 の比率 (% ではない)。
struct TargetBand {
    double   lam0_nm = 400.0, lam1_nm = 700.0;
    Quantity q       = Quantity::R;
    PolMode  pol     = PolMode::Average;
    double   goal    = 0.0;     // 目標値 (0..1)
    double   tol     = 0.005;   // 許容差 (> 0)
    double   weight  = 1.0;     // 重み (> 0)
    int      samples = 21;      // 帯域内のサンプル点数 (≥ 1)
};

struct MeritResult {
    bool   valid   = false;
    double merit   = 0.0;   // 出典 [3] の定義 (0 = 目標に完全一致)
    int    used    = 0;     // 評価に使えた λ 点数
    int    skipped = 0;     // 材料の有効範囲外などで除外した λ 点数
};

// メリット関数 (出典 [3]):
//   F = sqrt( (Σ w_i ((Q_i − goal_i)/tol_i)²) / (Σ w_i) )
// F = 1 は「平均して許容差ぶんだけ目標から外れている」ことを意味する。
MeritResult merit(const StackAtLambda &stack,
                  const std::vector<TargetBand> &targets, double aoi_deg);

struct SensitivityResult {
    bool valid = false;
    // 層ごとの |dQ̄/dd| [%/nm]。Q̄ はターゲット帯域上の対象量の平均。
    std::vector<double> dQ_pctPerNm;
    int  worst = -1;        // 最大感度の層 index (0 始まり)。無効なら −1
};

// 膜厚感度 (中心差分)。delta_nm は片側の摂動量 [nm] (> 0)。
SensitivityResult thicknessSensitivity(const StackAtLambda &stack,
                                       const std::vector<TargetBand> &targets,
                                       double aoi_deg, double delta_nm);

// ── 膜厚最適化 (Nelder–Mead シンプレックス) ─────────────────────────────────
// 層数・材料は固定し、**物理膜厚だけ**を動かしてメリット関数を最小化する。
// 手法は J. A. Nelder, R. Mead, Computer Journal 7, 308 (1965)。標準の
// 係数 (反射 1 / 拡大 2 / 縮小 0.5 / 収縮 0.5) を使う。乱数を使わないので
// 同じ入力からは常に同じ結果になる (selftest で決定性を検証)。
//
// ── 遺伝的アルゴリズム (GA) ────────────────────────────────────────────────
// シンプレックスは初期値の近くの谷しか降りられない (局所的)。膜厚の設計は
// 谷がいくつもあるので、**箱全体を探す**手法を選べるようにした。実体は
// `core/Optimizer` の実数値 GA (トーナメント選択 + SBX 交叉 + 多項式突然変異
// + エリート保存) をそのまま使う — このファイルに探索を書き直さない。
//
// 3 つの約束:
//   1. **初期集団の 1 個体目を初期膜厚にする**。エリート保存と合わせて、
//      結果が初期値より悪くなることが原理的に起こらない。
//   2. 乱数は seed からのみ決まるので、同じ入力・同じ seed なら同じ結果。
//   3. 収束判定は無い (世代数だけ回す)。`converged` は常に false で、
//      「収束した」とは言わない。
//
// 層数を変えるニードル法は optics/NeedleDesign にある。tunneling は未実装。
enum class OptimizeMethod {
    Simplex = 0,   // Nelder-Mead (決定的・局所)
    Genetic = 1    // 実数値 GA (core/Optimizer。seed で決定的・大域)
};

struct OptimizeOptions {
    OptimizeMethod method = OptimizeMethod::Simplex;
    int    maxIter     = 600;      // 反復上限 (シンプレックス)
    double tolMerit    = 1e-7;     // シンプレックスの merit 幅がこれ未満で収束
    double minThick_nm = 1.0;      // 膜厚の下限 (これ未満には縮めない)
    double maxThick_nm = 5000.0;   // 膜厚の上限
    double initStep    = 0.10;     // 初期シンプレックスの相対ステップ (10%)

    // GA。探索範囲は初期膜厚の ±gaRange 倍 (min/maxThick_nm でも切る)
    int      population  = 40;     // >= 2
    int      generations = 60;     // >= 1
    double   gaRange     = 0.5;    // 0.5 = 初期値の 0.5〜1.5 倍を探す
    uint64_t seed        = 20260813ull;
};

struct OptimizeResult {
    bool   valid = false;
    std::vector<double> d_nm;      // 最適化後の物理膜厚 (入力と同じ長さ)
    double meritStart = 0.0;
    double meritEnd   = 0.0;
    int    iterations = 0;
    bool   converged  = false;     // tolMerit に達したか (false = 反復上限)。
                                   // GA は収束判定を持たないので常に false
};

// d0_nm は初期膜厚 (入射側 → 基板側)。stack が返す層数と一致していること。
// stack が返す層の膜厚は最適化中に d で上書きされるので、呼び出し側は
// 屈折率だけ正しく詰めればよい。ターゲットが空 / 層数不一致 / 初期メリットが
// 評価できない場合は valid = false。
OptimizeResult optimizeThickness(const StackAtLambda &stack,
                                 const std::vector<TargetBand> &targets,
                                 double aoi_deg,
                                 const std::vector<double> &d0_nm,
                                 const OptimizeOptions &opt);

// ── 膜厚の止め方 (モニタリング) ─────────────────────────────────────────────
// 水晶振動子: 層ごとの膜厚を測って止める。誤差は膜厚の相対値 σ
//   (ToleranceOptions の sigmaRel / systematic / correlation)。
// 光学モニタ: 成膜中の膜を通る単色光 λm の透過率 T を見て止める。前の層の
//   誤差が次の層の信号に現れるので、次の層が自動的に打ち消す
//   (四分の一波長層で極値に合わせるのが turning value monitoring:
//    H. A. Macleod, Optica Acta 19, 1-28 (1972))。
// 併用: 層ごとに、設計値で見積もった誤差の小さい方で止める。
//
// 光学モニタのモデル (垂直入射・真空側から・基板は半無限で裏面反射なし):
//   無吸収の層を厚さ d だけ積むと、δ = 2πnd/λm として
//       1/T ∝ a + b·cos(2δ − φ)
//   と厳密に書ける (特性行列から。a, b, φ は下にある膜だけで決まる)。
//   信号の振れの中での位置 2δ − φ が設計と同じになった所を「正しい停止点」と
//   する。四分の一波長の積層では極値、それ以外の厚さでは振れに対する相対
//   レベルになる。実際の停止は、信号がその値から |ε| だけ離れた所
//   (ε = σT·z、z ~ N(0,1)、前後どちらへ外れるかは ε の符号)。極値では信号の
//   傾きが 0 なので、同じ σT でも膜厚の誤差は √ε で効く。
// 含めないもの: 屈折率のばらつき、λm の誤差と帯域幅、信号のドリフト。
enum class FilmMonitor { Quartz = 0, Optical = 1, Both = 2 };

// 光学モニタで全層を積んだときの膜厚 [nm] (入射側 → 基板側。layers と同順)。
// eps は層ごとの信号のずれ (T の絶対値)。byThickness[j] が真の層は信号では
// 止めず、設計膜厚 × scale[j] にする。blind には、信号がどこまで積んでも
// |ε| だけ動かず止め時が決まらなかった層の数を返す (そこは四分の一波長
// ぶん外れた扱い)。入力が不正なら空を返す。
// nScale を渡すと、実際に積む層の屈折率を設計値 × nScale[j] にする。信号は
// 光学膜厚で動くので、停止位置 (極値からの位相) は設計のまま膜厚の方が変わる
std::vector<double> opticalMonitorRun(const StackSample &design,
                                      double lambdaM_nm,
                                      const std::vector<double> &eps,
                                      const std::vector<char> &byThickness,
                                      const std::vector<double> &scale,
                                      int *blind = nullptr,
                                      const std::vector<double> *nScale = nullptr);

struct ToleranceOptions {
    int      trials     = 1000;
    double   sigmaRel   = 0.005;   // 膜厚のランダム誤差 1σ (相対値)
    bool     systematic = false;   // 全層共通のレートドリフト (同じ 1σ) を加える
    unsigned seed       = 20240801u;

    // ── 層間の相関 (等相関モデル) ────────────────────────────────────────
    // 実際の成膜では、層ごとの誤差は独立でも完全共通でもなく、その間にある
    // (レート校正のずれは全層に効き、個々の層には固有のばらつきも乗る)。
    // 相対誤差を
    //     e_j = σ ( √ρ · z_c + √(1−ρ) · z_j )     z_c, z_j ~ N(0,1)
    // と書く。**1 層あたりの分散は ρ に依らず σ²** で、層どうしの相関係数が
    // ちょうど ρ になる (等相関)。両端が既存の 2 つのモデルと一致する:
    //     ρ = 0 → 層ごとに独立 (従来の既定)
    //     ρ = 1 → 全層が同じ相対誤差 (純粋なレートドリフト)
    // **ρ = 0 のときは共通成分の乱数を引かない**ので、乱数列も結果も従来と
    // 完全に一致する (既定を変えない — selftest でビット一致を検証)。
    // `systematic` は「これとは別に足す共通ドリフト」で、従来のまま。
    double   correlation = 0.0;    // 0..1

    // 膜厚の止め方。Quartz (既定) は従来の計算そのもの。Optical では上の
    // sigmaRel / systematic / correlation は効かない (成膜レートに依らない)。
    // ただし λm で吸収のある層 (4πkd/λm > 0.01) は信号の振れで止められない
    // ので、水晶振動子で止める
    FilmMonitor monitor = FilmMonitor::Quartz;
    double   monitorLambda_nm = 0.0;   // モニタ波長 λm (Optical / Both で必須)
    double   sigmaSignal = 0.001;      // 透過率の読みの誤差 1σ (絶対値)

    // 屈折率のばらつき 1σ (相対値)。各層の n を全波長で同じ比率だけ変える
    // (分散の形と k は設計のまま)。水晶振動子は幾何膜厚で止めるので光学膜厚が
    // ずれ、光学モニタは膜厚で補う。0 (既定) なら乱数を引かず従来と完全一致
    double   sigmaIndex = 0.0;
    // 層の材料番号。同じ番号の層は同じずれを共有する (材料の成膜条件のずれ)。
    // 空なら層ごとに独立。空でなければ層数と同じ長さが要る
    std::vector<int> indexGroup;
};

struct ToleranceResult {
    bool   valid  = false;
    int    trials = 0, passed = 0;
    int    used   = 0, skipped = 0;
    double yield        = 0.0;   // passed / trials (0..1)
    double meritNominal = 0.0;   // 公称設計のメリット関数
    // 公称設計 (誤差ゼロ) がそもそも全ターゲット点で許容内に入るか。
    // false なら歩留まりが低いのは製造誤差ではなく**設計**が原因で、
    // σ を 0 に近づけても歩留まりは上がらない。両者を混同しないための旗。
    bool   nominalPass  = false;
    double meritMean    = 0.0;
    double meritP90     = 0.0;   // 90 パーセンタイル
    // 以下は Optical / Both のときだけ入る
    int    opticalLayers = 0;    // 信号で止めた層の数
    int    quartzLayers  = 0;    // 膜厚で止めた層の数
    int    blindLayers   = 0;    // 設計どおり積んでも 1σ の読みの誤差で
                                 // 止め時が決まらない層の数
    double thickRms      = 0.0;  // 膜厚の相対誤差の二乗平均 (全層・全試行)
};

// 製造誤差モンテカルロ。合格判定は「全ターゲット帯域の全サンプル点で
// |Q − goal| ≤ tol」。乱数は std::mt19937 + Box-Muller で、seed が同じなら
// 処理系に依らず同じ結果になる (selftest で決定性を検証)。
ToleranceResult monteCarlo(const StackAtLambda &stack,
                           const std::vector<TargetBand> &targets,
                           double aoi_deg, const ToleranceOptions &opt);

} // namespace optics
} // namespace ofd

#endif // OFD_OPTICS_THINFILMSTACK_H
