// test_acoustic_runner.cpp — AcousticRunner × モックソルバーの統合テスト。
// C++17 / Qt6 Core (Qt 依存テストのため音響コアの C++14 縛りの対象外)。
//
// 使い方: ofdx_test_acoustic_runner <mock_acoustic_solver のパス>
// (CTest は $<TARGET_FILE:ofdx_mock_acoustic_solver> を渡す)
//
// 検証経路 (ADR-0007): AcousticRunner 起動 → stdout "progress a/b" 解析 →
// 出力契約検証 → rirReady(rir.wav) → WavReader → RirAnalyzer で
// T30 ≈ 0.8 s (モックの公称 RT)。イベントループ待ちは QSignalSpy 相当を
// QEventLoop + タイムアウトで手書きする。
#include <QCoreApplication>
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QFile>
#include <QTemporaryDir>
#include <QTimer>

#include <cstdio>
#include <utility>
#include <vector>

#include "../../src/acoustics/core/RirAnalyzer.h"
#include "../../src/acoustics/io/WavReader.h"
#include "../../src/kernel/AcousticRunner.h"
#include "test_common.h"

using namespace ofd;
using namespace ofd::acoustics;

namespace {

// QSignalSpy 相当: シグナルを記録し、finished まで (または timeout まで)
// イベントループを回す。
struct RunObserver {
    bool startedSeen = false;
    bool finishedSeen = false;
    bool finishedOk = false;
    bool timedOut = false;
    QString rirPath;
    QStringList log;
    int lastStep = -1;
    int lastTotal = -1;
    int progressCount = 0;
};

RunObserver runAndWait(const AcousticRunConfig &cfg, int timeoutMs = 30000) {
    AcousticRunner runner;
    RunObserver obs;
    QEventLoop loop;

    QObject::connect(&runner, &AcousticRunner::started,
                     [&]() { obs.startedSeen = true; });
    QObject::connect(&runner, &AcousticRunner::logLine,
                     [&](const QString &line) { obs.log << line; });
    QObject::connect(&runner, &AcousticRunner::progress,
                     [&](int step, int total) {
                         obs.lastStep = step;
                         obs.lastTotal = total;
                         ++obs.progressCount;
                     });
    QObject::connect(&runner, &AcousticRunner::rirReady,
                     [&](const QString &path) { obs.rirPath = path; });
    QObject::connect(&runner, &AcousticRunner::finished, [&](bool ok) {
        obs.finishedSeen = true;
        obs.finishedOk = ok;
        loop.quit();
    });

    runner.start(cfg);
    if (!obs.finishedSeen) { // 失敗経路では start() 内で同期発火する
        QTimer timer;
        timer.setSingleShot(true);
        QObject::connect(&timer, &QTimer::timeout, [&]() {
            obs.timedOut = true;
            loop.quit();
        });
        timer.start(timeoutMs);
        loop.exec();
    }
    return obs;
}

} // namespace

