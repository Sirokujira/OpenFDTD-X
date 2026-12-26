// MetaPhasePanel.h — メタサーフェスの位相ライブラリ (光タブのメタサーフェス節の中)。
//
// 単位セルの寸法 (円の直径 / 十字の腕の長さ) を振って orcwa を 1 点ずつ走らせ
// (kernel/SweepRunner の MetaSize)、寸法 → 0 次透過率と透過位相の表・図・CSV を
// 作る (core/MetaPhase)。場所ごとに寸法を割り当てる位相設計そのものは行わない。
#pragma once
#include "../core/MetaPhase.h"
#include "../core/Project.h"
#include "../kernel/Runner.h"
#include "MetaDesignPanel.h"

#include <QWidget>
#include <functional>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

namespace ofd {

class MiniPlot;
class Project;
class SweepRunner;

class MetaPhasePanel : public QWidget {
    Q_OBJECT
public:
    explicit MetaPhasePanel(Project *project, QWidget *parent = nullptr);

    // 実行前に編集中の値をモデルへ取り込み、対象層 (1 始まり) を返す関数
    void setPrepare(std::function<int()> f) { m_prepare = std::move(f); }
    void setRunConfig(const RunConfig &cfg) { m_runCfg = cfg; }

    void apply();        // widgets → model (掃引範囲)
    void refresh();      // model → widgets
    void clearResults(); // 別のプロジェクトを開いたとき

    // 実行できない理由 (空 = 実行できる)
    QString blockReason(int layer) const;

signals:
    void edited();
    void sweepLog(const QString &line);
    // 表示中のライブラリが変わった (ctx.valid = false なら無くなった)
    void libraryChanged(const MetaPhaseLibrary &lib, const MetaLibraryContext &ctx);

private:
    void startOrStop();
    void onFinished();
    void rebuild();      // 波長・偏波の選択 → 表と図
    void exportCsv();
    void setStatus(const QString &text, bool bad);

    Project     *m_p;
    SweepRunner *m_sweeper = nullptr;
    RunConfig    m_runCfg;
    std::function<int()> m_prepare;

    QLineEdit   *m_from, *m_to;
    QSpinBox    *m_points;
    QPushButton *m_run, *m_csv;
    QComboBox   *m_freq, *m_pol;
    QLabel      *m_status;
    QTableWidget *m_table;
    MiniPlot    *m_phasePlot, *m_tPlot;
    QWidget     *m_result;

    QVector<MetaPhaseRun> m_runs;
    MetaPhaseLibrary      m_lib;
    MetaLibraryContext m_ctx;             // 計算したときの条件
    OpticalOpts m_opts;                   // 計算したときの層と分散 (出射側の屈折率)
    double  m_phi = 0.0;                  // 計算に使った入射角 φ (θ は m_ctx)
    bool    m_stopped = false;            // 利用者が中止した
    QString m_note;                       // 計算開始時の注意 (ε の食い違い)
};

} // namespace ofd
