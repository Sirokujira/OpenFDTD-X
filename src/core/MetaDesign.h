// MetaDesign.h — メタサーフェスの位相設計 (場所ごとの寸法の割り当て)。
//
// 目標の位相分布 φ(x, y) を周期 p の正方格子の各点で求め、位相ライブラリ
// (core/MetaPhase) から寸法を選ぶ。時間規約は exp(-iωt)、出射側の屈折率を n、
// k = 2πn/λ として
//   レンズ : φ = k (f − √(r² + f²))      (光軸上の距離 f に集光)
//   偏向   : φ = k sinθ · x              (出射側の媒質中で +x へ角度 θ)
//   渦光   : φ = ℓ · atan2(y, x)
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
};

struct MetaSite {
    double x_nm = 0.0, y_nm = 0.0;
    double size_nm = 0.0;
    double target_deg = 0.0;       // 目標位相 (一様なずれ offset を含まない)
    double phase_deg = 0.0;        // 選んだ寸法の透過位相 − offset
    double t0 = 0.0;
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
    double step_deg = 0.0;         // 隣どうしの目標位相の差の最大 (渦光は 0)
    QString toCsv() const;         // x_nm,y_nm,size_nm,target_deg,phase_deg,T0
};

double metaTargetPhase_deg(const MetaDesignSpec &s, double x_nm, double y_nm);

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
    double  focus_um = 0.0;           // レンズ: 光軸上で最も強い位置
    double  center = 0.0;             // 渦光: 軸上の強度 (暗いほどよい)
};
MetaField metaDesignField(const MetaDesignSpec &s, const MetaDesign &d);

// 偏向の 1 周期分 (x 方向に N 個並ぶスーパーセル)。角度は周期 N·p に収まる値
// (sinθ = λ/(n N p)) へ丸める。order = 光を送る回折次数 (+1 / −1)。
struct MetaSteeringCell {
    MetaDesignError error = MetaDesignError::None;
    QVector<double> sizes_nm;
    double angle_deg = 0.0;        // 丸めた後の角度
    int    order = 1;
    double efficiency = 0.0;       // 局所周期近似の見積り
};
MetaSteeringCell designSteeringCell(const MetaDesignSpec &s, const MetaPhaseLibrary &lib);

// スーパーセルを o の RCWA 設定へ反映する (0 = 成功、1 = 寸法、2 = 層、
// 3 = 他の層を繰り返せない)。
// 横に N 倍長い周期で同じ細かさを保つよう、Nx と格子も N 倍にする。
int applyRcwaMetaSupercell(OpticalOpts &o, int layer, const QVector<double> &sizes_nm);

// 配置を GDS の多角形にする (図形 = ε1 の領域。円は面積の等しい正 32 角形)。
GdsLibrary metaDesignToGds(const MetaDesign &d, int metaShape, double crossW_nm);

} // namespace ofd
