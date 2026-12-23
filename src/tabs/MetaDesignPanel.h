// MetaDesignPanel.h — メタサーフェスの位相設計 (位相ライブラリの下に置く)。
//
// 計算済みの位相ライブラリから、レンズ / 偏向 / 渦光の目標位相に合わせて場所ごとの
// 寸法を割り当て (core/MetaDesign)、CSV / GDS へ書き出す。偏向だけは 1 周期分を
// スーパーセルとして orcwa で解き、狙った回折次数へ行く光の割合を確かめられる。
#pragma once
#include "../core/MetaDesign.h"
#include "../kernel/Runner.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;

namespace ofd {

class MiniPlot;
class Project;

// ライブラリを計算したときの条件。設計は今の画面の値ではなくこれを使う
// (計算後に周期や層を変えても、ライブラリと食い違わない)。
struct MetaLibraryContext {
    bool    valid = false;
    double  period_nm = 0.0;
    double  exitIndex = 0.0;       // 0 = 出射側の屈折率を決められない
    double  theta_deg = 0.0;
    int     shape = 0;
    double  crossW_nm = 0.0;
    int     layer = 2;
    QString basePath;              // 掃引の元になった .ofd
    QString workDir;               // 検証の計算を置く場所
    // 表示中の波長・偏波
    double  freqHz = 0.0;
    bool    te = true;
};

class MetaDesignPanel : public QWidget {
    Q_OBJECT
public:
    explicit MetaDesignPanel(Project *project, QWidget *parent = nullptr);

    void setLibrary(const MetaPhaseLibrary &lib, const MetaLibraryContext &ctx);
    void clearLibrary();
    void setKind(int metaPhase);   // 0 = レンズ 1 = 偏向 2 = 渦光
    void setRunConfig(const RunConfig &cfg) { m_runCfg = cfg; }
    void apply();
    void refresh();
    const MetaDesign &design() const { return m_design; }

signals:
    void edited();
    void logLine(const QString &line);

private:
    MetaDesignSpec spec() const;
    void compute();
    void invalidate();             // 条件が変わった → 前の設計を消す
    void updateButtons();
    void exportCsv();
    void exportGds();
    void verifyOrStop();
    void onVerified(bool ok);
    void setStatus(QLabel *l, const QString &text, bool bad);
    static QString errorText(MetaDesignError e);

    Project *m_p;
    int      m_kind = 0;
    RunConfig m_runCfg;
    MetaPhaseLibrary   m_lib;
    MetaLibraryContext m_ctx;
    MetaDesign         m_design;

    QLineEdit *m_aperture, *m_focal, *m_angle;
    QSpinBox  *m_charge;
    QWidget   *m_focalRow, *m_angleRow, *m_chargeRow;
    QPushButton *m_run, *m_csv, *m_gds, *m_verify;
    QLabel    *m_status, *m_verifyStatus;
    MiniPlot  *m_phasePlot, *m_sizePlot;
    // 出た光の強度分布 (焦点面 / 遠方) と、レンズの光軸上の強度
    QLabel    *m_fieldStatus;
    MiniPlot  *m_fieldPlot, *m_axialPlot;
    void showField(const MetaDesignSpec &s);

    Runner  *m_runner = nullptr;
    Project *m_work = nullptr;     // 検証用の複製
    MetaSteeringCell m_cell;
    bool     m_stopped = false;
    bool     m_discard = false;    // 条件が変わったので検証の結果を捨てる
};

} // namespace ofd
