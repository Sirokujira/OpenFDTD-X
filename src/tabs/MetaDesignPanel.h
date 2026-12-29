// MetaDesignPanel.h — メタサーフェスの位相設計 (位相ライブラリの下に置く)。
//
// 計算済みの位相ライブラリから、レンズ / 偏向 / 渦光の目標位相に合わせて場所ごとの
// 寸法を割り当て (core/MetaDesign)、CSV / GDS へ書き出す。偏向だけは 1 周期分を
// スーパーセルとして orcwa で解き、狙った回折次数へ行く光の割合を確かめられる。
#pragma once
#include <QElapsedTimer>
#include "../core/MetaDesign.h"
#include "../io/RcwaEfficiency.h"
#include "../kernel/Runner.h"
#include "../kernel/WorkDirLock.h"

#include <QWidget>

class QLabel;
class QLineEdit;
class QPushButton;
class QSpinBox;
class QTableWidget;

class QTimer;

namespace ofd {

class MiniPlot;
class Project;

// ライブラリを計算したときの条件。設計は今の画面の値ではなくこれを使う
// (計算後に周期や層を変えても、ライブラリと食い違わない)。
struct MetaLibraryContext {
    bool    valid = false;
    double  period_nm = 0.0;
    double  exitIndex = 0.0;       // 表示中の波長での値。0 = 決められない
    QVector<MetaSpectralLibrary> spectrum;   // 計算した全波長 (表示中の偏波)
    double  theta_deg = 0.0;
    double  phi_deg = 0.0;
    bool    incidentOk = true;     // 入射側が無損失の誘電体
    double  incident = 0.0;        // 表示中の波長での n_i sinθ_i cosφ_i
    double  incidentY = 0.0;       // 同 n_i sinθ_i sinφ_i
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
    void startVerify();
    // 検証の 1 周期を同時に解く実行の 1 つ分。at = m_order の何番目か (< 0 = 空き)
    struct Slot {
        Runner       *runner = nullptr;
        int           at = -1;
        QString       dir;
        QElapsedTimer time;
        bool          badShape = false;   // orcwa が形状の行を断った
    };
    void addSlot();
    void fillSlots();              // 空きのある分だけ次の 1 周期を始める
    void startCell(int slot);
    void onCellFinished(int slot, bool ok);
    void abortCells();             // 残りを止める (理由は m_stopped / m_discard / m_retry / m_failText)
    bool aborting() const { return m_stopped || m_discard || m_retry || !m_failText.isEmpty(); }
    void finishIfIdle();           // 全部止まったら結果か理由を出す
    void showAveraged();           // レンズ・渦光 (角度の違う結果の平均)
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
    // 配置を変えずに他の波長で使ったときの性能 (波長が 2 点以上のとき)
    QLabel       *m_specNote;
    QTableWidget *m_specTable;

    QVector<Slot> m_slots;
    int      m_parallel = 1;       // 同時に解く数
    WorkDirLock m_dirLock;         // 検証のフォルダー (各 1 周期はその下で解く)
    // 解く 1 周期 (偏向は 1 個、レンズと渦光は角度の違う数個) と、終わった分の結果
    QVector<MetaSteeringCell> m_cells;
    QVector<double> m_cellT;       // レンズ・渦光: 設計した次数への透過 (TE と TM の平均)
    // 解く順。1 つずつなら軽い順 (残り時間を早く見積もる)、同時に解くなら重い順
    // (重い計算が最後に 1 つだけ残らない)
    QVector<int> m_order;
    QVector<int> m_sizes;          // その順の固有値問題の大きさ
    int      m_next = 0;           // 次に始める m_order の番号
    int      m_done = 0;           // 終わった数
    rcwa::Orders m_steer;          // 偏向の結果
    QString  m_failText;           // 失敗の理由 (空 = 失敗していない)
    QTimer  *m_tick = nullptr;     // 経過と残り時間の表示を更新する
    QElapsedTimer m_total;
    double   m_rate = 0.0;         // この機械での実測 (0 = まだ無い)
    int      m_rateParallel = 0;   // m_rate を測ったときに同時に解いていた数
    void     showSteering();
    void     showProgress();
    bool     m_busy = false;       // 検証中 (次の計算を始めるまでの間も含む)
    bool     m_stopped = false;
    bool     m_noTurned = false;   // orcwa が傾いた矩形を読めず、縦横だけで解き直した
    bool     m_retry = false;      // 止めたあと、縦横だけで始め直す
    bool     m_discard = false;    // 条件が変わったので検証の結果を捨てる
};

} // namespace ofd
