// CircuitSolversTab.h — 回路系電磁解析タブ (circuit-solvers.jsx CircuitSolversTab 相当)。
// FDTD (主ソルバ) を補完する回路抽出用ソルバ PEEC / FEM 準静的 / FEM 波動 を選び、
//   モデル/ポート → 抽出設定 → SPICE連成 → 結果 のサブタブで一連の流れを扱う。
//
//   - ポート定義表は `Project::circuitPorts()` のビュー。編集はモデルへ書き戻し、
//     .ofdx ("circuit.ports") に保存される。「抽出実行」は OpenPEEC / OpenFEM を
//     QProcess で起動する。
//   - SPICE 連成ページは外部の回路図から出したネットリスト (.cir/.sp) を読み
//     (io/SpiceNetlist)、R/L/C を **`.ofd` の `load` 行としてプロジェクトへ
//     追加**できる。配置 (方向・座標) は利用者が表で与える — ネットリストは
//     位置を持たないので、GUI が座標を推測して捏造してはいけない。
//   - 結果ページは **抽出結果ではない**: PEEC/FEM 抽出が未実装なので寄生
//     パラメータは存在しない。代わりに利用者が入力した集中定数 RLC の
//     |Z(f)| を解析式 (em/LumpedRlc) で表示する (プロジェクトに .ofd の
//     load 行があれば、その値でフォームを初期化する)。
#pragma once
#include "../kernel/WorkDirLock.h"
#include <QFont>
#include <QMap>
#include <QScrollArea>

#include <vector>

#include "../em/LumpedRlc.h"
#include "../io/PcbBoard.h"
#include "../io/PcbPeec.h"
#include "../io/SpiceDeck.h"
#include "../io/SpiceNetlist.h"

class QCheckBox;
class QComboBox;
class QPlainTextEdit;
class QProcess;
class QPushButton;
class QLabel;
class QLineEdit;
class QListWidget;
class QStackedWidget;
class QTableWidget;
class QTableWidgetItem;
class QTabWidget;

namespace ofd {

class MiniPlot;
class Project;

class CircuitSolversTab : public QScrollArea {
    Q_OBJECT
public:
    explicit CircuitSolversTab(Project *project, QWidget *parent = nullptr);

    // 基板を読んでネットの一覧を出す (.kicad_pcb 1 つ、または Gerber 一式)。
    // 読めたらプロジェクトにも記録し、端子の表は空のポート 1 行から始める
    bool loadBoard(const QStringList &paths);
    // 基板から PEEC で直接抽出するときの端子の行を足す (パッド名は "U1.3")
    void addBoardTerminal(PcbTerminalPair::Kind kind = PcbTerminalPair::Port,
                          const QString &padA = QString(),
                          const QString &padB = QString(), double ohm = 50);
    // プロジェクトに記録された基板と端子を画面へ戻す (タブを開いたときに呼ぶ)
    void restoreBoard();
    // SPICE の入力を組み立てる (実行・書き出し・テスト用)
    SpiceDeck spiceDeck(PeecInsert insert, const QString &out);
    PcbPeecInput boardPeecInput() const;    // 表と抽出設定 → .peec

protected:
    void showEvent(QShowEvent *e) override;

private slots:
    void solverChanged(int index);      // ソルバ切替 → 説明文・抽出ページ・推定時間
    void refresh();                     // model → widgets (ポート表 / RLC 初期値)
    void refreshPorts();                // model → ポート表のみ
    void applyExtract();                // PEEC ページ → Project::circuit()
    void refreshExtract();              // Project::circuit() → PEEC ページ
    void onPortItemChanged(QTableWidgetItem *item);   // ポート表 → model
    void updateResults();               // 集中定数モデル → 結果表 + |Z| 曲線
    void exportSpiceSubckt();           // 集中定数モデル → SPICE .subckt
    void exportTouchstone1p();          // 集中定数モデル → Touchstone .s1p (S11)

private:
    // 抽出実行 (OpenPEEC / OpenFEM を QProcess で起動する)。
    // 入力生成 → 起動 → zin.csv の読み取り → 結果表示 まで。
    em::RlcModel rlcModelFromUi() const;   // UI の 3 欄 → 集中定数モデル
    void runExtraction();
    bool readBoard(const QStringList &paths);   // ファイル → 画面 (記録はしない)
    void storeTerminals();                  // 端子の表 → Project
    void saveResultFile(const QString &file, const QString &filter);
    void fillLoadValues(const em::RlcModel &m);
    QWidget *buildSpiceRun();
    void refreshSpice();                    // Project → 画面 (等価回路のポートも読む)
    void applySpice();                      // 画面 → Project
    void runSpice();
    void startSpice();                      // 列の先頭を ngspice で解く
    void showSpice();                       // 結果の表とグラフ
    QString circuitRunDir() const;
    void fitExtracted();                    // 選んだポートの Zin → R・L・C の欄
    void placeFdtdLoads();                  // 欄の値 → Project の load 行
    void runBoardExtraction();              // 基板の導体網を直接解く
    // 入力を作業フォルダへ書いてカーネルを起動する (kind: 0 = PEEC, 他 = FEM)
    void startExtraction(int kind, const QString &text, const QString &base,
                         int conductors, int ports, const QStringList &warnings);
    void onExtractionFinished(int exitCode);
    void showZinCsv(const QString &path);
    void showFemLog(const QString &path);

