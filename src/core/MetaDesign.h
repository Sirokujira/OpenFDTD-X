// MetaDesign.h — メタサーフェスの位相設計 (場所ごとの寸法の割り当て)。
//
// 目標の位相分布 φ(x, y) を周期 p の正方格子の各点で求め、位相ライブラリ
// (core/MetaPhase) から寸法を選ぶ。時間規約は exp(-iωt)、出射側の屈折率を n、
// k = 2πn/λ として
//   レンズ : φ = k (f − √(r² + f²))      (光軸上の距離 f に集光)
//   偏向   : φ = k sinθ · x              (出射側の媒質中で +x へ角度 θ)
//   渦光   : φ = ℓ · atan2(y, x)
//
// 斜め入射 (θ_i, φ_i) では、入射光がすでに位相 k0 n_i sinθ_i (x cosφ_i + y sinφ_i)
// を持つので、構造が与える位相は φ からそれを引いたものとする。
//
// **局所周期近似**: 各点の透過を「同じ構造が並ぶ周期配列」の値で代用する。隣と
// 寸法が大きく違う所では隣接の結合が効くので、効率は見積りである。
#pragma once
#include "MetaPhase.h"

#include <QPointF>
#include <QVector>

namespace ofd {

struct OpticalOpts;
struct GdsLibrary;

enum class MetaPhaseKind { Lens = 0, Steering = 1, Vortex = 2 };  // metaPhase と同じ並び

struct MetaDesignSpec {
    MetaPhaseKind kind = MetaPhaseKind::Lens;
    double period_nm = 400.0;
    double lambda_nm = 650.0;      // 真空中の波長
    double exitIndex = 1.0;        // 出射側 (最後の層) の屈折率
    double aperture_um = 20.0;     // 円形開口の直径
    double focal_um = 50.0;        // レンズ
    double angle_deg = 15.0;       // 偏向 (負 = −x 側)
    int    charge = 1;             // 渦光 ℓ
    // 入射光の傾き n_i sinθ_i cosφ_i と n_i sinθ_i sinφ_i
    double incident = 0.0;
    double incidentY = 0.0;
    bool   oblique() const { return incident != 0.0 || incidentY != 0.0; }
};

struct MetaSite {
    double x_nm = 0.0, y_nm = 0.0;
    double size_nm = 0.0;
    double target_deg = 0.0;       // 構造が与えるべき位相 = 目標 − 入射光の位相 (一様なずれ offset を含まない)
    double phase_deg = 0.0;        // 選んだ寸法の透過位相 − offset
    double t0 = 0.0;               // 入射と同じ偏波の透過率
};

enum class MetaDesignError {
    None,
    BadSpec,        // 範囲外の値
    TooMany,        // 点が多すぎる (kMetaMaxSites)
    Undersampled,   // 隣どうしの目標位相の差が 180° 以上 (格子が粗く波面を作れない)
    NoLibrary,      // 使える寸法が無い
};
constexpr int kMetaMaxSites = 250000;

struct MetaDesign {
    MetaDesignError   error = MetaDesignError::None;
    QVector<MetaSite> sites;
    double offset_deg = 0.0;       // 全体に足した位相 (効率が最大になる値)
    // 目標の波面に乗る電力の割合の見積り |Σ √T e^{i(φ−φ目標)}|² / N²
    double efficiency = 0.0;
    double rmsError_deg = 0.0;     // 位相誤差の二乗平均平方根
    double step_deg = 0.0;         // 隣どうしの位相の差の最大 (渦光の巻きは含まない)
    QString toCsv() const;         // x_nm,y_nm,size_nm,target_deg,phase_deg,T0
};

// 出射側の波面の目標位相 (入射光の位相を含んだ全体)
double metaTargetPhase_deg(const MetaDesignSpec &s, double x_nm, double y_nm);
// 構造に入る光がすでに持つ位相 (垂直入射では 0)
double metaIncidentPhase_deg(const MetaDesignSpec &s, double x_nm, double y_nm);

MetaDesign designMetasurface(const MetaDesignSpec &s, const MetaPhaseLibrary &lib);

// 割り当てた配置を出た光の強度分布 (スカラー回折。各格子点を点光源として足す)。
//   レンズ : 焦点面 z = f の x 方向の断面 [µm] と、光軸上の断面 [µm]
//   偏向   : 遠方の xz 面内の角度分布 [°] (出射側の媒質中)。点の並びの繰り返しで
//            同じ高さの見かけのピークが出る |sinθ| > λ/(2np) は含めない
//   渦光   : 同、軸の近く
// 強度は**理想** (同じ開口で透過率 1・位相誤差 0) のピークを 1 とする。偏光・隣接の
// 結合・1 点の放射の角度依存は含まない。
struct MetaField {
    bool    valid = false;
    bool    angular = false;          // 横軸が角度
    QVector<QPointF> cut, ideal;      // 横軸 → 強度
    QVector<QPointF> axial;           // レンズのみ (z → 強度)
    double  peak = 0.0;               // cut の最大値
    double  peakPos = 0.0;            // その位置
    double  fwhm = 0.0, idealFwhm = 0.0;   // 半値全幅 (0 = 範囲内で決まらない)
    double  unit = 0.0;               // 強度 1 に当たる、規格化前の値
    double  axialIdealPeak = 0.0;     // レンズ: 理想の光軸上の最大値
    double  focus_um = 0.0;           // レンズ: 光軸上で最も強い位置
    double  center = 0.0;             // 渦光: 軸上の強度 (暗いほどよい)
};
// lateral = false ならレンズの焦点面の断面 (重い) を省き、光軸上だけ求める
MetaField metaDesignField(const MetaDesignSpec &s, const MetaDesign &d, bool lateral = true);

// 波長ごとのライブラリ (同じ掃引を複数の波長で解いたもの)
struct MetaSpectralLibrary {
    double           freqHz = 0.0;
    double           exitIndex = 0.0;  // その波長での出射側の屈折率 (0 = 決められない)
    MetaPhaseLibrary lib;
    double           incident = 0.0;   // その波長での n_i sinθ_i cosφ_i
    double           incidentY = 0.0;  // 同 n_i sinθ_i sinφ_i
};

// 配置を変えずに別の波長で使ったときの性能
struct MetaSpectralPoint {
    double lambda_nm = 0.0;
    bool   ok = false;         // false = その波長で位相を決められない寸法がある等
    double position = 0.0;     // レンズ: 光軸上で最も強い位置 [µm]、偏向: 最も強い方向 [°]
                               // (x 方向の角度。sin = 方向余弦)、
                               // 渦光: 輪の角度 [°] (軸から、正)
    // 斜め入射では波長が変わると全体の向きも変わる。レンズ: 焦点の横ずれ [µm]、
    // 渦光: 輪の中心の方向 [°]、偏向: 0 (position に含まれる)
    double shift = 0.0;
    // y 方向の同じずれ (入射面が x 方向なら 0)。偏向は y 方向の角度 [°]
    double shiftY = 0.0;
    double peak = 0.0;         // そこの強度 (その波長で理想的に設計した場合 = 1)
};
QVector<MetaSpectralPoint> metaDesignSpectrum(const MetaDesignSpec &s, const MetaDesign &d,
                                              const QVector<MetaSpectralLibrary> &libs);

// 層 (1 始まり) の材質 1 の屈折率。分散があればその周波数の値を使う (カーネルの
// layerEps と同じ式)。無損失の誘電体 (ε > 0、虚部 0) でなければ 0。
double rcwaLosslessIndex(const OpticalOpts &o, int layer, double freqHz);

// 偏向の 1 周期分 (x 方向に N 個並ぶスーパーセル)。角度は周期 N·p に収まる値
// (n sinθ = n_i sinθ_i ± λ/(N p)) へ丸める。order = 光を送る回折次数 (+1 / −1)。
// 入射光が y 方向にも傾いていると y 方向にも長い周期が要るので BadSpec にする。
struct MetaSteeringCell {
    MetaDesignError error = MetaDesignError::None;
    QVector<double> sizes_nm;
    double angle_deg = 0.0;        // 丸めた後の角度
    int    order = 1;
    double efficiency = 0.0;       // 局所周期近似の見積り
    // 構造が曲げる向き (45° の倍数)。1 周期は必ず x 方向に並べ、代わりに入射面を
    // φ − azimuth へ回して解く (4 回対称の構造が前提)。偏向では 0
    double azimuth_deg = 0.0;
    // 格子の対角に並べた 1 周期 (45°, 135°, …)。対角の列は p/√2 おきなので、
    // 周期は構造の数 × p/√2 になる
    bool diagonal() const;
    double span() const;           // 1 周期の長さ / p
};
MetaSteeringCell designSteeringCell(const MetaDesignSpec &s, const MetaPhaseLibrary &lib);

// スーパーセルを o の RCWA 設定へ反映する (0 = 成功、1 = 寸法、2 = 層、
// 3 = 他の層を繰り返せない)。
// 横に N 倍長い周期で同じ細かさを保つよう、Nx と格子も N 倍にする。
// diagonal = 格子の対角に並べる (長さ N·p/√2、幅 √2·p の長方形に、1 個おきに半周期
// ずれた N 個が入る)。N は偶数。矩形 (十字、他の層の縞も) は −45° 傾けて書く。
// 楕円だけは傾けて書けないので 3 を返す。
// 2D 格子の固有値問題の大きさ 2(2Nx+1)(2Ny+1)。計算時間はほぼ 3 乗で増え、
// kMetaCheckRate の機械で 3100 が 30 分程度になる。既定の次数 (11) の構造 3 個 = 3082 が入る。
constexpr int kMetaMaxCellMatrix = 3100;
int rcwaMatrixSize(const OpticalOpts &o);
// 単位セルの設定 o を横に n 個並べたときの大きさ (applyRcwaMetaSupercell の後の値)
int rcwaMetaCellMatrix(const OpticalOpts &o, int n, bool diagonal = false);
// 大きさが limit 以下に収まる最大の n (0 = 1 個でも超える)
int rcwaMetaMaxCells(const OpticalOpts &o, int limit, bool diagonal = false);
// 計算時間の見積り。時間 = rate × 大きさ³ とする。kMetaCheckRate は 4 コア機の
// 実測 2.5e-8〜3.3e-8 (大きさ 338〜3082、LAPACK と Eigen の両経路) の約 2 倍で、遅い PC の分の
// 余裕を見てある。大きさが kMetaRateMinMatrix 以上の計算が終わったらその機械の値に置き換える。
// 小さい計算は 3 乗に乗らない準備の時間が大半で、そこから見積もると 4 倍外れた。
constexpr double kMetaCheckRate = 6e-8;        // [s]
constexpr int    kMetaRateMinMatrix = 300;
// 縦横に同じ次数を使うとき、構造 n 個の 1 周期が limit 以下に収まる最大の次数
int rcwaMetaMaxHarmonics(int n, int limit);
// 位相ライブラリの点を同時に解く数。orcwa はスレッドを増やしてもほとんど速く
// ならないので、1 スレッドの実行を並べる。threads = 利用者の設定、cores = 論理コア数。
// メモリは 1 本あたり約 40 + 3.7e-4·大きさ² MB (実測) で、合計 4 GB までに抑える。
int metaParallelRuns(int matrix, int threads, int cores);
// 並べたときに 1 点が遅くなる割合 (4 コアで 4 本の実測 1.0〜1.35)
constexpr double kMetaParallelLoss = 1.3;
// 同時に解く計算の残り時間 [s]。ages = 計算中の各点の経過、queued = 未着手の点数、
// each = 1 点の時間
double metaSweepRemaining(QVector<double> ages, int queued, double each);
// 重さの違う計算の残り時間 [s]。running / ages = 計算中の大きさと経過 [s]、queued =
// 未着手の大きさ (始める順)。空いた所から順に始めるとみなす
double metaCheckRemaining(const QVector<int> &running, const QVector<double> &ages,
                          const QVector<int> &queued, double rate);
int applyRcwaMetaSupercell(OpticalOpts &o, int layer, const QVector<double> &sizes_nm,
                           bool diagonal = false);

// レンズの厳密な検証 (grating averaging)。半径 r の付近は角度 atan(r/f) の偏向と
// みなせるので、いくつかの角度の偏向の 1 周期を orcwa で解き、設計した方向への
// 透過を開口の面積で平均する。隣の構造との結合が入る。直線偏光では方位によって
// 偏向の面に対し TE にも TM にもなるので、両者の平均を使う (垂直入射・4 回対称の
// 構造が前提)。
//   返り値: 縁より急な角度から順に最大 3 個。空 = 縁の角度でも 1 周期が
//   maxCells 個を超える。2 個目以降は maxExtra 個以下のものだけ。
// diagonal = 格子の対角 (45°) に並べた 1 周期 (下の metaAveragedEfficiency で使う)
QVector<MetaSteeringCell> metaLensCells(const MetaDesignSpec &s, const MetaPhaseLibrary &lib,
                                        int maxCells, int maxExtra, bool diagonal = false);
// samples = (sinθ, 透過率)。θ → 0 では axis (局所周期近似の見積り。寸法が場所で
// 変わらない極限なので厳密) につなぐ。試料より急な角度は端の値で代用する。
double metaLensEfficiency(const MetaDesignSpec &s, double axis, QVector<QPointF> samples);
double metaLensEdgeSin(const MetaDesignSpec &s);      // 縁の sinθ (出射側の媒質中)

// 渦光の同じ検証。半径 r の付近は円周方向への偏向 (n sinθ = |ℓ|λ/(2πr)) と
// みなせる。レンズと逆に内側ほど急で、縁では 1 周期が長すぎて解けないのが普通
// なので、解けるうちで最も緩い角度と見積り (θ → 0) の間を直線でつなぐ。位相の
// 折り返しは 1 周期に 1 か所なので、その損失は sinθ に比例する。
//   返り値: 緩い (N が大きい) 順に最大 3 個。空 = 縁でも 1 周期が構造 3 個に
//   満たない (または伝搬しない)、もしくは解ける大きさの 1 周期が無い
QVector<MetaSteeringCell> metaVortexCells(const MetaDesignSpec &s, const MetaPhaseLibrary &lib,
                                          int maxCells, int maxExtra, bool diagonal = false);
// 1 周期が構造 n 個になる半径より内側が開口に占める面積の割合 (0〜1)
double metaVortexShare(const MetaDesignSpec &s, double n);
// samples = (sinθ, 透過率)。解いた最も急な角度より内側は、向きを決められないので
// 透過 0 と数える (控えめな側)。
double metaVortexEfficiency(const MetaDesignSpec &s, double axis, QVector<QPointF> samples);

// 垂直入射のレンズ・渦光の効率。cells = 縦横の向きの 1 周期と、あれば対角のもの、
// t = それぞれの透過 (TE と TM の平均)。曲げる向きは全方位に一様に散らばり、45° ごとに
// cos² でつなぐと縦横と対角の重みは半分ずつになるので、両者の平均を返す。対角が
// 無ければ縦横だけの値 (縦横より対角の透過が低いことが多く、高めに出る)。
double metaAveragedEfficiency(const MetaDesignSpec &s, double axis,
                              const QVector<MetaSteeringCell> &cells, const QVector<double> &t);

// 斜め入射でのレンズ・渦光の検証。構造が与える位相の傾き G = n ŝ − n_i ŝ_i (ŝ は
// 進む向きの面内成分、k0 = 1 の単位) は大きさも向きも場所で変わる。格子に沿う
// 4 方向 (±x, ±y) は 1 周期が 1 列で済むので厳密に解き、間の方位は Gx²/G², Gy²/G²
// の重みでつなぐ (垂直入射では TE と TM の平均になり、上の方法と一致する)。|G| → 0
// は局所周期近似の見積りにつなぐ。入射面が x か y 方向なら、鏡像の向きは 1 つで済む。
// maxDiagonal > 0 なら格子の対角 (45° の 4 方向) も解き、45° ごとに cos² でつなぐ。
// 対角の透過は縦横より低いことが多く、縦横だけでつなぐと高めに出る (間の向きを
// 直接解いた 40 例と比べて平均 +4.9 ポイント。対角を足すと +2.1)。
//   返り値: 向きごとに急な順。空 = 解ける大きさの 1 周期が無い、または斜めでない
QVector<MetaSteeringCell> metaObliqueCells(const MetaDesignSpec &s, const MetaPhaseLibrary &lib,
                                           int maxCells, int maxExtra, int maxDiagonal = 0,
                                           int maxDiagonalExtra = 0);
struct MetaObliqueCheck {
    double efficiency = 0.0;       // 開口の平均
    // 開口に占める割合: 緩くて解けず見積りとの間をつないだ所、急で端の値を使った所、
    // 1 周期が構造 3 個に満たない (または伝搬しない) ので透過 0 と数えた所 (渦光の中心)
    double gentle = 0.0, steep = 0.0, center = 0.0;
    // 対角の値を使うべきなのに、解いていないので縦横の値で代用した重み
    double axesOnly = 0.0;
};
// t = cells と 1:1 の、設計した次数への透過
MetaObliqueCheck metaObliqueEfficiency(const MetaDesignSpec &s, double axis,
                                       const QVector<MetaSteeringCell> &cells,
                                       const QVector<double> &t);

// 垂直入射の渦光で、解いた値のない所の割合 (gentle / steep / center)。縦横と対角は
// 解けた範囲が違うので、それぞれ数えて平均する
MetaObliqueCheck metaVortexGaps(const MetaDesignSpec &s, const QVector<MetaSteeringCell> &cells);

// 配置を GDS の多角形にする (図形 = ε1 の領域。円は面積の等しい正 32 角形)。
GdsLibrary metaDesignToGds(const MetaDesign &d, int metaShape, double crossW_nm);

} // namespace ofd