int main(int argc, char **argv) {
    QCoreApplication app(argc, argv);
    if (argc < 2) {
        std::printf("usage: %s <mock_acoustic_solver>\n", argv[0]);
        return 2;
    }
    const QString mockPath = QFileInfo(QString::fromLocal8Bit(argv[1]))
                                 .absoluteFilePath();
    CHECK(QFileInfo::exists(mockPath));

    // 環境からの干渉を防ぐ (探索順①のオーバーライドを既定で無効化)
    qunsetenv("OFDX_ACOUSTIC_SOLVER");
    qunsetenv("OPENFDTD_ACOUSTICS_HOME");

    // ── 正常系: モックを起動 → 契約検証 → RIR 分析 (T30 ≈ 0.8 s) ──
    {
        QTemporaryDir tmp;
        CHECK(tmp.isValid());

        AcousticRunConfig cfg;
        cfg.backend = AcousticBackend::ExternalFDTD;
        cfg.executable = mockPath;
        cfg.workingDir = tmp.path();
        cfg.threads = 2;

        const RunObserver obs = runAndWait(cfg);
        CHECK(!obs.timedOut);
        CHECK(obs.startedSeen);
        CHECK(obs.finishedSeen);
        CHECK(obs.finishedOk);

        // 進捗: "progress a/b" が (a,b) にパースされ 10/10 で終わる
        CHECK(obs.progressCount >= 1);
        CHECK(obs.lastStep == 10);
        CHECK(obs.lastTotal == 10);

        // rirReady のパスに rir.wav が実在する
        CHECK(!obs.rirPath.isEmpty());
        CHECK(QFileInfo::exists(obs.rirPath));
        CHECK(QFileInfo(obs.rirPath).fileName() == QStringLiteral("rir.wav"));

        // 出力契約の残りのファイルも作業ディレクトリに揃っている
        const QDir wd(tmp.path());
        CHECK(QFileInfo::exists(wd.absoluteFilePath("metadata.json")));
        CHECK(QFileInfo::exists(wd.absoluteFilePath("metrics.json")));
        CHECK(QFileInfo::exists(wd.absoluteFilePath("solver.log")));

        // WavReader → RirAnalyzer (実測 RIR と同一パイプライン)
        AcousticResult<AudioBuffer> wav =
            readWavFile(obs.rirPath.toStdString());
        CHECK(wav.success());
        if (wav.success()) {
            const AudioBuffer &buf = wav.value();
            CHECK(buf.sampleRateHz == 48000.0);
            CHECK(buf.channelCount() == 1);
            CHECK(buf.sampleCount() > 0);

            RirAnalyzerConfig acfg;
            acfg.bandSet = BandSet::FullBandOnly;
            RirAnalyzer analyzer(acfg);
            AcousticResult<RirAnalysisResult> r = analyzer.analyze(buf, 0);
            CHECK(r.success());
            if (r.success()) {
                const RirAnalysisResult &res = r.value();
                CHECK(res.directSound.found);
                CHECK(res.bands.size() == 1);
                if (res.bands.size() == 1) {
                    const MetricValue &t30 = res.bands[0].metrics.t30;
                    CHECK(t30.valid);
                    if (t30.valid) {
                        // モックの公称 RT = 0.8 s → T30 は 0.8 ± 0.2 s
                        CHECK_NEAR(t30.value, 0.8, 0.2);
                        std::printf("  mock RIR: T30 = %.4f s "
                                    "(nominal 0.8 s)\n", t30.value);
                    }
                }
            }
        }
    }

    // ── 異常系: 実行ファイルが解決できない → finished(false) + 理由ログ ──
    {
        QTemporaryDir tmp;
        AcousticRunConfig cfg;
        cfg.backend = AcousticBackend::ExternalFDTD;
        cfg.executable = tmp.path() + "/no_such_solver";
        cfg.workingDir = tmp.path();

        const RunObserver obs = runAndWait(cfg, 5000);
        CHECK(obs.finishedSeen);
        CHECK(!obs.finishedOk);
        CHECK(obs.rirPath.isEmpty());
        CHECK(!obs.log.filter(QStringLiteral("not found")).isEmpty());
    }

    // ── 異常系: 外部プロセスを起動しない backend → finished(false) ──
    {
        QTemporaryDir tmp;
        AcousticRunConfig cfg;
        cfg.backend = AcousticBackend::MeasuredRir;
        cfg.executable = mockPath;
        cfg.workingDir = tmp.path();

        const RunObserver obs = runAndWait(cfg, 5000);
        CHECK(obs.finishedSeen);
        CHECK(!obs.finishedOk);
        CHECK(!obs.startedSeen);
    }

    // ── 三角形メッシュの室 (ADR-0019) ──
    // 新しいソルバーは room_mesh を書く → 採用。古いソルバーはキーを読み飛ばして
    // 室を囲む箱を計算し、0 で終わる → 採用しない (rirReady を出さない)
    {
        QTemporaryDir tmp;
        const QString input = tmp.filePath("hall.ofd");
        for (const auto &e : { std::pair<QString, QByteArray>
                 { input, "OpenFDTD 4 3\nend\n" },
                 { input + "x", "{ \"acoustic\": { \"room\": { \"mesh\": {\n"
                                "  \"parts\": [ { \"role\": 4, \"triangles\":"
                                " [ 0, 2, 1, 10, 2, 3 ] },\n    { \"triangles\":"
                                " [ 0, 1, 3 ] } ] } } } }\n" } }) {
            QFile f(e.first);
            CHECK(f.open(QIODevice::WriteOnly) && f.write(e.second) > 0);
        }
        AcousticRunConfig cfg;
        cfg.executable = mockPath;
        cfg.workingDir = tmp.path();
        cfg.inputFile = input;
        cfg.roomMesh = true;
        const auto run = [&](bool old, bool mesh) {
            AcousticRunner runner;
            bool ok = false, ready = false;
            QEventLoop loop;
            if (old) qputenv("OFDX_MOCK_OLD_SOLVER", "1");
            QObject::connect(&runner, &AcousticRunner::rirReady,
                             [&](const QString &) { ready = true; });
            QObject::connect(&runner, &AcousticRunner::finished, [&](bool r) {
                ok = r;
                loop.quit();
            });
            QTimer::singleShot(30000, &loop, &QEventLoop::quit);
            cfg.roomMesh = mesh;
            runner.start(cfg);
            loop.exec();
            qunsetenv("OFDX_MOCK_OLD_SOLVER");
            CHECK(ok == ready && runner.roomMeshIgnored() == !ok);
            return ok;
        };
        CHECK(run(false, true));
        QFile meta(tmp.filePath("metadata.json"));
        CHECK(meta.open(QIODevice::ReadOnly)
              && meta.readAll().contains("\"triangles\": 3 "));
        CHECK(!run(true, true));
        CHECK(run(true, false));           // メッシュの室でなければ従来どおり
    }

    // ── 解決順①: $OFDX_ACOUSTIC_SOLVER によるオーバーライド ──
    {
        QTemporaryDir tmp;
        qputenv("OFDX_ACOUSTIC_SOLVER", mockPath.toLocal8Bit());

        AcousticRunConfig cfg;
        cfg.backend = AcousticBackend::ExternalGeometric;
        cfg.executable.clear(); // 明示指定なし → 環境変数で解決される
        cfg.workingDir = tmp.path();

        const RunObserver obs = runAndWait(cfg);
        qunsetenv("OFDX_ACOUSTIC_SOLVER");
        CHECK(!obs.timedOut);
        CHECK(obs.finishedSeen);
        CHECK(obs.finishedOk);
        CHECK(!obs.rirPath.isEmpty());
    }

    // ── ハイブリッド実行の解決 (resolveSolverForHybrid) ──
    // バックエンドを区別しない上書き ($OFDX_ACOUSTIC_SOLVER / カーネルパス
    // 設定) をそのまま使うと、FDTD と幾何音響の**両方に同じバイナリ**を
    // 渡してしまう。名前が一致するときだけ採用することを確認する。
    {
        QTemporaryDir home;
        CHECK(home.isValid());
        // 名前だけ用意した実行可能ファイル 2 本 (起動はしない)
        const QString fdtdName =
#ifdef Q_OS_WIN
            QStringLiteral("ofdx_acoustic_fdtd.exe");
#else
            QStringLiteral("ofdx_acoustic_fdtd");
#endif
        const QString gaName =
#ifdef Q_OS_WIN
            QStringLiteral("ofdx_acoustic_ga.exe");
#else
            QStringLiteral("ofdx_acoustic_ga");
#endif
        for (const QString &n : { fdtdName, gaName }) {
            QFile f(QDir(home.path()).absoluteFilePath(n));
            CHECK(f.open(QIODevice::WriteOnly));
            f.write("#!/bin/sh\n");
            f.close();
            f.setPermissions(QFile::ReadOwner | QFile::WriteOwner |
                             QFile::ExeOwner);
        }
        qputenv("OPENFDTD_ACOUSTICS_HOME", home.path().toLocal8Bit());

        // 名前による解決: 幾何音響は ofdx_acoustic_ga を見つける
        const QString ga =
            AcousticRunner::resolveSolverByName(AcousticBackend::ExternalGeometric);
        const QString fd =
            AcousticRunner::resolveSolverByName(AcousticBackend::ExternalFDTD);
        CHECK(QFileInfo(ga).fileName() == gaName);
        CHECK(QFileInfo(fd).fileName() == fdtdName);

        // 上書きが FDTD を指していても、幾何音響の解決は名前で行う
        qputenv("OFDX_ACOUSTIC_SOLVER",
                QDir(home.path()).absoluteFilePath(fdtdName).toLocal8Bit());
        CHECK(QFileInfo(AcousticRunner::resolveSolverForHybrid(
                            AcousticBackend::ExternalGeometric))
                  .fileName() == gaName);
        // FDTD 側は名前が一致するので上書きがそのまま採用される
        CHECK(QFileInfo(AcousticRunner::resolveSolverForHybrid(
                            AcousticBackend::ExternalFDTD))
                  .fileName() == fdtdName);
        // 上書きが FDTD を指していて $OPENFDTD_ACOUSTICS_HOME が無くても、
        // **上書きの隣**にある幾何音響を見つける (カーネルパス設定は 1 個
        // しか持てないので「2 本を同じ場所に置いて片方を指定」が自然)
        qunsetenv("OPENFDTD_ACOUSTICS_HOME");
        CHECK(QFileInfo(AcousticRunner::resolveSolverForHybrid(
                            AcousticBackend::ExternalGeometric))
                  .fileName() == gaName);
        // 逆向き (幾何音響を指定 → FDTD をその隣から見つける) も同じ
        qputenv("OFDX_ACOUSTIC_SOLVER",
                QDir(home.path()).absoluteFilePath(gaName).toLocal8Bit());
        CHECK(QFileInfo(AcousticRunner::resolveSolverForHybrid(
                            AcousticBackend::ExternalFDTD))
                  .fileName() == fdtdName);
        qputenv("OPENFDTD_ACOUSTICS_HOME", home.path().toLocal8Bit());
        qputenv("OFDX_ACOUSTIC_SOLVER",
                QDir(home.path()).absoluteFilePath(fdtdName).toLocal8Bit());

        // 単発実行の従来経路は上書きを無条件に採用する (挙動を変えない)
        AcousticRunConfig geo;
        geo.backend = AcousticBackend::ExternalGeometric;
        CHECK(QFileInfo(AcousticRunner::resolveSolver(geo)).fileName() ==
              fdtdName);
        qunsetenv("OFDX_ACOUSTIC_SOLVER");
        qunsetenv("OPENFDTD_ACOUSTICS_HOME");
    }

    // 別の実行が使用中のフォルダーでは始めず、終われば使える
    {
        QTemporaryDir dir;
        AcousticRunConfig cfg;
        cfg.backend = AcousticBackend::ExternalFDTD;
        cfg.executable = mockPath;
        cfg.workingDir = dir.path();
        {
            WorkDirLock other;
            CHECK(other.acquire(dir.path()));
            const RunObserver obs = runAndWait(cfg);
            CHECK(!obs.startedSeen);
            CHECK(!obs.finishedOk);
            CHECK(!QFileInfo::exists(dir.filePath("rir.wav")));
        }
        CHECK(runAndWait(cfg).finishedOk);
        WorkDirLock after;
        CHECK(after.acquire(dir.path()));
    }

    return testutil::summary("test_acoustic_runner");
}