    QWidget *buildModelPage();          // モデル/ポート
    QWidget *buildExtractPage();        // 抽出設定 (+ FDTD連成)
    QWidget *buildSpicePage();          // SPICE連成
    QWidget *buildResultsPage();        // 結果 (集中定数モデルの |Z|)
    QWidget *buildPeecPage();
    // SPICE ネットリストの取込 (パスが変わったら読み直す)
    void browseNetlist();
    void loadNetlist(const QString &path);
    void addBoardGeometry();    // 選んだネット → Project::geometries()
    void addNetlistLoads();     // 表の選択行 → Project::loads()
    QWidget *buildFemqPage();
    QWidget *buildFemwPage();

    Project        *m_p;
    bool            m_updating = false; // refresh 中の再入ガード
    QFont           m_mono;             // ネット名/基準名の等幅フォント

    QComboBox      *m_solver;           // PEEC / FEM 準静的 / FEM 波動
    QLabel         *m_solverDesc;
    QTabWidget     *m_tabs;

    // 基板の取込
    PcbBoard     m_board;
    QStringList  m_boardPaths;
    bool         m_boardStale = false;            // プロジェクトが替わり、読み直しが要る
    QLineEdit   *m_boardFile = nullptr, *m_boardStep = nullptr;
    QWidget     *m_boardStack = nullptr;          // Gerber の層構成の入力
    QLineEdit   *m_boardThick = nullptr, *m_boardCopper = nullptr;
    QLineEdit   *m_boardEpsr = nullptr, *m_boardTand = nullptr;
    QLabel      *m_boardStatus = nullptr, *m_boardResult = nullptr;
    QListWidget *m_boardNets = nullptr;
    QCheckBox   *m_boardDiel = nullptr, *m_boardVias = nullptr;
    QCheckBox   *m_boardFlat = nullptr;
    QPushButton *m_boardAdd = nullptr;
    QWidget      *m_boardPeec = nullptr;           // 直接抽出 (パッドのある基板だけ)
    QTableWidget *m_boardPairs = nullptr;
    QLabel       *m_boardPeecStatus = nullptr;

