// AcousticRunner.h — drives the external acoustic solver as a subprocess.
//
// 既存 Runner (ofd/orcwa/obpm) とは分離した音響専用ランナー (ADR-0007
// Decision 1)。連携は QProcess 疎結合:
//   solver <working_dir> [<input_file>]
// ソルバーは作業ディレクトリに出力契約ファイル一式を書き出す:
//   metadata.json (必須) / rir.wav (必須) / metrics.json (任意) /
//   solver.log (必須)  — docs/adr/0007-acoustic-solver-contract.md
// 進捗は stdout の "progress a/b" 行を解析する。
//
// バイナリ探索順 (ADR-0007 Decision 3): cfg.executable (明示指定、最優先)
// → $OFDX_ACOUSTIC_SOLVER (絶対パス直接指定 — CI/開発オーバーライド)
// → $OPENFDTD_ACOUSTICS_HOME 配下 → アプリ実行ディレクトリ kernel/
// → PATH。見つからなければ起動せず finished(false)。
#pragma once
#include "WorkDirLock.h"
#include <QObject>
#include <QProcess>
#include <QString>
#include <QStringList>

namespace ofd {

// RIR の取得元 5 値 (ADR-0007 Decision 2)。`.ofdx` に
// opera_analysis.solver.backend (int, 同順) で永続化されるため、
// 値の並び替え・挿入は禁止 (追加は末尾のみ)。
// 外部プロセスを起動するのは ExternalFDTD / ExternalGeometric のみ。
enum class AcousticBackend {
    None,               // RIR 取得なし (統計推定のみ)
    MeasuredRir,        // 実測 RIR (RirAnalysisTab の従来経路)
    Statistical,        // 統計モデルからの合成 RIR
    ExternalFDTD,       // 外部音響 FDTD ソルバー
    ExternalGeometric   // 外部幾何音響 (レイトレース系) ソルバー
};

struct AcousticRunConfig {
    AcousticBackend backend = AcousticBackend::ExternalFDTD;
    QString executable;      // ソルバーバイナリの明示パス (空 = 自動解決)
    QString workingDir;      // 出力契約ファイルの置き場 (空 = 一時ディレクトリ)
    QString inputFile;       // ソルバーへ渡す入力ファイル (任意)
    QString outputRirFile;   // 期待する RIR ファイル名 (空 = "rir.wav")
    int     threads   = 4;   // OpenMP threads (OMP_NUM_THREADS)
    int     processes = 1;   // >1 で mpiexec -n <processes> 経由で起動
    // 入力の室が三角形メッシュ (.ofdx acoustic.room.mesh — ADR-0019)。この
    // キーを知らないソルバーは室を囲む箱を黙って計算するので、metadata.json に
    // room_mesh が無い結果は採用しない
    bool    roomMesh = false;
};

class AcousticRunner : public QObject {
    Q_OBJECT
public:
    explicit AcousticRunner(QObject *parent = nullptr);
    ~AcousticRunner() override;

    bool isRunning() const;
    QString workingDir() const { return m_cfg.workingDir; }
    // 直前の実行が、メッシュの室を読まないソルバーだったために失敗したか
    bool roomMeshIgnored() const { return m_roomMeshIgnored; }
    // 直前の実行が solver.log に書いた注意 ("warning:" の行)。正常終了のときだけ
    QStringList warnings() const { return m_warnings; }

    // ソルバーを解決して起動する。失敗は logLine + finished(false) で通知。
    void start(const AcousticRunConfig &cfg);
    void stop();
    // 入力を書く前に計算フォルダーを占有する (使用中なら false)。start() は
    // 占有済みならそのまま使う。ハイブリッドは 2 段を通して親フォルダーを持つ。
    bool reserve(const QString &dir) { return !isRunning() && m_dirLock.acquire(dir); }
    void unreserve() { if (!isRunning()) m_dirLock.release(); }

    // 探索順どおりに実在するバイナリの絶対パスを返す。見つからなければ空。
    static QString resolveSolver(const AcousticRunConfig &cfg);
    // 名前だけで探す (② $OPENFDTD_ACOUSTICS_HOME → ③ kernel/ → ④ PATH)。
    // 幾何音響は ofdx_acoustic_ga → ofdx_acoustic_geom (旧称) の順に見る。
    static QString resolveSolverByName(AcousticBackend backend);
    // ハイブリッド実行用。バックエンドを区別しない上書き設定は、ファイル名が
    // そのバックエンドの候補と一致するときだけ採用する (FDTD 用の指定で
    // 幾何音響を起動してしまう事故を防ぐ)。
    static QString resolveSolverForHybrid(AcousticBackend backend);

    // 外部音響ソルバーの既定パス (GUI の「カーネルパスの設定」で保存する
    // グローバル設定)。プロジェクト側 (.ofdx solver.executable) が空のときに
    // 使う — 他のカーネル (Runner::kernelDirSetting) と同じ位置づけ。
    // ディレクトリではなく実行ファイルのパスを保持する (探索名が
    // バックエンドで変わるため)。
    static QString solverPathSetting();
    static void    setSolverPathSetting(const QString &path);

signals:
    void started();
    void logLine(const QString &line);     // forwarded stdout/stderr
    void progress(int step, int total);    // parsed from "progress a/b" lines
    void rirReady(const QString &path);    // 契約検証後の rir.wav 絶対パス
    void finished(bool ok);

private slots:
    void onReadyRead();
    void onFinished(int exitCode, QProcess::ExitStatus status);

private:
    void fail(const QString &reason);      // logLine + finished(false)

    void finish(bool ok);                  // finished を出して計算フォルダーを放す

    WorkDirLock       m_dirLock;
    QProcess         *m_proc = nullptr;
    AcousticRunConfig m_cfg;
    bool              m_roomMeshIgnored = false;
    QStringList       m_warnings;
};

} // namespace ofd
