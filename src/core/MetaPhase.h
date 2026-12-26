// MetaPhase.h — メタサーフェスの位相ライブラリ (寸法 → 0 次透過率と透過位相)。
//
// 周期配列の単位セルの寸法だけを振って orcwa で解いた結果 (点ごとの
// rcwa_amplitudes.csv / rcwa_orders.csv) から、0 次透過光の位相を寸法の順に並べる。
//
// 位相は入射と同じ偏波の成分 (TE / TM) の偏角で、時間規約は exp(-iωt)
// (光路が長いほど増える)。基準面は最後の界面。寸法を振っても基準面は動かない
// ので、寸法どうしの**差**がそのまま位相設計に使える。
#pragma once
#include "../io/RcwaEfficiency.h"

#include <QString>
#include <QVector>

namespace ofd {

struct MetaPhasePoint {
    double size_nm = 0.0;
    bool   ok = false;         // false = 解けていない / 0 次が透過しない
    double t0 = 0.0;           // 0 次の透過率 (電力)
    double phase_deg = 0.0;    // 展開済み (寸法の順に連続)
    // t0 のうち入射と同じ偏波の割合。入射面が構造の対称面でないと 1 未満になる
    double copol = 1.0;
};

struct MetaPhaseLibrary {
    QVector<MetaPhasePoint> points;
    int    validCount() const;
    double coverage_deg() const;   // 展開した位相の最大 − 最小
    // 隣り合う有効点の位相差の最大。180° に近いと、どちら向きに回ったのか
    // 決められず展開が信用できない (寸法の刻みが粗い)。
    double maxStep_deg() const;
    double minT0() const;          // 有効点が無ければ 0
    QString toCsv() const;         // size_nm,status,T0,phase_deg
};

struct MetaPhaseRun {
    double           size_nm = 0.0;
    rcwa::Amplitudes amps;
    rcwa::Orders     orders;
};

// runs は寸法の昇順。freqHz に一致する行 (相対 1e-6) だけを使う。
// theta / phi は計算に使った入射角 [deg] (偏波の向きを決める)。
MetaPhaseLibrary buildMetaPhaseLibrary(const QVector<MetaPhaseRun> &runs,
                                       double freqHz, bool te,
                                       double theta_deg, double phi_deg);

} // namespace ofd