    QStackedWidget *m_extractStack;     // ソルバ別の抽出設定
    // PEEC ページの入力 → Project::circuit() (CircuitIO が読む値そのもの)
    QLineEdit *m_peecMesh = nullptr;    // 導体分割幅 [mm]
    QCheckBox *m_peecCp = nullptr;      // 部分容量 Cp   → peecCapacitance
    QCheckBox *m_peecR = nullptr;       // 抵抗 (表皮効果) → peecSkinEffect
    QCheckBox *m_peecRpeec = nullptr;   // 遅延 PEEC      → peecRetardation
    QCheckBox *m_peecQuasi = nullptr;   // 準静的 (= 遅延なし。rPEEC と排他)
    QLineEdit *m_peecFmin = nullptr;    // 周波数範囲 [MHz]
    QLineEdit *m_peecFmax = nullptr;
    QLineEdit *m_peecFdiv = nullptr;    // 分割数
    // FEM ページ (準静的 / 渦電流) → CircuitOpts::femAnalysis / 周波数
    QCheckBox *m_femqRlgc = nullptr;    // RLGC → analysis に R を足す
    QLineEdit *m_femwFmin = nullptr;    // 周波数範囲 [GHz] (下端 = 動作周波数)
    QLineEdit *m_femwFmax = nullptr;
    QLabel         *m_estimate;         // 推定計算時間
    QPushButton    *m_runExtract = nullptr;
    QPushButton    *m_stopExtract = nullptr;
    QCheckBox      *m_peecSpice = nullptr;   // SPICE 等価回路も書く
    QWidget        *m_zinExtra = nullptr;    // 結果のグラフと保存ボタン
    // FDTD の負荷として置く (抽出結果を直列 RLC に当てはめた値)
    QMap<QString, std::vector<em::ZSample>> m_zin;   // ポート → Zin(f)
    QComboBox      *m_loadPort = nullptr, *m_loadDir = nullptr;
    QLineEdit      *m_loadRlc[3] = {}, *m_loadPos[3] = {};
    QLabel         *m_loadFit = nullptr, *m_loadStatus = nullptr;
    MiniPlot       *m_rPlot = nullptr, *m_lPlot = nullptr;
    QPushButton    *m_saveSnp = nullptr, *m_saveCir = nullptr;
    QString         m_snpFile;               // 結果の Touchstone (絶対パス)
    int             m_runKind = 0;      // 実行中のカーネル (0 = PEEC)
    bool            m_stopped = false;  // 利用者が中止した
    QLabel         *m_extractStatus = nullptr;
    QPlainTextEdit *m_extractLog = nullptr;
    QTableWidget   *m_zinTable = nullptr;    // zin.csv (周波数 × Rin/Xin)
    QProcess       *m_proc = nullptr;
    // SPICE の実行
    QCheckBox      *m_spInsert = nullptr, *m_spCompare = nullptr;
    QCheckBox      *m_spTran = nullptr, *m_spAc = nullptr;
    QLineEdit      *m_spEdit[6] = {};        // 刻み, 終了, 点/桁, f0, f1, 節点
    QTableWidget   *m_spPorts = nullptr, *m_spTable = nullptr;
    QLabel         *m_spStatus = nullptr, *m_spPeec = nullptr;
    MiniPlot       *m_spTranPlot = nullptr, *m_spAcPlot = nullptr;
    QPushButton    *m_spRun = nullptr, *m_spStop = nullptr;
    QProcess       *m_spProc = nullptr;
    QStringList     m_spQueue, m_spDone;     // 解く入力 / 解けた入力 (拡張子なし)
    QStringList     m_spProbes;              // 実行したときの節点
    QString         m_spDir;
    WorkDirLock     m_spLock;      // ngspice と抽出は並べて動かしてよい
    WorkDirLock     m_runLock;
    QString         m_runDir;

    QTableWidget   *m_portTable;

    // SPICE 連成: ネットリスト取込
    QLineEdit      *m_netFile = nullptr;
    QLabel         *m_netStatus = nullptr;
    QTableWidget   *m_netTable = nullptr;
    QPushButton    *m_netAdd = nullptr;
    SpiceNetlist    m_netlist;          // 読み込み済みの内容

    // 結果ページ: 集中定数モデルの入力と表示
    QComboBox      *m_rlcTopology = nullptr;   // 直列 / 並列
    QLineEdit      *m_rlcR = nullptr;          // R [Ω]
    QLineEdit      *m_rlcL = nullptr;          // L [nH]
    QLineEdit      *m_rlcC = nullptr;          // C [pF]
    QLabel         *m_rlcSource = nullptr;     // 初期値の出所 (load 行 / 既定)
    QLabel         *m_resonance = nullptr;     // LC 共振 f0
    QTableWidget   *m_resultTable;
    MiniPlot       *m_zPlot;
};

} // namespace ofd
