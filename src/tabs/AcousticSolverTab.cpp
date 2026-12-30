// AcousticSolverTab.cpp
#include "AcousticSolverTab.h"
#include "../kernel/ScratchDir.h"
#include "../core/Project.h"
#include "../core/AcousticPreflight.h"
#include "../core/RoomFill.h"
#include "../acoustics/core/HybridRir.h"
#include "../acoustics/io/WavWriter.h"
#include "../acoustics/qt/QtAcousticAdapter.h"
#include "../io/OfdIO.h"
#include "../widgets/SectionBox.h"
#include "../I18n.h"
#include "TabHelpers.h"

#include <algorithm>
#include <memory>
#include <QJsonArray>
#include <QJsonDocument>

#include <cmath>
#include <QCheckBox>
#include <QThread>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QFileDialog>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QStandardItemModel>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace ofd;
using namespace ofd::tabhelp;

// ── タブ固有語彙 (acs_) — file-local 登録 ───────────────────────────────────
namespace {
const bool s_i18n = [] {
    // ── ハイブリッド RIR 合成 ──────────────────────────────────────────────
    I18n::reg("acs_sec_hybrid",
        "ハイブリッド RIR 合成 (低域 = FDTD + 高域 = 幾何音響)",
        "Hybrid RIR (low band = FDTD + high band = geometrical acoustics)");
    I18n::reg("acs_hy_note",
        "音響 FDTD の有効帯域は格子分解能で決まります (fmax = c/(10·dx) — "
        "dx = 0.5 m なら 69 Hz)。歌声の可聴化に要る 4 kHz は FDTD 単独では"
        "セル数が現実的でないため、低域を FDTD、高域を幾何音響が担う合成を"
        "行います。「▶▶ ハイブリッド実行」は音響 FDTD (ofdx_acoustic_fdtd) と"
        "幾何音響 (ofdx_acoustic_ga) を順に起動し、合成して可聴化の RIR まで"
        "設定します (2 つのバイナリは GUI に同梱していないので、"
        "$OPENFDTD_ACOUSTICS_HOME / PATH かカーネルパスの設定で位置を教えて"
        "ください)。合成では FDTD 側の音源パルス (ガウシアン微分) の逆フィルタ"
        "と遅延 t0 の除去、fs 合わせ、クロスオーバー帯でのレベル整合を"
        "自動で行います。クロスオーバーは両ソルバーの申告帯域 "
        "(FDTD の fmax と幾何音響の Schroeder 周波数) の重なりから決めます。"
        "片側だけ作り直したいときは「① 低域だけ実行」「② 高域だけ実行」を"
        "使ってください (その欄だけ更新し、合成は行いません)。",
        "An acoustic FDTD's usable band is set by the grid "
        "(fmax = c/(10·dx) — only 69 Hz at dx = 0.5 m). Reaching the 4 kHz a "
        "singing-voice auralization needs is not feasible with FDTD alone, so "
        "the low band comes from FDTD and the high band from geometrical "
        "acoustics. This panel implements the combining side: supply the "
        "high band from geometrical acoustics. \"Run hybrid\" launches the "
        "acoustic FDTD (ofdx_acoustic_fdtd) and the geometric solver "
        "(ofdx_acoustic_ga) in sequence, combines them and sets the "
        "auralization RIR (neither binary ships with the GUI — point at them "
        "with $OPENFDTD_ACOUSTICS_HOME / PATH or Tools -> Kernel paths). "
        "Combining deconvolves the FDTD source pulse (Gaussian derivative), "
        "removes its t0 delay, matches the sample rates and levels, and picks "
        "the crossover from the bands both solvers declare (the FDTD fmax and "
        "the geometric Schroeder frequency). To redo just one side, use "
        "\"(1) Run the low band only\" / \"(2) Run the high band only\" — they "
        "fill that field and stop, without combining.");
    I18n::reg("acs_hy_low", "低域 RIR (FDTD)", "Low-band RIR (FDTD)");
    I18n::reg("acs_hy_low_ph",
              "ソルバー実行結果の rir.wav (metadata.json が隣にあると精度が上がる)",
              "rir.wav from a solver run (a sibling metadata.json improves it)");
    I18n::reg("acs_hy_high", "高域 RIR (幾何音響)",
              "High-band RIR (geometrical)");
    I18n::reg("acs_hy_high_ph", "幾何音響ソルバーが出力した RIR WAV",
              "RIR WAV produced by a geometric acoustics solver");
    I18n::reg("acs_hy_out", "出力 RIR", "Output RIR");
    I18n::reg("acs_hy_out_ph", "合成した RIR の保存先 WAV",
              "Where to write the combined RIR");
    I18n::reg("acs_hy_filter", "WAV ファイル (*.wav)", "WAV files (*.wav)");
    I18n::reg("acs_hy_cross", "クロスオーバー [Hz]", "Crossover [Hz]");
    I18n::reg("acs_hy_cross_ph", "自動", "auto");
    I18n::reg("acs_hy_cross_note",
        "空欄なら metadata.json の source.fmax_hz (FDTD の有効帯域上限) を使う",
        "empty = use source.fmax_hz from metadata.json (the FDTD valid band)");
    I18n::reg("acs_hy_runlow", "① 低域だけ実行 (FDTD)",
              "(1) Run the low band only (FDTD)");
    I18n::reg("acs_hy_runhigh", "② 高域だけ実行 (幾何音響)",
              "(2) Run the high band only (geometric)");
    I18n::reg("acs_hy_runlow_tip",
        "音響 FDTD だけを実行して「低域 RIR」欄に入れます "
        "(合成は行いません)。\n%1",
        "Runs only the acoustic FDTD and fills the low-band field "
        "(does not combine).\n%1");
    I18n::reg("acs_hy_runhigh_tip",
        "幾何音響ソルバーだけを実行して「高域 RIR」欄に入れます "
        "(合成は行いません)。\n%1",
        "Runs only the geometric solver and fills the high-band field "
        "(does not combine).\n%1");
    I18n::reg("acs_hy_stage_done", "%1 の実行が完了しました — %2",
              "%1 finished — %2");
    I18n::reg("acs_hy_runall",
              "▶▶ ハイブリッド実行 (FDTD → 幾何音響 → 合成)",
              "▶▶ Run hybrid (FDTD → geometric → combine)");
    I18n::reg("acs_hy_runall_tip",
        "2 つのソルバーを順に起動し、結果を合成して可聴化の RIR に設定します。\n"
        "低域: %1\n高域: %2",
        "Runs both solvers in sequence, combines the results and sets the "
        "auralization RIR.\nLow: %1\nHigh: %2");
    I18n::reg("acs_hy_missing_solver",
        "%1 が見つかりません。ツール → カーネルパスの設定 か "
        "$OPENFDTD_ACOUSTICS_HOME / PATH に置いてください "
        "(幾何音響は ofdx_acoustic_ga)。",
        "%1 was not found. Put it on $OPENFDTD_ACOUSTICS_HOME / PATH or set "
        "it in Tools → Kernel paths (the geometric solver is "
        "ofdx_acoustic_ga).");
    I18n::reg("acs_hy_solver_fdtd", "音響 FDTD ソルバー (ofdx_acoustic_fdtd)",
              "the acoustic FDTD solver (ofdx_acoustic_fdtd)");
    I18n::reg("acs_hy_solver_ga", "幾何音響ソルバー (ofdx_acoustic_ga)",
              "the geometric solver (ofdx_acoustic_ga)");
    I18n::reg("acs_hy_phase_fdtd", "① 低域 (音響 FDTD) を実行: %1",
              "(1) Low band — running the acoustic FDTD solver: %1");
    I18n::reg("acs_hy_phase_ga", "② 高域 (幾何音響) を実行: %1",
              "(2) High band — running the geometric solver: %1");
    I18n::reg("acs_hy_phase_fdtd_ng", "① 低域 (音響 FDTD) が失敗しました",
              "(1) the acoustic FDTD run failed");
    I18n::reg("acs_hy_phase_ga_ng", "② 高域 (幾何音響) が失敗しました",
              "(2) the geometric run failed");
    I18n::reg("acs_hy_no_rir",
        "ソルバーは終了しましたが RIR が受け取れませんでした",
        "the solvers finished but no RIR was received");
    I18n::reg("acs_hy_run", "▶ 合成する", "▶ Combine");
    I18n::reg("acs_hy_assign", "合成結果を可聴化の RIR に設定",
              "Use the result as the auralization RIR");
    I18n::reg("acs_hy_need_low", "低域 RIR (FDTD) のファイルを指定してください",
              "Choose the low-band (FDTD) RIR file");
    I18n::reg("acs_hy_need_high",
        "高域 RIR (幾何音響) がありません。「② 高域だけ実行 (幾何音響)」を"
        "押すか、📁 参照… で ofdx_acoustic_ga の出力を選んでください "
        "(「▶▶ ハイブリッド実行」なら両方まとめて作ります)",
        "No high-band (geometrical) RIR. Press \"(2) Run the high band only\", "
        "or browse to an ofdx_acoustic_ga output (\"Run hybrid\" makes both "
        "at once)");
    I18n::reg("acs_hy_no_cross",
        "クロスオーバーが決まりません: 数値を入力するか、低域 RIR の隣に "
        "metadata.json (source.fmax_hz を含む) を置いてください。",
        "Cannot determine the crossover: enter a value, or place a "
        "metadata.json (with source.fmax_hz) next to the low-band RIR.");
    I18n::reg("acs_hy_done", "完了 — 出力: %1 (クロスオーバー %2 Hz, fs %3 Hz)",
              "Done — output: %1 (crossover %2 Hz, fs %3 Hz)");
    I18n::reg("acs_hy_detail",
        "低域に適用したレベル整合 %1 dB / 音源パルスの逆フィルタ %2 / "
        "クロスオーバー FIR %3 タップ (線形位相・相補対なので時間原点は不変)",
        "Level match applied to the low band %1 dB / source deconvolution %2 "
        "/ crossover FIR %3 taps (linear-phase complementary pair — the time "
        "origin is preserved)");
    I18n::reg("acs_hy_deconv_yes", "実施", "applied");
    I18n::reg("acs_hy_deconv_no", "なし (metadata なし)",
              "not applied (no metadata)");
    I18n::reg("acs_hy_absorb_off",
        "⚠ 角度依存吸音がオフです。同じ吸音率を、FDTD は垂直入射の値 (斜めは"
        "それより吸う)、幾何音響は全ての角度で同じ値として使うため、低域と"
        "高域で残響の減り方が揃いません (例: 吸音率 0.1 の 10 × 8 × 5 m の室で"
        "残響時間 1.2 秒と 2.0 秒)。上の「角度依存吸音」をオンにして 2 本とも"
        "計算し直すと揃います。",
        "⚠ Angle-dependent absorption is off. FDTD uses the absorption "
        "coefficient as the normal-incidence value (absorbing more at oblique "
        "angles) while the geometric solver uses it at every angle, so the low "
        "and high bands decay differently (e.g. 1.2 s vs 2.0 s in a "
        "10 x 8 x 5 m room with alpha = 0.1). Turn on \"Angle-dependent "
        "absorption\" above and rerun both solvers to make them consistent.");
    I18n::reg("acs_hy_absorb_mixed",
        "⚠ 2 本の RIR で角度依存吸音の設定が違います (低域と高域で壁の吸音が"
        "食い違います)。同じ設定で計算し直してください。",
        "⚠ The two RIRs were computed with different angle-dependent absorption "
        "settings, so the walls differ between the low and high bands. Rerun "
        "them with the same setting.");
    I18n::reg("acs_hy_building", "合成しています…", "Combining…");
    I18n::reg("acs_hy_stale",
              "合成の途中で入力かプロジェクトが変わったので、結果を使いませんでした。もう一度実行してください。",
              "The inputs or the project changed while combining, so the result was not "
              "used. Run it again.");
    I18n::reg("acs_warn_count", "⚠ ソルバーからの注意が %1 件あります (実行ログの warning の行)",
              "⚠ The solver gave %1 warning(s) (see the warning lines in the run log)");
    I18n::reg("acs_hy_failed", "合成に失敗しました: %1",
              "Combining failed: %1");

    I18n::reg("acs_sec_backend",
        "外部音響ソルバー連携 (実装: AcousticRunner — QProcess 疎結合)",
        "External acoustic solver (AcousticRunner — loosely-coupled QProcess)");
    I18n::reg("acs_backend", "RIRの取得元", "RIR source");
    I18n::reg("acs_b_none", "None — RIR取得なし (統計推定のみ)",
              "None — no RIR (statistical estimate only)");
    I18n::reg("acs_b_measured", "MeasuredRir — 実測RIR (実測RIR分析タブの従来経路)",
              "MeasuredRir — measured RIR (RIR analysis tab)");
    I18n::reg("acs_b_stat", "Statistical — 統計モデルからの合成RIR",
              "Statistical — synthetic RIR from statistical model");
    I18n::reg("acs_b_fdtd", "ExternalFDTD — 外部音響FDTDソルバー",
              "ExternalFDTD — external acoustic FDTD solver");
    I18n::reg("acs_b_geo", "ExternalGeometric — 外部幾何音響 (レイトレース系)",
              "ExternalGeometric — external geometric acoustics (ray tracing)");
    I18n::reg("acs_backend_note",
        "▸ 外部プロセスを起動するのは ExternalFDTD / ExternalGeometric のみ。"
        "`.ofdx` に opera_analysis.solver.backend (int) で永続化。",
        "▸ Only ExternalFDTD / ExternalGeometric launch an external process. "
        "Persisted to .ofdx as opera_analysis.solver.backend (int).");
    // ExternalFDTD の正体の明確化 (ADR-0004): ofd (電磁 FDTD) の流用ではなく
    // 音響専用の外部ソルバー。計算ボタン (ofd) とは別物であることを明示する
    I18n::reg("acs_fdtd_note",
        "▸ ExternalFDTD は OpenFDTD (ofd, 電磁 FDTD) ではありません — "
        "ADR-0004 により音響 FDTD は音響専用の外部ソルバー "
        "(OpenAcoustics の ofdx_acoustic_fdtd。GUI には同梱していない) が"
        "担います。ExternalGeometric は同リポジトリの ofdx_acoustic_ga です。"
        "ツールバーの計算ボタン (ofd) は波動アナロジー表示用で、"
        "定量的な RIR はここからは得られません。",
        "▸ ExternalFDTD is NOT OpenFDTD (ofd, the electromagnetic FDTD) — "
        "per ADR-0004, acoustic FDTD is handled by a dedicated external "
        "acoustic solver (OpenAcoustics ofdx_acoustic_fdtd; not bundled with "
        "the GUI). ExternalGeometric is ofdx_acoustic_ga from the same "
        "repository. "
        "The toolbar Run button (ofd) is a wave-analogy display and yields "
        "no quantitative RIR.");
    I18n::reg("acs_launch", "起動形式", "Invocation");
    I18n::reg("acs_binary", "バイナリ", "Binary");
    I18n::reg("acs_binary_ph", "(空 = 自動解決)", "(empty = auto-resolve)");
    I18n::reg("acs_browse", "📁 参照…", "📁 Browse…");
    I18n::reg("acs_parallel", "並列", "Parallelism");
    I18n::reg("acs_threads", "threads", "threads");
    I18n::reg("acs_procs", "processes", "processes");
    I18n::reg("acs_procs_note", "(>1 で mpiexec -n)", "(>1 uses mpiexec -n)");
    I18n::reg("acs_multisrc",
        "複数音源: 全 feed を同時発火 (multi_source)",
        "Multi-source: fire all feeds simultaneously (multi_source)");
    I18n::reg("acs_multisrc_note",
        "オフ (既定) はソルバーが feed #1 のみ使用。オンで .ofdx に "
        "acoustic.multi_source を書き、FDTD / 幾何音響の両ソルバーが全 feed を"
        "強度 1・t = 0 で同時発火した重ね合わせを rir.wav に出す (ADR-0010)。"
        "feed ごとのゲイン・遅延・指向性は下の表で指定できる。",
        "Off (default): the solvers use feed #1 only. On: writes "
        "acoustic.multi_source to the .ofdx and both solvers (FDTD and "
        "geometric) emit the superposition of all feeds fired simultaneously "
        "at unit strength (ADR-0010). Per-feed gain, delay and directivity "
        "are set in the table below.");
    I18n::reg("acs_angledep",
        "角度依存吸音: 吸音率をランダム入射として扱う (angle_dependent_absorption)",
        "Angle-dependent absorption: treat alpha as random-incidence "
        "(angle_dependent_absorption)");
    I18n::reg("acs_angledep_note",
        "オフ (既定) は吸音表の α を垂直入射として R = √(1−α) を使う (従来動作)。"
        "オンで .ofdx に acoustic.angle_dependent_absorption を書き、FDTD / "
        "幾何音響の両ソルバーが α を残響室法のランダム入射吸音率として読み、"
        "Paris の式の逆解 ζ で局所反応境界を作る (斜入射の反射 R(θ) = "
        "(ζcosθ−1)/(ζcosθ+1)。垂直入射のまま使うと斜入射で吸音が二重に効く)。"
        "α > 0.951 は局所反応の上限としてクランプされ solver.log に warning が"
        "出る (ADR-0011)。",
        "Off (default): the solvers read alpha as normal incidence, "
        "R = sqrt(1-alpha) (previous behaviour). On: writes "
        "acoustic.angle_dependent_absorption to the .ofdx and both solvers "
        "(FDTD and geometric) read alpha as the random-incidence "
        "(reverberation-room) value, building a locally reacting boundary "
        "from the Paris-formula inverse zeta (oblique reflection R(theta) = "
        "(zeta cos - 1)/(zeta cos + 1); using alpha as normal incidence "
        "double-counts absorption at oblique angles). alpha above 0.951 is "
        "clamped to the locally reacting limit with a warning in solver.log "
        "(ADR-0011).");
    I18n::reg("acs_fdimp",
        "周波数依存インピーダンス: FDTD の境界を帯域内でバンド別に "
        "(frequency_dependent_impedance)",
        "Frequency-dependent impedance: per-band FDTD boundaries within the "
        "valid band (frequency_dependent_impedance)");
    I18n::reg("acs_fdimp_note",
        "オフ (既定) は FDTD が有効帯域内のバンドの α を平均した 1 値で境界を作る"
        "(従来動作)。オンで .ofdx に acoustic.frequency_dependent_impedance を"
        "書き、FDTD が境界を抵抗 + 質量 (高域ほど α が小さい) または抵抗 + 剛性"
        "(高域ほど α が大きい) の受動素子にして、帯域内の最低・最高バンドの中心で"
        "|R| = √(1−α) に合わせる (中間バンドは近似)。1 オクターブ半で α が急に"
        "変わる表 (例: 0.3 → 0.9) や角度依存吸音との併用は solver.log に warning を"
        "出して従来の境界に戻る。帯域内が 1 バンドだけの粗い格子 (dx > 0.19 m) では"
        "効かない。幾何音響はもともとバンド別なので影響しない (ADR-0015)。",
        "Off (default): the FDTD solver builds each boundary from the mean "
        "alpha of the in-band octaves (previous behaviour). On: writes "
        "acoustic.frequency_dependent_impedance to the .ofdx and the FDTD "
        "solver makes each boundary a passive resistance + mass (alpha "
        "falling with frequency) or resistance + stiffness (alpha rising), "
        "matching |R| = sqrt(1-alpha) at the lowest and highest in-band octave "
        "centres (bands in between are approximate). Tables that change too "
        "fast for one element (e.g. 0.3 -> 0.9 within an octave and a half) "
        "and the combination with angle-dependent absorption fall back to the "
        "previous boundary with a warning in solver.log. It has no effect on "
        "coarse grids with only one in-band octave (dx > 0.19 m). The "
        "geometric solver is already per-band and is unaffected (ADR-0015).");
    I18n::reg("acs_feeds", "feed ごとのゲイン・遅延・指向性",
              "Per-feed gain, delay and directivity");
    I18n::reg("acs_feeds_note",
        "既定 (ゲイン 1・遅延 0) のままなら .ofdx には何も書かない。"
        "変更すると acoustic.feeds を書き、両ソルバーが feed i を "
        "t = 遅延 に強度 ゲイン で発火する (ADR-0010 Decision 7)。"
        "複数音源がオフでも 1 行目は feed #1 に効く。負のゲインは極性反転。"
        "計算時間は最大遅延のぶん自動延長される。指向性と向きも同じ行に"
        "書く (ADR-0014 — 無指向のままなら何も書かない)。",
        "Left at the defaults (gain 1, delay 0) nothing is written to the "
        ".ofdx. Edited, it writes acoustic.feeds and both solvers fire feed i "
        "at t = delay with the given gain (ADR-0010 Decision 7). Row 1 "
        "applies to feed #1 even when multi-source is off. A negative gain "
        "inverts polarity. The solve duration is extended by the largest "
        "delay. Directivity and aim go in the same row (ADR-0014 — nothing "
        "is written while omni).");
    I18n::reg("acs_feeds_col_no", "feed", "Feed");
    I18n::reg("acs_feeds_col_pos", "位置 [m]", "Position [m]");
    I18n::reg("acs_feeds_col_gain", "ゲイン", "Gain");
    I18n::reg("acs_feeds_col_delay", "遅延 [ms]", "Delay [ms]");
    I18n::reg("acs_feeds_col_dir", "指向性", "Directivity");
    I18n::reg("acs_feeds_col_aim", "向き (aim) x, y, z", "Aim x, y, z");
    I18n::reg("acs_dir_omni", "無指向", "Omni");
    I18n::reg("acs_dir_subcardioid", "サブカーディオイド (a 0.7)",
              "Subcardioid (a 0.7)");
    I18n::reg("acs_dir_cardioid", "カーディオイド (a 0.5)", "Cardioid (a 0.5)");
    I18n::reg("acs_dir_supercardioid", "スーパーカーディオイド (a 0.366)",
              "Supercardioid (a 0.366)");
    I18n::reg("acs_dir_hypercardioid", "ハイパーカーディオイド (a 0.25)",
              "Hypercardioid (a 0.25)");
    I18n::reg("acs_dir_figure8", "8 の字 (a 0)", "Figure-8 (a 0)");
    I18n::reg("acs_dir_custom", "ファイルの値", "Value from file");
    I18n::reg("acs_dir_note",
        "音源の指向性 D(θ) = a + (1−a) cosθ (θ は向きからの角度、軸上の音圧は"
        "無指向と同じ — ADR-0014)。両ソルバーが同じ意味で読む (FDTD は単極 + "
        "力の双極子、幾何音響はバンド別に直接音・鏡像・レイへ)。背面ローブ "
        "(a < 0.5) は極性が反転する。「ファイルの値」は .ofdx に手書きされた "
        "数値・バンド別の配列で、別の項目を選ぶまでそのまま書き戻す。"
        "音源リスト (🎤 音源/WAV/指向性タブ) の「⚡ ソルバ波源へ反映」は、種類が"
        "カーディオイドの行を向きつきのカーディオイドとしてここへ書く。",
        "Source directivity D(θ) = a + (1−a) cosθ (θ from the aim; the "
        "on-axis pressure equals the omni source — ADR-0014). Both solvers read "
        "it the same way (FDTD: monopole + force dipole; geometric: per band on "
        "the direct sound, images and rays). Rear lobes (a < 0.5) invert "
        "polarity. “Value from file” is a hand-written number or per-band "
        "array in the .ofdx, written back unchanged until another item is "
        "chosen. “Apply to solver feeds” in the source list writes cardioid "
        "rows here as cardioid with their aim.");
    I18n::reg("acs_aim_note",
        "音源が向く方向 [x, y, z] (長さは無関係 — ソルバーが正規化する)。"
        "無指向以外では 0 でない向きが必要 (無いとソルバーが非零終了する)。"
        "無指向から切り替えたとき向きが 0 なら +X を入れる。",
        "Direction the source faces [x, y, z] (length does not matter — the "
        "solvers normalise it). Required (non-zero) unless omni; otherwise the "
        "solvers exit with an error. Switching from omni with a zero aim fills "
        "in +X.");
    I18n::reg("acs_feeds_none",
              "(.ofd に feed 行がありません)", "(no feed lines in the .ofd)");
    I18n::reg("acs_obs", "障害物の材質 (acoustic.obstacles)",
              "Obstacle materials (acoustic.obstacles)");
    I18n::reg("acs_obs_note",
        "geometry ごとの吸音率 α (125 Hz〜4 kHz)。「材質あり」をオンにした行だけ "
        ".ofdx の acoustic.obstacles に書かれ、FDTD / 幾何音響の両ソルバーが同じ"
        "材質を使う (FDTD は障害物と空気の界面を外壁と同じインピーダンス境界に、"
        "幾何音響は障害物の面の反射に使う)。オフの障害物は剛体。行は .ofd の "
        "geometry 行と 1 対 1 で、ジオメトリタブで行を挿入・削除すると番号が"
        "追随する。透過は扱わない (ADR-0012)。",
        "Absorption alpha per geometry (125 Hz to 4 kHz). Only rows with "
        "\"Material\" on are written to acoustic.obstacles in the .ofdx, and "
        "both solvers (FDTD and geometric) use the same material: FDTD makes "
        "the obstacle/air interface the same impedance boundary as the outer "
        "walls, the geometric solver uses it for reflections off the obstacle "
        "faces. Obstacles left off are rigid. Rows map 1:1 to the geometry "
        "lines of the .ofd and follow inserts/deletes in the Geometry tab. "
        "Transmission is not modelled (ADR-0012).");
    I18n::reg("acs_ga", "幾何音響ソルバーの設定 (acoustic.ga)",
              "Geometric solver settings (acoustic.ga)");
    I18n::reg("acs_ga_note",
        "ofdx_acoustic_ga だけが読む設定 (FDTD は acoustic.ga を読み飛ばす)。"
        "既定値のままの項目は .ofdx に書かない — 書かれた項目だけがソルバーの"
        "既定を上書きする。値域はソルバーと同じ (範囲外はソルバーが非零終了する)。"
        "ここに無い手書きのキー (acoustic.ga.obstacles、バンド別の scattering "
        "配列など) は保存しても消えない (ADR-0013)。",
        "Read by ofdx_acoustic_ga only (FDTD skips acoustic.ga). Items left at "
        "their defaults are not written to the .ofdx — only written items "
        "override the solver defaults. Ranges match the solver (out-of-range "
        "values make it exit with an error). Hand-written keys not shown here "
        "(acoustic.ga.obstacles, a per-band scattering array, ...) survive "
        "saving (ADR-0013).");
    I18n::reg("acs_ga_order", "鏡像法の次数", "Image-source order");
    I18n::reg("acs_ga_rays", "レイ本数", "Rays");
    I18n::reg("acs_ga_scatter", "散乱係数 (室の既定)", "Scattering (room default)");
    I18n::reg("acs_ga_scatter_array",
        ".ofdx にバンド別の配列が書かれている — ここでは編集しない (保存しても残る)",
        "The .ofdx holds a per-band array — not editable here (kept on save)");
    I18n::reg("acs_ga_air", "空気吸収 (ISO 9613-1)", "Air absorption (ISO 9613-1)");
    I18n::reg("acs_ga_diffr", "障害物の稜線の回折",
              "Edge diffraction at obstacles");
    I18n::reg("acs_ga_diffr_note",
        "オンで .ofdx に acoustic.ga.diffraction を書き、幾何音響ソルバーが"
        "障害物の稜線 (直方体・三角柱・角錐台) からの 1 次回折を Biot–Tolstoy–"
        "Medwin の厳密解 (剛な楔) で足す。影の側に回り込む音が出て、影の境界で"
        "音が途切れなくなる。稜線の前後に室の壁 (床など) で 1 回ずつ鏡面反射する"
        "経路も含む。別の障害物の平らな面 (舞台・反射板など) での反射も同じ。"
        "2 回以上の反射を含む回折・曲面の縁は扱わない。"
        "オフ (既定) は従来どおり回折なし (キーも書かない)。FDTD は波動方程式を"
        "解くので回折はもともと含む。",
        "On: writes acoustic.ga.diffraction to the .ofdx and the geometric "
        "solver adds first-order diffraction from obstacle edges (boxes, prisms, "
        "frustums) with the Biot-Tolstoy-Medwin solution for rigid wedges, so "
        "sound reaches into the shadow and does not cut off at the shadow "
        "boundary. Paths with one specular reflection on a room wall (e.g. the "
        "floor) or on a flat face of another obstacle (e.g. a stage or a "
        "reflector) before and/or after the edge are included. Diffraction "
        "combined with two or more reflections "
        "and the rims of curved obstacles are not included. Off "
        "(default): no diffraction, as before (no key written). The FDTD "
        "solver already includes diffraction, as it solves the wave equation.");
    I18n::reg("acs_ga_difforder", "回折の次数", "Diffraction order");
    I18n::reg("acs_ga_difforder_note",
        "続けて回る稜線の数の上限 (.ofdx の acoustic.ga.diffraction_order)。"
        "1 = 稜線 1 本。衝立や箱の真裏には届かない。"
        "2 = 同じ障害物の面でつながる稜線 2 本も (衝立 1 枚・箱の真裏)。"
        "3・4 = 平行な稜線を続けて回る経路も (衝立が 2 枚続く裏。下の「別々の障害物の"
        "間」もオンにする)。次数を上げるほど計算時間は大きく増える。平行でない稜線の "
        "3 次以上と 5 次以上は扱わない。稜線の回折がオンのときだけ効く。",
        "Largest number of edges a path goes round in a row "
        "(acoustic.ga.diffraction_order in the .ofdx). 1: one edge; this does not "
        "reach directly behind a screen or box. 2: also two edges joined by a face "
        "of the same obstacle (behind one screen or box). 3 and 4: also chains of "
        "parallel edges (behind two screens in a row; turn on \"between different "
        "obstacles\" below as well). Each higher order takes much longer. Orders "
        "above 2 on non-parallel edges and orders above 4 are not included. Only "
        "effective while edge diffraction is on.");
    I18n::reg("acs_ga_diffrefl", "3 次・4 次の反射の上限",
              "Reflections in order 3 and 4");
    I18n::reg("acs_ga_diffrefl_note",
        "3 次・4 次の回折の 1 本の経路に含む鏡面反射の回数の上限 (稜線の前・間・後の"
        "合計。.ofdx の acoustic.ga.diffraction_reflections)。既定の 2 で、床で前後 "
        "1 回ずつ反射する経路まで入る。増やすと経路の数が急に増え、20000 本を超えると"
        "ソルバーはエラーで止まる。幅の限られた衝立が 2 枚あるときに 4 次まで計算する"
        "なら、1 が目安。",
        "Largest number of specular reflections along one path of order 3 or 4, "
        "counted before, between and after the edges "
        "(acoustic.ga.diffraction_reflections in the .ofdx). The default of 2 "
        "includes one floor reflection on each side. More reflections multiply the "
        "number of paths; the solver stops with an error above 20000 paths. For "
        "order 4 with two screens of limited width, 1 is a good starting value.");
    I18n::reg("acs_ga_diffrgap", "別々の障害物の間の回折も計算する",
              "Also diffraction between different obstacles");
    I18n::reg("acs_ga_diffrgap_note",
        "オンで .ofdx に acoustic.ga.diffraction_between_obstacles を書き、衝立から"
        "別の衝立へ続けて回る経路と、床などで反射してから次の稜線へ向かう経路も"
        "足す。反射板の端で反射が途切れるときの音の段差も埋まる。稜線の対が障害物の"
        "数の 2 乗で増えるので、計算時間はさらに大きく増える。回折の次数が 2 以上の"
        "ときだけ効く。",
        "On: writes acoustic.ga.diffraction_between_obstacles to the .ofdx and adds "
        "paths that go from one screen to another, and paths that reflect (e.g. on "
        "the floor) between two edges. It also removes the step where a reflection "
        "runs off the end of a reflector. The number of edge pairs grows with the "
        "square of the number of obstacles, so it takes even longer. Only effective "
        "while the diffraction order is 2 or higher.");
    I18n::reg("acs_ga_diffrroom", "室の角でも回折する (メッシュの室)",
              "Also diffraction at corners of a mesh room");
    I18n::reg("acs_ga_diffrroom_note",
        "オンで .ofdx に acoustic.ga.diffraction_room_edges を書き、三角形メッシュの"
        "室の、室の側へ出張った角 (L 字の角・バルコニーや舞台の縁など) でも回折する。"
        "オフ (既定) では、回り込む音が出るのは障害物の稜線だけ。壁の吸音率に"
        "よらず剛な角として計算するので、吸音の大きい壁の角では大きめに出る。"
        "回折の次数が 2 以上だと、同じ形を障害物で置くより時間がかかる。曲がった面に"
        "沿って回り込む音は入らない。直方体の室では効かない (角は 90 度で回折しない)。"
        "稜線の回折がオンのときだけ効く。対応した幾何音響ソルバーが要る "
        "(古いソルバーは黙って無視する。solver.log の稜線の数で確かめられる)。",
        "On: writes acoustic.ga.diffraction_room_edges to the .ofdx, so the corners "
        "of a triangle-mesh room that stick out into the air (the corner of an L "
        "shape, the rim of a balcony or stage) diffract as well. Off (default): only "
        "the edges of obstacles do. The corners count as rigid whatever the wall "
        "absorption, so highly absorbing walls give somewhat too much. With "
        "diffraction order 2 or higher this takes longer than the same shape built "
        "from obstacles. Sound that creeps along a curved surface is not included. "
        "No effect in box-shaped rooms (90-degree corners do not diffract). Only "
        "effective while edge diffraction is on, and only with a geometric solver "
        "that knows this setting (older ones ignore it silently; solver.log lists "
        "the number of edges).");
    I18n::reg("acs_ga_temp", "温度 [°C]", "Temperature [°C]");
    I18n::reg("acs_ga_humid", "相対湿度 [%]", "Relative humidity [%]");
    I18n::reg("acs_ga_press", "気圧 [kPa]", "Pressure [kPa]");
    I18n::reg("acs_ga_radius", "受音球の半径 [m]", "Receiver sphere radius [m]");
    I18n::reg("acs_ga_duration", "計算時間 [s]", "Duration [s]");
    I18n::reg("acs_ga_auto", "自動", "Auto");
    I18n::reg("acs_obs_col_no", "#", "#");
    I18n::reg("acs_obs_col_shape", "形状", "Shape");
    I18n::reg("acs_obs_col_on", "材質あり", "Material");
    I18n::reg("acs_obs_col_room", "室の一部", "Part of room");
    I18n::reg("acs_room_note",
        "直方体でない室を作るとき、メッシュ範囲の余りを埋める geometry を室の"
        "壁や天井として扱う (.ofdx の acoustic.room.fill、ADR-0017)。選んだ面の"
        "吸音率を使い (側壁 = Y の両端、後壁 = X の両端の壁。「材質あり」をオンにした行はその値が優先)、容積・表面積・"
        "残響時間の推定・有効帯域から除く。使えるのは直方体と三角柱だけ。扇形・"
        "切妻・片流れ・隅切りは、ジオメトリタブの「室の形」でまとめて作れる。",
        "Treats a geometry that fills the excess of the mesh box as part of the "
        "room boundary, for rooms that are not boxes (acoustic.room.fill in the "
        ".ofdx, ADR-0017). It takes the absorption of the chosen surface (side = walls at the Y "
        "ends, rear = walls at the X ends; a row "
        "with \"Material\" on uses its own values) and is removed from the "
        "volume, surface, reverberation estimate and valid band. Boxes and "
        "triangular prisms only. The Geometry tab's \"Room shape\" builds fan, "
        "gable, lean-to and corner-cut rooms.");
    I18n::reg("acs_room_no", "—", "—");
    I18n::reg("acs_room_ceiling", "天井", "Ceiling");
    I18n::reg("acs_room_side", "側壁 (Y)", "Side (Y)");
    I18n::reg("acs_room_rear", "後壁 (X)", "Rear (X)");
    I18n::reg("acs_room_floor", "床", "Floor");
    I18n::reg("acs_obs_none",
              "(.ofd に geometry 行がありません)",
              "(no geometry lines in the .ofd)");
    I18n::reg("acs_run", "▶ 実行", "▶ Run");
    I18n::reg("acs_stop", "■ 停止", "■ Stop");
    I18n::reg("acs_progress_note", "進捗は stdout の \"progress a/b\" 行を解析",
              "Progress parsed from stdout \"progress a/b\" lines");
    I18n::reg("acs_resolved", "解決結果", "Resolved binary");
    I18n::reg("acs_resolved_none",
        "⚠ ソルバーが見つかりません — 契約 (ADR-0007: metadata.json + rir.wav "
        "→ metrics.json) を満たすソルバーを用意し、ツール → カーネルパス設定 "
        "か $OFDX_ACOUSTIC_SOLVER で指定してください。それまで RIR は実測 WAV "
        "の指定 (MeasuredRir) で分析・可聴化できます。",
        "⚠ Solver not found — provide a solver satisfying the contract "
        "(ADR-0007: metadata.json + rir.wav → metrics.json) and point to it "
        "via Tools → Kernel paths or $OFDX_ACOUSTIC_SOLVER. Until then, a "
        "measured WAV (MeasuredRir) still enables RIR analysis and "
        "auralization.");
    I18n::reg("acs_sec_resolve",
        "バイナリ探索順 / Solver resolution (ADR-0007 Decision 3)",
        "Solver resolution order (ADR-0007 Decision 3)");
    I18n::reg("acs_col_order", "#", "#");
    I18n::reg("acs_col_where", "探索場所", "Location");
    I18n::reg("acs_col_use", "用途", "Purpose");
    I18n::reg("acs_o1", "cfg.executable (明示指定)",
              "cfg.executable (explicit path)");
    I18n::reg("acs_o1_use", "最優先 (このプロジェクト限り)",
              "Highest priority (this project only)");
    I18n::reg("acs_o1b", "ツール → カーネルパスの設定 (室内音響)",
              "Tools → Kernel paths (room acoustics)");
    I18n::reg("acs_o1b_use", "全プロジェクト共通の既定パス",
              "Default path shared by every project");
    I18n::reg("acs_o2_use", "絶対パス直接指定 (CI/開発オーバーライド)",
              "Direct absolute path (CI / dev override)");
    I18n::reg("acs_o3", "$OPENFDTD_ACOUSTICS_HOME 配下",
              "Under $OPENFDTD_ACOUSTICS_HOME");
    I18n::reg("acs_o3_use", "導入先指定", "Install location");
    I18n::reg("acs_o4", "アプリ実行ディレクトリ kernel/",
              "kernel/ next to the app executable");
    I18n::reg("acs_o4_use", "同梱配置", "Bundled layout");
    I18n::reg("acs_o5_use", "最後", "Last resort");
    I18n::reg("acs_c1", "ソルバー情報・格子・実行条件",
              "Solver info, grid and run conditions");
    I18n::reg("acs_c2", "算出RIR (名前は outputRirFile で変更可)",
              "Computed RIR (name configurable via outputRirFile)");
    I18n::reg("acs_c3", "ソルバー側算出の指標", "Solver-side metrics");
    I18n::reg("acs_c4", "実行ログ", "Run log");
    I18n::reg("acs_sec_contract", "出力契約 / Output contract (docs/adr/0007)",
              "Output contract (docs/adr/0007)");
    I18n::reg("acs_col_file", "ファイル", "File");
    I18n::reg("acs_col_required", "必須", "Required");
    I18n::reg("acs_col_content", "内容", "Content");
    I18n::reg("acs_req_yes", "必須", "Required");
    I18n::reg("acs_req_no", "任意", "Optional");
    I18n::reg("acs_contract_note",
        "▸ 契約検証後に rirReady(path) → 実測RIR分析タブの実測RIRに設定される。"
        "FDTD推定は AcousticFdtdEstimator (格子/時間/メモリ見積) を使用。",
        "▸ After contract validation, rirReady(path) sets the measured RIR of "
        "the RIR analysis tab. FDTD sizing uses AcousticFdtdEstimator.");
    I18n::reg("acs_dev_note",
        "実音響ソルバーは別リポジトリ (OpenAcoustics) にある — "
        "ExternalFDTD = ofdx_acoustic_fdtd、ExternalGeometric = "
        "ofdx_acoustic_ga。GUI には同梱していないので、2 本を同じ場所に置いて "
        "$OPENFDTD_ACOUSTICS_HOME かカーネルパスの設定でどちらか片方を"
        "指定すれば両方解決する。CI は契約の番人としてモックソルバーで"
        "出力契約を検証している (docs/opera-acoustics-development-status.md §3)。",
        "The real acoustic solvers live in a separate repository "
        "(OpenAcoustics): ExternalFDTD = ofdx_acoustic_fdtd, "
        "ExternalGeometric = ofdx_acoustic_ga. Neither ships with the GUI — "
        "put both in one directory and point $OPENFDTD_ACOUSTICS_HOME (or the "
        "kernel-path setting) at either one; the other is found next to it. "
        "CI keeps validating the output contract with a mock solver.");
    I18n::reg("acs_preflight_head",
        "⚠ 入力に問題があるため実行しませんでした "
        "(ソルバーが弾く条件を起動前に確認しています):",
        "⚠ Not launched — the input has problems (checked before starting, "
        "these are the conditions the solver rejects):");
    I18n::reg("acs_status_idle", "待機中", "Idle");
    I18n::reg("acs_status_running", "実行中…", "Running…");
    // 受領した RIR の行き先はナビの「音響ドメイン → 🎤 実測RIR分析」
    // (I18n の t_riranalysis)。旧文言の「RIR分析タブ」はナビに無い名前で
    // 「どこ？」となるため、実際のナビ表記で案内する
    I18n::reg("acs_status_done_ok",
              "✓ 正常終了 — RIR を受領しました "
              "(ナビの 音響ドメイン → 🎤 実測RIR分析 で開けます)",
              "✓ Finished — RIR received "
              "(open it from Acoustic domain → 🎤 Measured RIR in the nav)");
    I18n::reg("acs_no_roommesh",
        "このソルバーは三角形メッシュの室に対応していない古い版です。室を囲む直方体を"
        "計算していたので、結果は捨てました。音響ソルバーを新しい版に入れ替えて"
        "ください: %1",
        "This solver is an older version that does not support mesh rooms. It computed "
        "the box around the room, so the result was discarded. Please install a newer "
        "acoustic solver: %1");
    I18n::reg("acs_status_done_ng", "✗ 失敗 (ログを確認)", "✗ Failed (see log)");
    // 実行前の入力準備 (現在のプロジェクトを .ofd + .ofdx で書き出す)。
    // これを渡さないとソルバーは「入力が無い」で失敗する
    I18n::reg("acs_prep_wrote",
        "入力を書き出しました: %1 (作業ディレクトリ %2)",
        "Wrote solver input: %1 (working dir %2)");
    I18n::reg("acs_prep_fail",
        "入力の書き出しに失敗しました: %1",
        "Failed to write the solver input: %1");
    I18n::reg("acs_prep_mkdir",
        "作業ディレクトリを作成できません: %1",
        "Cannot create the working directory: %1");
    I18n::reg("acs_log", "実行ログ", "Run log");
    return true;
}();

QTableWidget *makeTable(QWidget *parent, const QStringList &headers)
{
    auto *t = new QTableWidget(0, headers.size(), parent);
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    t->horizontalHeader()->setStretchLastSection(true);
    t->verticalHeader()->setVisible(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setSelectionMode(QAbstractItemView::NoSelection);
    return t;
}

void fitTable(QTableWidget *t)
{
    t->resizeRowsToContents();
    int h = t->horizontalHeader()->height() + 2;
    for (int r = 0; r < t->rowCount(); ++r) h += t->rowHeight(r);
    t->setFixedHeight(h + 4);
}

// 現在の設定から AcousticRunConfig を作る
AcousticRunConfig configFrom(const OperaAcousticSettings &s)
{
    AcousticRunConfig cfg;
    cfg.backend = static_cast<AcousticBackend>(s.solverBackend);
    cfg.executable = s.solverExecutable;
    cfg.threads = s.solverThreads;
    cfg.processes = s.solverProcesses;
    return cfg;
}


// ── 音源の指向性 (ADR-0014) の選択肢 ──
// a はソルバー (OpenAcoustics の AC_DIR_* / GA_DIR_*) と同じ値。
// 名前で書くので GUI とソルバーの値がずれても .ofdx の意味は変わらない。
struct DirPreset { const char *name; double a; const char *key; };
const DirPreset kDirPresets[] = {
    { "omni",          1.0,                 "acs_dir_omni" },
    { "subcardioid",   0.7,                 "acs_dir_subcardioid" },
    { "cardioid",      0.5,                 "acs_dir_cardioid" },
    { "supercardioid", 0.36602540378443865, "acs_dir_supercardioid" },
    { "hypercardioid", 0.25,                "acs_dir_hypercardioid" },
    { "figure8",       0.0,                 "acs_dir_figure8" },
};
constexpr int kDirPresetCount = int(sizeof(kDirPresets) / sizeof(kDirPresets[0]));
constexpr int kDirCustom = kDirPresetCount;   // 「ファイルの値」

// .ofdx の directivity 値 → コンボの項目。未指定は無指向、名前・数値・
// 全バンド同値の配列は一致する項目、それ以外 (バンド別の配列・未知の名前・
// プリセットに無い数値) は「ファイルの値」。
int dirPresetIndex(const QJsonValue &v)
{
    if (v.isUndefined() || v.isNull()) return 0;
    if (v.isString()) {
        for (int i = 0; i < kDirPresetCount; ++i)
            if (v.toString() == QLatin1String(kDirPresets[i].name)) return i;
        return kDirCustom;
    }
    double a = -1.0;
    if (v.isDouble()) {
        a = v.toDouble();
    } else if (v.isArray()) {
        const QJsonArray arr = v.toArray();
        if (arr.isEmpty() || !arr.at(0).isDouble()) return kDirCustom;
        a = arr.at(0).toDouble();
        for (const QJsonValue &e : arr)
            if (!e.isDouble() || e.toDouble() != a) return kDirCustom;
    } else {
        return kDirCustom;
    }
    for (int i = 0; i < kDirPresetCount; ++i)
        if (a == kDirPresets[i].a) return i;
    return kDirCustom;
}

// 「ファイルの値」の表示用テキスト (数値・配列・名前をそのまま)
QString dirValueText(const QJsonValue &v)
{
    if (v.isString()) return v.toString();
    if (v.isDouble()) return QString::number(v.toDouble(), 'g', 10);
    if (v.isArray())
        return QString::fromUtf8(
            QJsonDocument(v.toArray()).toJson(QJsonDocument::Compact));
    return QString();
}
} // namespace

// ── construction ────────────────────────────────────────────────────────────
AcousticSolverTab::AcousticSolverTab(Project *project, QWidget *parent)
    : QScrollArea(parent), m_p(project)
{
    m_runner = new AcousticRunner(this);

    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);

    // ── バックエンド選択 + 実行設定 ─────────────────────────────────────────
    auto *s1 = new SectionBox(I18n::tr("acs_sec_backend"), body);
    m_backend = new QComboBox(s1);
    // AcousticBackend 5 値・並び固定 (kernel/AcousticRunner.h)
    m_backend->addItem(I18n::tr("acs_b_none"));
    m_backend->addItem(I18n::tr("acs_b_measured"));
    m_backend->addItem(I18n::tr("acs_b_stat"));
    m_backend->addItem(I18n::tr("acs_b_fdtd"));
    m_backend->addItem(I18n::tr("acs_b_geo"));
    s1->form()->addRow(I18n::tr("acs_backend"), m_backend);
    auto *bnote = new QLabel(I18n::tr("acs_backend_note"), s1);
    bnote->setWordWrap(true);
    s1->vbox()->addWidget(bnote);
    // ExternalFDTD ≠ OpenFDTD (ofd) の明示 (ADR-0004 — 監査 2026-08-05)
    auto *fdtdNote = new QLabel(I18n::tr("acs_fdtd_note"), s1);
    fdtdNote->setWordWrap(true);
    s1->vbox()->addWidget(fdtdNote);

    // 外部プロセス設定 (ExternalFDTD / ExternalGeometric のみ表示)
    m_extGroup = new QWidget(s1);
    auto *ev = new QVBoxLayout(m_extGroup);
    ev->setContentsMargins(0, 0, 0, 0);
    auto *launch = new QLabel(
        QStringLiteral("solver <working_dir> [<input_file>]"), m_extGroup);
    launch->setStyleSheet("font-family:monospace;");
    auto *lr = new QHBoxLayout();
    lr->addWidget(new QLabel(I18n::tr("acs_launch"), m_extGroup));
    lr->addWidget(launch);
    lr->addStretch(1);
    ev->addLayout(lr);

    auto *br = new QHBoxLayout();
    br->addWidget(new QLabel(I18n::tr("acs_binary"), m_extGroup));
    m_execPath = new QLineEdit(m_extGroup);
    m_execPath->setPlaceholderText(I18n::tr("acs_binary_ph"));
    br->addWidget(m_execPath, 1);
    auto *btnBrowse = new QPushButton(I18n::tr("acs_browse"), m_extGroup);
    br->addWidget(btnBrowse);
    ev->addLayout(br);

    auto *pr = new QHBoxLayout();
    pr->addWidget(new QLabel(I18n::tr("acs_parallel"), m_extGroup));
    pr->addWidget(new QLabel(I18n::tr("acs_threads"), m_extGroup));
    m_threads = new QSpinBox(m_extGroup);
    m_threads->setRange(1, 256);
    m_threads->setValue(4);
    pr->addWidget(m_threads);
    pr->addWidget(new QLabel(QStringLiteral("(OMP_NUM_THREADS) ·"), m_extGroup));
    pr->addWidget(new QLabel(I18n::tr("acs_procs"), m_extGroup));
    m_processes = new QSpinBox(m_extGroup);
    m_processes->setRange(1, 256);
    m_processes->setValue(1);
    pr->addWidget(m_processes);
    pr->addWidget(new QLabel(I18n::tr("acs_procs_note"), m_extGroup));
    pr->addStretch(1);
    ev->addLayout(pr);

    // 複数音源 (ADR-0010) — .ofdx acoustic.multi_source。実行時に書き出す
    // サイドカーへ入り、単発実行・ハイブリッド実行の両方 (同じ
    // prepareRunInput 経路) に効く
    m_multiSource = new QCheckBox(I18n::tr("acs_multisrc"), m_extGroup);
    m_multiSource->setToolTip(I18n::tr("acs_multisrc_note"));
    ev->addWidget(m_multiSource);

    // 角度依存吸音 (ADR-0011) — .ofdx acoustic.angle_dependent_absorption。
    // 複数音源と同じく両ソルバーが読むキーなので、同じ外部ソルバー枠に置く
    m_angleDep = new QCheckBox(I18n::tr("acs_angledep"), m_extGroup);
    m_angleDep->setToolTip(I18n::tr("acs_angledep_note"));
    ev->addWidget(m_angleDep);

    // 帯域内の周波数依存インピーダンス (ADR-0015) — .ofdx
    // acoustic.frequency_dependent_impedance。FDTD だけが読むが、同じ
    // サイドカーに入るので外部ソルバー枠に並べる
    m_fdImp = new QCheckBox(I18n::tr("acs_fdimp"), m_extGroup);
    m_fdImp->setToolTip(I18n::tr("acs_fdimp_note"));
    ev->addWidget(m_fdImp);

    // feed ごとのゲイン・遅延 (ADR-0010 Decision 7) — .ofdx acoustic.feeds。
    // 行は .ofd の feed 行と 1 対 1 で、行数は refresh が合わせる。
    // 複数音源がオフでも 1 行目は feed #1 に効くので、トグルとは独立に出す。
    {
        auto *fl = new QLabel(I18n::tr("acs_feeds"), m_extGroup);
        fl->setToolTip(I18n::tr("acs_feeds_note"));
        ev->addWidget(fl);
        m_feedTable = new QTableWidget(0, 6, m_extGroup);
        m_feedTable->setHorizontalHeaderLabels(
            { I18n::tr("acs_feeds_col_no"), I18n::tr("acs_feeds_col_pos"),
              I18n::tr("acs_feeds_col_gain"), I18n::tr("acs_feeds_col_delay"),
              I18n::tr("acs_feeds_col_dir"), I18n::tr("acs_feeds_col_aim") });
        m_feedTable->horizontalHeaderItem(4)->setToolTip(I18n::tr("acs_dir_note"));
        m_feedTable->horizontalHeaderItem(5)->setToolTip(I18n::tr("acs_aim_note"));
        m_feedTable->horizontalHeader()->setSectionResizeMode(
            QHeaderView::Stretch);
        m_feedTable->verticalHeader()->setVisible(false);
        m_feedTable->setToolTip(I18n::tr("acs_feeds_note"));
        m_feedTable->setMinimumHeight(3 * 26 + 40);
        ev->addWidget(m_feedTable);
    }

    // 障害物の材質 (ADR-0012) — .ofdx acoustic.obstacles。行は .ofd の
    // geometry 行と 1 対 1 で、行数は refresh が合わせる。
    {
        auto *ol = new QLabel(I18n::tr("acs_obs"), m_extGroup);
        ol->setToolTip(I18n::tr("acs_obs_note"));
        ev->addWidget(ol);
        m_obsTable = new QTableWidget(0, 10, m_extGroup);
        m_obsTable->setHorizontalHeaderLabels(
            { I18n::tr("acs_obs_col_no"), I18n::tr("acs_obs_col_shape"),
              I18n::tr("acs_obs_col_on"), I18n::tr("acs_obs_col_room"),
              QStringLiteral("125"),
              QStringLiteral("250"), QStringLiteral("500"),
              QStringLiteral("1k"), QStringLiteral("2k"),
              QStringLiteral("4k") });
        m_obsTable->horizontalHeaderItem(3)->setToolTip(I18n::tr("acs_room_note"));
        m_obsTable->horizontalHeader()->setSectionResizeMode(
            QHeaderView::Stretch);
        m_obsTable->verticalHeader()->setVisible(false);
        m_obsTable->setToolTip(I18n::tr("acs_obs_note"));
        m_obsTable->setMinimumHeight(3 * 26 + 40);
        ev->addWidget(m_obsTable);
    }

    // 幾何音響ソルバーの設定 (ADR-0013) — .ofdx acoustic.ga。値域は
    // ソルバー (OpenAcoustics ReadMe の acoustic.ga 表) と同じ。
    {
        auto *gl = new QLabel(I18n::tr("acs_ga"), m_extGroup);
        gl->setToolTip(I18n::tr("acs_ga_note"));
        ev->addWidget(gl);
        auto *gf = new QFormLayout();
        m_gaOrder = new QSpinBox(m_extGroup);
        m_gaOrder->setRange(1, 3);
        gf->addRow(I18n::tr("acs_ga_order"), m_gaOrder);
        m_gaRays = new QSpinBox(m_extGroup);
        m_gaRays->setRange(100, 2000000);
        m_gaRays->setSingleStep(1000);
        gf->addRow(I18n::tr("acs_ga_rays"), m_gaRays);
        m_gaScatter = new QDoubleSpinBox(m_extGroup);
        m_gaScatter->setRange(0.0, 1.0);
        m_gaScatter->setDecimals(3);
        m_gaScatter->setSingleStep(0.05);
        gf->addRow(I18n::tr("acs_ga_scatter"), m_gaScatter);
        m_gaAir = new QCheckBox(I18n::tr("acs_ga_air"), m_extGroup);
        gf->addRow(QString(), m_gaAir);
        m_gaDiffr = new QCheckBox(I18n::tr("acs_ga_diffr"), m_extGroup);
        m_gaDiffr->setToolTip(I18n::tr("acs_ga_diffr_note"));
        gf->addRow(QString(), m_gaDiffr);
        m_gaDiffrOrder = new QSpinBox(m_extGroup);
        m_gaDiffrOrder->setRange(1, 4);
        m_gaDiffrOrder->setToolTip(I18n::tr("acs_ga_difforder_note"));
        gf->addRow(I18n::tr("acs_ga_difforder"), m_gaDiffrOrder);
        m_gaDiffrGap = new QCheckBox(I18n::tr("acs_ga_diffrgap"), m_extGroup);
        m_gaDiffrGap->setToolTip(I18n::tr("acs_ga_diffrgap_note"));
        gf->addRow(QString(), m_gaDiffrGap);
        m_gaDiffrRoom = new QCheckBox(I18n::tr("acs_ga_diffrroom"), m_extGroup);
        m_gaDiffrRoom->setToolTip(I18n::tr("acs_ga_diffrroom_note"));
        gf->addRow(QString(), m_gaDiffrRoom);
        m_gaDiffrRefl = new QSpinBox(m_extGroup);
        m_gaDiffrRefl->setRange(0, 5);
        m_gaDiffrRefl->setToolTip(I18n::tr("acs_ga_diffrefl_note"));
        gf->addRow(I18n::tr("acs_ga_diffrefl"), m_gaDiffrRefl);
        auto dspin = [this](double lo, double hi, int dec, double step) {
            auto *sp = new QDoubleSpinBox(m_extGroup);
            sp->setRange(lo, hi);
            sp->setDecimals(dec);
            sp->setSingleStep(step);
            return sp;
        };
        m_gaTemp = dspin(-20.0, 50.0, 3, 1.0);
        gf->addRow(I18n::tr("acs_ga_temp"), m_gaTemp);
        m_gaHumid = dspin(0.0, 100.0, 3, 5.0);
        gf->addRow(I18n::tr("acs_ga_humid"), m_gaHumid);
        m_gaPress = dspin(50.0, 120.0, 3, 1.0);
        gf->addRow(I18n::tr("acs_ga_press"), m_gaPress);
        // 半径・計算時間は「自動」(キーを書かない) が既定。ソルバーは 0 を
        // 受け付けないので下限は 0.001
        auto autoRow = [&](const char *key, QCheckBox *&cb, QDoubleSpinBox *&sp) {
            auto *row = new QHBoxLayout();
            cb = new QCheckBox(I18n::tr("acs_ga_auto"), m_extGroup);
            sp = dspin(0.001, 10.0, 3, 0.1);
            row->addWidget(cb);
            row->addWidget(sp, 1);
            gf->addRow(I18n::tr(key), row);
        };
        autoRow("acs_ga_radius", m_gaRadiusAuto, m_gaRadius);
        autoRow("acs_ga_duration", m_gaDurAuto, m_gaDur);
        ev->addLayout(gf);
        for (QSpinBox *sp : { m_gaOrder, m_gaRays, m_gaDiffrOrder, m_gaDiffrRefl })
            connect(sp, &QSpinBox::valueChanged, this, [this](int) { apply(); });
        for (QDoubleSpinBox *sp : { m_gaScatter, m_gaTemp, m_gaHumid, m_gaPress,
                                    m_gaRadius, m_gaDur })
            connect(sp, &QDoubleSpinBox::valueChanged, this,
                    [this](double) { apply(); });
        for (QCheckBox *cb : { m_gaAir, m_gaDiffr, m_gaDiffrRoom, m_gaDiffrGap,
                               m_gaRadiusAuto, m_gaDurAuto })
            connect(cb, &QCheckBox::toggled, this, [this](bool) { apply(); });
    }

    // 解決結果のライブ表示 (実環境の探索結果 — サンプル値ではない)
    auto *rr = new QHBoxLayout();
    rr->addWidget(new QLabel(I18n::tr("acs_resolved"), m_extGroup));
    m_resolved = new QLabel(m_extGroup);
    m_resolved->setWordWrap(true);
    m_resolved->setStyleSheet("font-family:monospace;");
    rr->addWidget(m_resolved, 1);
    ev->addLayout(rr);

    auto *runRow = new QHBoxLayout();
    m_btnRun = new QPushButton(I18n::tr("acs_run"), m_extGroup);
    m_btnStop = new QPushButton(I18n::tr("acs_stop"), m_extGroup);
    m_btnStop->setEnabled(false);
    runRow->addWidget(m_btnRun);
    runRow->addWidget(m_btnStop);
    runRow->addWidget(new QLabel(I18n::tr("acs_progress_note"), m_extGroup));
    m_progress = new QProgressBar(m_extGroup);
    m_progress->setRange(0, 100);
    m_progress->setVisible(false);
    runRow->addWidget(m_progress);
    runRow->addStretch(1);
    m_status = new QLabel(I18n::tr("acs_status_idle"), m_extGroup);
    runRow->addWidget(m_status);
    ev->addLayout(runRow);

    m_log = new QPlainTextEdit(m_extGroup);
    m_log->setReadOnly(true);
    m_log->setMaximumBlockCount(2000);
    m_log->setFixedHeight(120);
    m_log->setPlaceholderText(I18n::tr("acs_log"));
    ev->addWidget(m_log);
    s1->vbox()->addWidget(m_extGroup);
    v->addWidget(s1);

    // ── 探索順 (静的事実 — ADR-0007 Decision 3) ─────────────────────────────
    auto *s2 = new SectionBox(I18n::tr("acs_sec_resolve"), body);
    auto *resTable = makeTable(s2, { I18n::tr("acs_col_order"),
        I18n::tr("acs_col_where"), I18n::tr("acs_col_use") });
    // 探索場所は I18n キー or そのまま表示するリテラル (環境変数名/PATH)
    const struct { const char *n; const char *where; bool whereIsKey;
                   const char *useKey; } kOrder[] = {
        { "1", "acs_o1", true, "acs_o1_use" },
        { "2", "acs_o1b", true, "acs_o1b_use" },
        { "3", "$OFDX_ACOUSTIC_SOLVER", false, "acs_o2_use" },
        { "4", "acs_o3", true, "acs_o3_use" },
        { "5", "acs_o4", true, "acs_o4_use" },
        { "6", "PATH", false, "acs_o5_use" },
    };
    for (const auto &row : kOrder) {
        const int r = resTable->rowCount();
        resTable->insertRow(r);
        resTable->setItem(r, 0, roItem(QString::fromUtf8(row.n)));
        resTable->setItem(r, 1, roItem(row.whereIsKey
            ? I18n::tr(row.where) : QString::fromUtf8(row.where)));
        resTable->setItem(r, 2, roItem(I18n::tr(row.useKey)));
    }
    fitTable(resTable);
    s2->vbox()->addWidget(resTable);
    auto *devNote = new QLabel(I18n::tr("acs_dev_note"), s2);
    devNote->setWordWrap(true);
    s2->vbox()->addWidget(devNote);
    v->addWidget(s2);

    // ── 出力契約 (静的事実 — ADR-0007) ──────────────────────────────────────
    auto *s3 = new SectionBox(I18n::tr("acs_sec_contract"), body);
    auto *conTable = makeTable(s3, { I18n::tr("acs_col_file"),
        I18n::tr("acs_col_required"), I18n::tr("acs_col_content") });
    const struct { const char *file; bool required; const char *whatKey; }
    kContract[] = {
        { "metadata.json", true,  "acs_c1" },
        { "rir.wav",       true,  "acs_c2" },
        { "metrics.json",  false, "acs_c3" },
        { "solver.log",    true,  "acs_c4" },
    };
    for (const auto &row : kContract) {
        const int r = conTable->rowCount();
        conTable->insertRow(r);
        conTable->setItem(r, 0, roItem(QString::fromUtf8(row.file)));
        conTable->setItem(r, 1, roItem(I18n::tr(
            row.required ? "acs_req_yes" : "acs_req_no")));
        conTable->setItem(r, 2, roItem(I18n::tr(row.whatKey)));
    }
    fitTable(conTable);
    s3->vbox()->addWidget(conTable);
    auto *conNote = new QLabel(I18n::tr("acs_contract_note"), s3);
    conNote->setWordWrap(true);
    s3->vbox()->addWidget(conNote);
    v->addWidget(s3);

    // ── ハイブリッド RIR 合成 (低域 FDTD + 高域 幾何音響) ───────────────────
    // FDTD の有効帯域は fmax = c/(10·dx) しかないので、歌声の可聴化には
    // 高域を幾何音響で補う必要がある。ここは「足す」側だけを実装している
    // (幾何音響ソルバー自体は未提供 — 下の注記で明示する)。
    auto *s4 = new SectionBox(I18n::tr("acs_sec_hybrid"), body);
    auto *hyNote = new QLabel(I18n::tr("acs_hy_note"), s4);
    hyNote->setWordWrap(true);
    s4->vbox()->addWidget(hyNote);

    const auto fileRow = [this, s4](const char *labelKey, QLineEdit **edit,
                                    const char *phKey, bool save) {
        auto *row = new QHBoxLayout();
        row->addWidget(new QLabel(I18n::tr(labelKey), s4));
        *edit = new QLineEdit(s4);
        (*edit)->setPlaceholderText(I18n::tr(phKey));
        row->addWidget(*edit, 1);
        auto *b = new QPushButton(I18n::tr("acs_browse"), s4);
        QLineEdit *e = *edit;
        connect(b, &QPushButton::clicked, this, [this, e, save] {
            const QString p = save
                ? QFileDialog::getSaveFileName(this, I18n::tr("acs_sec_hybrid"),
                                               e->text(),
                                               I18n::tr("acs_hy_filter"))
                : QFileDialog::getOpenFileName(this, I18n::tr("acs_sec_hybrid"),
                                               e->text(),
                                               I18n::tr("acs_hy_filter"));
            if (!p.isEmpty()) e->setText(p);
            updateHybridUi();
        });
        row->addWidget(b);
        s4->vbox()->addLayout(row);
    };
    fileRow("acs_hy_low", &m_hyLow, "acs_hy_low_ph", false);
    fileRow("acs_hy_high", &m_hyHigh, "acs_hy_high_ph", false);
    fileRow("acs_hy_out", &m_hyOut, "acs_hy_out_ph", true);

    auto *cr = new QHBoxLayout();
    cr->addWidget(new QLabel(I18n::tr("acs_hy_cross"), s4));
    m_hyCross = new QLineEdit(s4);
    m_hyCross->setObjectName(QStringLiteral("hyCross"));
    m_hyCross->setPlaceholderText(I18n::tr("acs_hy_cross_ph"));
    m_hyCross->setMaximumWidth(120);
    cr->addWidget(m_hyCross);
    cr->addWidget(new QLabel(I18n::tr("acs_hy_cross_note"), s4), 1);
    s4->vbox()->addLayout(cr);

    // 片側だけ作り直したいとき用 (高域 RIR を GUI だけで用意できるように)
    auto *sr = new QHBoxLayout();
    m_hyRunLow = new QPushButton(I18n::tr("acs_hy_runlow"), s4);
    m_hyRunHigh = new QPushButton(I18n::tr("acs_hy_runhigh"), s4);
    sr->addWidget(m_hyRunLow);
    sr->addWidget(m_hyRunHigh);
    sr->addStretch(1);
    s4->vbox()->addLayout(sr);

    auto *hr = new QHBoxLayout();
    m_hyRunAll = new QPushButton(I18n::tr("acs_hy_runall"), s4);
    m_hyRun = new QPushButton(I18n::tr("acs_hy_run"), s4);
    m_hyAssign = new QPushButton(I18n::tr("acs_hy_assign"), s4);
    m_hyAssign->setEnabled(false);
    hr->addWidget(m_hyRunAll);
    hr->addWidget(m_hyRun);
    hr->addWidget(m_hyAssign);
    hr->addStretch(1);
    s4->vbox()->addLayout(hr);

    m_hyResult = new QLabel(s4);
    m_hyResult->setWordWrap(true);
    m_hyResult->setVisible(false);
    s4->vbox()->addWidget(m_hyResult);
    v->addWidget(s4);
    v->addStretch(1);

    // ── 接続 ────────────────────────────────────────────────────────────────
    connect(m_backend, &QComboBox::currentIndexChanged, this,
            [this](int) { apply(); });
    connect(m_execPath, &QLineEdit::editingFinished, this,
            &AcousticSolverTab::apply);
    connect(m_threads, &QSpinBox::valueChanged, this,
            [this](int) { apply(); });
    connect(m_processes, &QSpinBox::valueChanged, this,
            [this](int) { apply(); });
    connect(m_multiSource, &QCheckBox::toggled, this,
            [this](bool) { apply(); });
    connect(m_angleDep, &QCheckBox::toggled, this,
            [this](bool) { apply(); });
    connect(m_fdImp, &QCheckBox::toggled, this,
            [this](bool) { apply(); });
    connect(btnBrowse, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getOpenFileName(
            this, I18n::tr("acs_binary"));
        if (path.isEmpty()) return;
        m_execPath->setText(path);
        apply();
    });
    connect(m_btnRun, &QPushButton::clicked, this,
            &AcousticSolverTab::startSolver);
    connect(m_btnStop, &QPushButton::clicked, this,
            &AcousticSolverTab::stopSolver);

    // ハイブリッド合成
    for (QLineEdit *e : { m_hyLow, m_hyHigh, m_hyOut })
        connect(e, &QLineEdit::textChanged, this,
                [this](const QString &) { updateHybridUi(); });
    connect(m_hyRun, &QPushButton::clicked, this,
            [this] { m_hyWarnings = 0; buildHybrid(); });
    connect(m_hyRunAll, &QPushButton::clicked, this,
            &AcousticSolverTab::startHybridRun);
    connect(m_hyRunLow, &QPushButton::clicked, this, [this] {
        m_log->clear();
        if (preflightOk()) startHybridStage(3);
    });
    connect(m_hyRunHigh, &QPushButton::clicked, this, [this] {
        m_log->clear();
        if (preflightOk()) startHybridStage(4);
    });
    connect(m_hyAssign, &QPushButton::clicked, this, [this] {
        if (m_hyLastOut.isEmpty()) return;
        m_p->operaAcoustic().rirPath = m_hyLastOut;
        m_p->touch();
        emit rirAssigned(m_hyLastOut);   // 実測RIR分析タブへも即反映
    });

    // ランナーからの通知
    connect(m_runner, &AcousticRunner::logLine, this, [this](const QString &l) {
        m_log->appendPlainText(l);
    });
    connect(m_runner, &AcousticRunner::progress, this,
            [this](int step, int total) {
        m_progress->setVisible(true);
        m_progress->setValue(total > 0 ? step * 100 / total : 0);
    });
    connect(m_runner, &AcousticRunner::rirReady, this, [this](const QString &p) {
        // ハイブリッド実行中の中間結果は可聴化へ流さない (最終的に設定するのは
        // 合成結果だけ)。段に応じて低域/高域の欄へ入れる。
        if (m_hybridPhase == 1 || m_hybridPhase == 3) {
            m_hyLow->setText(p);
            return;
        }
        if (m_hybridPhase == 2 || m_hybridPhase == 4) {
            m_hyHigh->setText(p);
            return;
        }
        // 契約検証済み RIR を実測 RIR 分析の入力へ (単一ソース原則)
        m_p->operaAcoustic().rirPath = p;
        m_p->touch();
        // 実測RIR分析タブの WAV 欄へ即座に反映させる (touch() だけでは
        // あちらの refresh は走らない — MainWindow が中継する)
        emit rirAssigned(p);
    });
    connect(m_runner, &AcousticRunner::finished, this, [this](bool ok) {
        m_btnStop->setEnabled(false);
        m_progress->setVisible(false);
        QString st = I18n::tr(ok ? "acs_status_done_ok" : "acs_status_done_ng");
        const int nWarn = int(m_runner->warnings().size());
        if (ok && nWarn > 0)
            st += QStringLiteral("\n") + I18n::tr("acs_warn_count").arg(nWarn);
        m_status->setText(st);
        if (m_hybridPhase == 1) m_hyWarnings = 0;
        if (m_hybridPhase != 0) m_hyWarnings += nWarn;
        if (!ok && m_runner->roomMeshIgnored()) {
            // 別の形の室の RIR。一括可聴化の自動割当などに拾わせない
            QDir d(m_runner->workingDir());
            for (const QString &f : d.entryList({ "rir*.wav" }, QDir::Files))
                d.remove(f);
            m_log->appendPlainText(I18n::tr("acs_no_roommesh").arg(m_runSolver));
        }
        if (m_hybridPhase != 0) {
            advanceHybridRun(ok);   // 次の段 or 合成へ
            return;
        }
        updateResolution();   // Run の有効化は解決結果に従う
    });

    connect(m_p, &Project::changed, this, &AcousticSolverTab::refresh);
    connect(m_p, &Project::loaded, this, [this] { ++m_loadCount; });
    connect(m_p, &Project::loaded, this, &AcousticSolverTab::refresh);

    refresh();
    setWidget(body);
    setWidgetResizable(true);
}

// ── model ⇄ widgets ─────────────────────────────────────────────────────────
void AcousticSolverTab::apply()
{
    if (m_updating) return;
    OperaAcousticSettings &s = m_p->operaAcoustic();
    s.solverBackend = m_backend->currentIndex();
    s.solverExecutable = m_execPath->text();
    s.solverThreads = m_threads->value();
    s.solverProcesses = m_processes->value();
    // 複数音源は .ofdx acoustic.multi_source (AcousticOpts) — ADR-0010
    m_p->acoustic().multiSource = m_multiSource->isChecked();
    // 角度依存吸音は .ofdx acoustic.angle_dependent_absorption — ADR-0011
    m_p->acoustic().angleDependentAbsorption = m_angleDep->isChecked();
    // 帯域内の周波数依存インピーダンスは .ofdx
    // acoustic.frequency_dependent_impedance — ADR-0015
    m_p->acoustic().frequencyDependentImpedance = m_fdImp->isChecked();
    // feed ごとのゲイン・遅延 (ADR-0010 Decision 7)。表に出ていない行
    // (feed 数を超える手書きの entry) は触らずに残す。
    {
        QVector<AcousticOpts::FeedDrive> fd = m_p->acoustic().feedDrives;
        const int rows = m_feedTable->rowCount();
        if (fd.size() < rows) fd.resize(rows);
        auto moved = [](double w, double m, int dec) {
            return std::abs(w - m) > 0.5 * std::pow(10.0, -dec);
        };
        for (int r = 0; r < rows; ++r) {
            auto *g = qobject_cast<QDoubleSpinBox *>(
                m_feedTable->cellWidget(r, 2));
            auto *d = qobject_cast<QDoubleSpinBox *>(
                m_feedTable->cellWidget(r, 3));
            if (!g || !d) continue;
            // 表示の丸め以上に動いたときだけ反映 (refresh が表示した丸め値を
            // 書き戻して手書きの細かい値を潰さないため — GA 設定と同じ規則)
            if (moved(g->value(), fd[r].gain, g->decimals()))
                fd[r].gain = g->value();
            if (moved(d->value(), fd[r].delaySec * 1000.0, d->decimals()))
                fd[r].delaySec = d->value() / 1000.0;   // 表は ms、契約は s
            // 指向性 (ADR-0014) : 利用者が項目を変えたときだけ書き換える
            // (refresh が表示した項目を書き戻して、手書きの数値・配列を
            // 名前に置き換えないため)。無指向はキーを消す (= 旧ファイルと
            // バイト一致)。「ファイルの値」は選べない (表示専用)。
            if (auto *dc = qobject_cast<QComboBox *>(m_feedTable->cellWidget(r, 4))) {
                const int want = dc->currentIndex();
                if (want != dirPresetIndex(fd[r].directivity) && want >= 0
                    && want < kDirCustom)
                    fd[r].directivity = (want == 0)
                        ? QJsonValue(QJsonValue::Undefined)
                        : QJsonValue(QString::fromLatin1(kDirPresets[want].name));
            }
            // 向き : 表示の丸め以上に動いた成分があるときだけ反映。全成分 0 は
            // 「向きなし」(キーを書かない)。
            if (QWidget *aw = m_feedTable->cellWidget(r, 5)) {
                double v[3];
                bool any = false;
                for (int c = 0; c < 3; ++c) {
                    auto *sp = aw->findChild<QDoubleSpinBox *>(
                        QStringLiteral("aim%1").arg(c));
                    const double m = fd[r].hasAim ? fd[r].aim[c] : 0.0;
                    v[c] = sp ? sp->value() : m;
                    if (sp && moved(v[c], m, sp->decimals())) any = true;
                }
                if (any) {
                    for (int c = 0; c < 3; ++c) fd[r].aim[c] = v[c];
                    fd[r].hasAim = (v[0] != 0.0 || v[1] != 0.0 || v[2] != 0.0);
                }
            }
        }
        m_p->acoustic().feedDrives = fd;
    }
    // 障害物の材質 (ADR-0012)。表の各行 (= geometry) について、オンなら
    // 有効な行の alpha を更新 (無ければ追加)、オフならその geometry の有効な
    // 行を消す (AcousticOpts::setObstacleRow)。表に出ていない番号の行 (geometry 数を超える手書きの行) と、
    // 各行の他のキー (name / scattering 等) は触らずに残す。
    {
        const int rows = m_obsTable->rowCount();
        for (int r = 0; r < rows; ++r) {
            auto *on = qobject_cast<QCheckBox *>(m_obsTable->cellWidget(r, 2));
            double alpha[6];
            int dec = 2;
            bool ok = on != nullptr;
            for (int b = 0; b < 6; ++b) {
                auto *sp = qobject_cast<QDoubleSpinBox *>(
                    m_obsTable->cellWidget(r, 4 + b));
                if (!sp) { ok = false; break; }
                alpha[b] = sp->value();
                dec = sp->decimals();
            }
            if (ok) m_p->acoustic().setObstacleRow(r + 1, on->isChecked(),
                                                   alpha, dec);
            // 室の一部 (ADR-0017)。表に無い role の手書きの行は、選び直した
            // ときだけ書き換える
            if (auto *cb = qobject_cast<QComboBox *>(
                    m_obsTable->cellWidget(r, 3))) {
                if (cb->currentIndex() != roomRoleShown(r + 1))
                    m_p->acoustic().setRoomFill(r + 1, cb->currentIndex());
            }
        }
    }
    // 幾何音響ソルバーの設定 (ADR-0013)。利用者が動かした項目だけを反映する
    // (表示の丸め以上に値が変わったときだけ — refresh が表示した値を書き
    // 戻して手書きの細かい値を潰さないため)。既定値にした項目は「未設定」に
    // 戻してキーを書かない。
    {
        AcousticOpts::GaParams &g = m_p->acoustic().ga;
        const AcousticOpts::GaParams d;
        auto moved = [](double w, double m, int dec) {
            return std::abs(w - m) > 0.5 * std::pow(10.0, -dec);
        };
        if (m_gaOrder->value() != g.imageOrder) {
            g.imageOrder = m_gaOrder->value();
            g.hasImageOrder = g.imageOrder != d.imageOrder;
        }
        if (m_gaRays->value() != g.rays) {
            g.rays = m_gaRays->value();
            g.hasRays = g.rays != d.rays;
        }
        if (!g.scatteringIsArray
            && moved(m_gaScatter->value(), g.scattering, m_gaScatter->decimals())) {
            g.scattering = m_gaScatter->value();
            g.hasScattering = g.scattering != d.scattering;
        }
        if (m_gaAir->isChecked() != g.airAbsorption) {
            g.airAbsorption = m_gaAir->isChecked();
            g.hasAir = g.airAbsorption != d.airAbsorption;
        }
        if (m_gaDiffr->isChecked() != g.diffraction) {
            g.diffraction = m_gaDiffr->isChecked();
            g.hasDiffraction = g.diffraction != d.diffraction;
        }
        // 手書きの範囲外の値は、動かすまでそのまま残す (ソルバーが理由を出して止まる)
        if (m_gaDiffrOrder->value() != std::clamp(g.diffractionOrder, 1, 4)) {
            g.diffractionOrder = m_gaDiffrOrder->value();
            g.hasDiffractionOrder = g.diffractionOrder != d.diffractionOrder;
        }
        if (m_gaDiffrRefl->value() != std::clamp(g.diffractionRefl, 0, 5)) {
            g.diffractionRefl = m_gaDiffrRefl->value();
            g.hasDiffractionRefl = g.diffractionRefl != d.diffractionRefl;
        }
        m_gaDiffrOrder->setEnabled(g.diffraction);   // 稜線の回折オフでは効かない
        if (m_gaDiffrGap->isChecked() != g.diffractionGap) {
            g.diffractionGap = m_gaDiffrGap->isChecked();
            g.hasDiffractionGap = g.diffractionGap != d.diffractionGap;
        }
        if (m_gaDiffrRoom->isChecked() != g.diffractionRoom) {
            g.diffractionRoom = m_gaDiffrRoom->isChecked();
            g.hasDiffractionRoom = g.diffractionRoom != d.diffractionRoom;
        }
        m_gaDiffrRoom->setEnabled(g.diffraction);
        m_gaDiffrGap->setEnabled(g.diffraction && g.diffractionOrder >= 2);
        m_gaDiffrRefl->setEnabled(g.diffraction && g.diffractionOrder >= 3);
        if (moved(m_gaTemp->value(), g.temperatureC, m_gaTemp->decimals())) {
            g.temperatureC = m_gaTemp->value();
            g.hasTemp = g.temperatureC != d.temperatureC;
        }
        if (moved(m_gaHumid->value(), g.humidityPct, m_gaHumid->decimals())) {
            g.humidityPct = m_gaHumid->value();
            g.hasHumid = g.humidityPct != d.humidityPct;
        }
        if (moved(m_gaPress->value(), g.pressureKpa, m_gaPress->decimals())) {
            g.pressureKpa = m_gaPress->value();
            g.hasPress = g.pressureKpa != d.pressureKpa;
        }
        if (m_gaRadiusAuto->isChecked() == g.hasRadius) g.hasRadius = !m_gaRadiusAuto->isChecked();
        if (g.hasRadius && moved(m_gaRadius->value(), g.receiverRadiusM, m_gaRadius->decimals()))
            g.receiverRadiusM = m_gaRadius->value();
        if (m_gaDurAuto->isChecked() == g.hasDuration) g.hasDuration = !m_gaDurAuto->isChecked();
        if (g.hasDuration && moved(m_gaDur->value(), g.durationS, m_gaDur->decimals()))
            g.durationS = m_gaDur->value();
    }
    m_p->touch();
}

// 表の「室の一部」に出す選択肢の番号 (0 = 指定なし、1..4 = role)
int AcousticSolverTab::roomRoleShown(int geometry) const
{
    const AcousticOpts::RoomFill *f = m_p->acoustic().roomFillRow(geometry);
    return (f && f->role >= 1 && f->role <= 4) ? f->role : 0;
}

// 障害物の材質表を geometries() に合わせて作り直す (model → widgets)。
// モデルは書き換えない — 格納は apply() が行う (キー省略時のバイト一致を
// 壊さないため)。
void AcousticSolverTab::refreshObsTable()
{
    const QVector<Geometry> &gs = m_p->geometries();
    const int rows = gs.size();

    if (m_obsTable->rowCount() != rows) m_obsTable->setRowCount(rows);
    for (int r = 0; r < rows; ++r) {
        const AcousticOpts::ObstacleMaterial *mat =
            m_p->acoustic().obstacleRow(r + 1);

        auto *no = new QTableWidgetItem(QString::number(r + 1));
        no->setFlags(no->flags() & ~Qt::ItemIsEditable);
        no->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_obsTable->setItem(r, 0, no);

        auto *shape = new QTableWidgetItem(
            gs[r].name.isEmpty()
                ? QStringLiteral("shape %1").arg(gs[r].shape)
                : QStringLiteral("%1 (shape %2)").arg(gs[r].name).arg(gs[r].shape));
        shape->setFlags(shape->flags() & ~Qt::ItemIsEditable);   // .ofd 側が正
        m_obsTable->setItem(r, 1, shape);

        auto *on = qobject_cast<QCheckBox *>(m_obsTable->cellWidget(r, 2));
        if (!on) {
            on = new QCheckBox(m_obsTable);
            m_obsTable->setCellWidget(r, 2, on);
            connect(on, &QCheckBox::toggled, this, [this](bool) { apply(); });
        }
        const bool enabled = mat && mat->extra.value("enabled").toBool(true);
        on->setChecked(enabled);

        auto *room = qobject_cast<QComboBox *>(m_obsTable->cellWidget(r, 3));
        if (!room) {
            room = new QComboBox(m_obsTable);
            for (const char *k : { "acs_room_no", "acs_room_ceiling",
                                   "acs_room_side", "acs_room_rear",
                                   "acs_room_floor" })
                room->addItem(I18n::tr(k));
            room->setToolTip(I18n::tr("acs_room_note"));
            m_obsTable->setCellWidget(r, 3, room);
            connect(room, &QComboBox::currentIndexChanged, this,
                    [this](int) { apply(); });
        }
        room->setCurrentIndex(roomRoleShown(r + 1));
        // 使えない形状では選ばせない (指定済みなら外せるように残す)
        // 三角形メッシュの室 (ADR-0019) とは同時に使えない
        room->setEnabled((roomfill::shapeAllowed(gs[r].shape)
                          && m_p->acoustic().roomMesh.isEmpty())
                         || m_p->acoustic().roomFillRow(r + 1));
        // 材質の行が無い「室の一部」は、実際に使われる壁の吸音率を見せる
        const AbsorptionRow *wall = nullptr;
        for (const AbsorptionRow &w : m_p->acoustic().absorption)
            if (!mat && !wall && w.enabled && roomRoleShown(r + 1) == w.role
                && w.role >= 1 && w.role <= 4)
                wall = &w;
        for (int b = 0; b < 6; ++b) {
            auto *sp = qobject_cast<QDoubleSpinBox *>(
                m_obsTable->cellWidget(r, 4 + b));
            if (!sp) {
                sp = new QDoubleSpinBox(m_obsTable);
                sp->setRange(0.0, 1.0);          // 吸音率の定義域 (ソルバーもクランプ)
                sp->setDecimals(2);
                sp->setSingleStep(0.05);
                m_obsTable->setCellWidget(r, 4 + b, sp);
                connect(sp, &QDoubleSpinBox::valueChanged, this,
                        [this](double) { apply(); });
            }
            sp->setValue(mat ? mat->alpha[b] : wall ? wall->alpha[b] : 0.0);
            sp->setEnabled(enabled);             // 剛体の行は α を編集させない
        }
    }
    // geometry が無い .ofd では表の代わりに理由を出す (空表を放置しない)
    m_obsTable->setVisible(rows > 0);
    if (rows == 0) m_obsTable->setToolTip(I18n::tr("acs_obs_none"));
    else m_obsTable->setToolTip(I18n::tr("acs_obs_note"));
}

// feed 表を .ofd の feed 行に合わせて作り直す (model → widgets)。
// モデル (feedDrives) は書き換えない — 足りない行は既定値で表示するだけで、
// 実際の格納は apply() が行う (キー省略時のバイト一致を壊さないため)。
void AcousticSolverTab::refreshFeedTable()
{
    const QVector<Feed> &feeds = m_p->feeds();
    const QVector<AcousticOpts::FeedDrive> &fd = m_p->acoustic().feedDrives;
    const int rows = feeds.size();

    if (m_feedTable->rowCount() != rows) m_feedTable->setRowCount(rows);
    for (int r = 0; r < rows; ++r) {
        const AcousticOpts::FeedDrive drv =
            (r < fd.size()) ? fd[r] : AcousticOpts::FeedDrive{};

        auto *no = new QTableWidgetItem(QString::number(r + 1));
        no->setFlags(no->flags() & ~Qt::ItemIsEditable);
        no->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_feedTable->setItem(r, 0, no);

        auto *pos = new QTableWidgetItem(
            QStringLiteral("%1, %2, %3").arg(feeds[r].x).arg(feeds[r].y)
                .arg(feeds[r].z));
        pos->setFlags(pos->flags() & ~Qt::ItemIsEditable);   // .ofd 側が正
        m_feedTable->setItem(r, 1, pos);

        // 値域は契約 (ADR-0010 Decision 7) と同じ。範囲外はソルバーが
        // 非零終了するので、UI 側で入力できないようにしておく。
        auto *gain = qobject_cast<QDoubleSpinBox *>(
            m_feedTable->cellWidget(r, 2));
        if (!gain) {
            gain = new QDoubleSpinBox(m_feedTable);
            gain->setRange(-1000.0, 1000.0);
            gain->setDecimals(3);
            gain->setSingleStep(0.1);
            m_feedTable->setCellWidget(r, 2, gain);
            connect(gain, &QDoubleSpinBox::valueChanged, this,
                    [this](double) { apply(); });
        }
        auto *delay = qobject_cast<QDoubleSpinBox *>(
            m_feedTable->cellWidget(r, 3));
        if (!delay) {
            delay = new QDoubleSpinBox(m_feedTable);
            delay->setRange(0.0, 1000.0);      // 表は ms (契約は 0..1 s)
            delay->setDecimals(2);
            delay->setSingleStep(1.0);
            m_feedTable->setCellWidget(r, 3, delay);
            connect(delay, &QDoubleSpinBox::valueChanged, this,
                    [this](double) { apply(); });
        }
        gain->setValue(drv.gain);
        delay->setValue(drv.delaySec * 1000.0);

        // 指向性 (ADR-0014) と向き。手書きの数値・配列は「ファイルの値」と
        // して表示し、利用者が別の項目を選ぶまで apply() は触らない。
        QWidget *aimW = m_feedTable->cellWidget(r, 5);
        if (!aimW) {
            aimW = new QWidget(m_feedTable);
            auto *hl = new QHBoxLayout(aimW);
            hl->setContentsMargins(0, 0, 0, 0);
            hl->setSpacing(2);
            for (int c = 0; c < 3; ++c) {
                auto *sp = new QDoubleSpinBox(aimW);
                sp->setObjectName(QStringLiteral("aim%1").arg(c));
                sp->setRange(-1000.0, 1000.0);   // 長さは無関係 (正規化される)
                sp->setDecimals(3);
                sp->setSingleStep(0.1);
                sp->setToolTip(I18n::tr("acs_aim_note"));
                hl->addWidget(sp);
                connect(sp, &QDoubleSpinBox::valueChanged, this,
                        [this](double) { apply(); });
            }
            m_feedTable->setCellWidget(r, 5, aimW);
        }
        auto *dir = qobject_cast<QComboBox *>(m_feedTable->cellWidget(r, 4));
        if (!dir) {
            dir = new QComboBox(m_feedTable);
            for (int i = 0; i < kDirPresetCount; ++i)
                dir->addItem(I18n::tr(kDirPresets[i].key));
            dir->addItem(I18n::tr("acs_dir_custom"));
            dir->setToolTip(I18n::tr("acs_dir_note"));
            m_feedTable->setCellWidget(r, 4, dir);
            connect(dir, &QComboBox::currentIndexChanged, this,
                    [this, aimW](int idx) {
                if (m_updating) return;
                QDoubleSpinBox *sp[3];
                bool zero = true;
                for (int c = 0; c < 3; ++c) {
                    sp[c] = aimW->findChild<QDoubleSpinBox *>(
                        QStringLiteral("aim%1").arg(c));
                    if (sp[c] && sp[c]->value() != 0.0) zero = false;
                }
                // 無指向へ戻したら向きも消す (行が既定に戻り、旧ファイルと
                // バイト一致)。無指向から切り替えて向きが 0 なら +X を入れる
                // (向きの無い指向性はソルバーが非零終了するため — 見える
                // 形で入れるので利用者がすぐ直せる)。
                for (int c = 0; c < 3; ++c) {
                    if (!sp[c]) continue;
                    const QSignalBlocker block(sp[c]);
                    if (idx == 0) sp[c]->setValue(0.0);
                    else if (zero && idx < kDirCustom)
                        sp[c]->setValue(c == 0 ? 1.0 : 0.0);
                }
                aimW->setEnabled(idx != 0);
                apply();
            });
        }
        {
            const int di = dirPresetIndex(drv.directivity);
            if (auto *im = qobject_cast<QStandardItemModel *>(dir->model()))
                if (QStandardItem *it = im->item(kDirCustom))
                    it->setEnabled(di == kDirCustom);   // 選べない (表示専用)
            const QSignalBlocker block(dir);
            dir->setCurrentIndex(di);
            dir->setToolTip(di == kDirCustom
                ? I18n::tr("acs_dir_note") + QStringLiteral("\n\n")
                      + dirValueText(drv.directivity)
                : I18n::tr("acs_dir_note"));
            for (int c = 0; c < 3; ++c)
                if (auto *sp = aimW->findChild<QDoubleSpinBox *>(
                        QStringLiteral("aim%1").arg(c))) {
                    const QSignalBlocker b2(sp);
                    sp->setValue(drv.hasAim ? drv.aim[c] : 0.0);
                }
            aimW->setEnabled(di != 0 || drv.hasAim);
        }
    }
    // feed が無い .ofd では表の代わりに理由を出す (空表を放置しない)
    m_feedTable->setVisible(rows > 0);
    if (rows == 0) m_feedTable->setToolTip(I18n::tr("acs_feeds_none"));
    else m_feedTable->setToolTip(I18n::tr("acs_feeds_note"));
}

void AcousticSolverTab::refresh()
{
    m_updating = true;
    const OperaAcousticSettings &s = m_p->operaAcoustic();
    m_backend->setCurrentIndex(
        qBound(0, s.solverBackend, m_backend->count() - 1));
    m_execPath->setText(s.solverExecutable);
    m_threads->setValue(s.solverThreads);
    m_processes->setValue(s.solverProcesses);
    m_multiSource->setChecked(m_p->acoustic().multiSource);
    m_angleDep->setChecked(m_p->acoustic().angleDependentAbsorption);
    m_fdImp->setChecked(m_p->acoustic().frequencyDependentImpedance);
    refreshFeedTable();
    refreshObsTable();
    {   // 幾何音響ソルバーの設定 (ADR-0013) — 未設定の項目はソルバー既定を表示
        const AcousticOpts::GaParams &g = m_p->acoustic().ga;
        m_gaOrder->setValue(g.imageOrder);
        m_gaRays->setValue(g.rays);
        m_gaScatter->setValue(g.scattering);
        m_gaScatter->setEnabled(!g.scatteringIsArray);
        m_gaScatter->setToolTip(g.scatteringIsArray ? I18n::tr("acs_ga_scatter_array")
                                                    : QString());
        m_gaAir->setChecked(g.airAbsorption);
        m_gaDiffr->setChecked(g.diffraction);
        m_gaDiffrOrder->setValue(g.diffractionOrder);
        m_gaDiffrOrder->setEnabled(g.diffraction);
        m_gaDiffrRefl->setValue(g.diffractionRefl);
        m_gaDiffrRefl->setEnabled(g.diffraction && g.diffractionOrder >= 3);
        m_gaDiffrRoom->setChecked(g.diffractionRoom);
        m_gaDiffrRoom->setEnabled(g.diffraction);
        m_gaDiffrGap->setChecked(g.diffractionGap);
        m_gaDiffrGap->setEnabled(g.diffraction && g.diffractionOrder >= 2);
        m_gaTemp->setValue(g.temperatureC);
        m_gaHumid->setValue(g.humidityPct);
        m_gaPress->setValue(g.pressureKpa);
        for (QDoubleSpinBox *sp : { m_gaTemp, m_gaHumid, m_gaPress })
            sp->setEnabled(g.airAbsorption);      // 空気吸収オフでは効かない
        m_gaRadiusAuto->setChecked(!g.hasRadius);
        m_gaRadius->setValue(g.receiverRadiusM);
        m_gaRadius->setEnabled(g.hasRadius);
        m_gaDurAuto->setChecked(!g.hasDuration);
        m_gaDur->setValue(g.durationS);
        m_gaDur->setEnabled(g.hasDuration);
    }
    // 外部プロセス設定は ExternalFDTD / ExternalGeometric のみ
    const bool ext = s.solverBackend == 3 || s.solverBackend == 4;
    m_extGroup->setVisible(ext);
    if (ext) updateResolution();
    m_updating = false;
    // 低域 RIR の既定 (直近のソルバー結果) と実行可否を更新する。
    // m_updating を解いた後に呼ぶ (中でウィジェットを触るため)。
    updateHybridUi();
}

void AcousticSolverTab::updateResolution()
{
    const QString path =
        AcousticRunner::resolveSolver(configFrom(m_p->operaAcoustic()));
    if (path.isEmpty()) {
        m_resolved->setText(I18n::tr("acs_resolved_none"));
        m_btnRun->setEnabled(false);
    } else {
        m_resolved->setText(path);
        m_btnRun->setEnabled(!m_runner->isRunning() && !m_hyBusy);
    }
}

// ── 実行 ────────────────────────────────────────────────────────────────────
// ソルバーは `solver <working_dir> [<input_file>]` で起動する契約なので、
// 現在のプロジェクトを .ofd (+ .ofdx サイドカー) として書き出して渡す。
// 保存済みプロジェクトは <プロジェクトフォルダ>/acoustic_run/ を作業
// ディレクトリにする (元の .ofd を上書きしない / 出力 RIR が
// プロジェクトの近くに残り、一括可聴化の自動割当から辿れる)。
// 未保存なら一時ディレクトリを使う (保存を強制しない)。
QString AcousticSolverTab::prepareRunInput(QString *workingDir, QString *err,
                                           const QString &subDir)
{
    const QString projPath = m_p->filePath();
    const QString base = projPath.isEmpty()
        ? QStringLiteral("untitled")
        : QFileInfo(projPath).completeBaseName();
    QString dir = projPath.isEmpty()
        ? scratchDir(QStringLiteral("openfdtd-x-acoustics"))
        : QDir(QFileInfo(projPath).path())
              .absoluteFilePath(QStringLiteral("acoustic_run"));
    // 前回の結果を消す前に占有する (ハイブリッドの 2 段は同じ親フォルダー)
    if (!m_runner->reserve(dir)) {
        if (err) *err = I18n::tr("run_dir_busy").arg(QDir::toNativeSeparators(dir));
        return QString();
    }
    // ハイブリッド実行は 2 つのソルバーが同じ名前の契約ファイル
    // (rir.wav / metadata.json) を出すので、段ごとに別ディレクトリへ分ける
    if (!subDir.isEmpty()) dir = QDir(dir).absoluteFilePath(subDir);

    if (!QDir().mkpath(dir)) {
        if (err) *err = I18n::tr("acs_prep_mkdir").arg(dir);
        m_runner->unreserve();
        return QString();
    }
    // 前回実行の契約ファイルを消す (失敗した実行で古い RIR を拾わないため)
    QDir d(dir);
    const QStringList stale = d.entryList(
        QStringList{ "rir*.wav", "metadata.json", "metrics.json",
                     "solver.log" }, QDir::Files);
    for (const QString &f : stale) d.remove(f);

    const QString ofd = d.absoluteFilePath(base + ".ofd");
    QString e;
    if (!OfdIO::save(ofd, *m_p, &e)) {
        if (err) *err = I18n::tr("acs_prep_fail").arg(e);
        m_runner->unreserve();
        return QString();
    }
    // 吸音率などの音響設定は .ofdx サイドカー側にある (ソルバーが読む)
    if (!OfdxIO::save(d.absoluteFilePath(base + ".ofdx"), *m_p, &e)) {
        if (err) *err = I18n::tr("acs_prep_fail").arg(e);
        m_runner->unreserve();
        return QString();
    }
    if (workingDir) *workingDir = dir;
    return ofd;
}

bool AcousticSolverTab::preflightOk()
{
    const QStringList bad = preflight::acousticRunProblems(*m_p);
    if (bad.isEmpty()) return true;

    // ソルバーは同じ条件を非零終了で弾くが、理由がログにしか出ない。
    // 起動する前に画面で直せる形にして止める。
    QStringList lines;
    lines << I18n::tr("acs_preflight_head");
    for (const QString &b : bad) lines << QStringLiteral("• ") + b;
    m_log->appendPlainText(lines.join(QStringLiteral("\n")));
    m_hyResult->setText(lines.join(QStringLiteral("\n")));
    m_hyResult->setVisible(true);
    m_status->setText(I18n::tr("acs_status_done_ng"));
    // タブは切り替えない — 押した場所にメッセージを残す (切り替えると
    // 理由が見えなくなる)。直し先はメッセージ本文が名指ししている。
    return false;
}

void AcousticSolverTab::startSolver()
{
    if (m_runner->isRunning() || m_hyBusy) return;
    m_log->clear();
    if (!preflightOk()) return;

    QString dir, err;
    const QString input = prepareRunInput(&dir, &err);
    if (input.isEmpty()) {
        m_log->appendPlainText(err);
        m_status->setText(I18n::tr("acs_status_done_ng"));
        return;
    }
    m_log->appendPlainText(I18n::tr("acs_prep_wrote").arg(input, dir));

    m_status->setText(I18n::tr("acs_status_running"));
    m_btnRun->setEnabled(false);
    m_btnStop->setEnabled(true);
    AcousticRunConfig cfg = configFrom(m_p->operaAcoustic());
    cfg.workingDir = dir;
    cfg.inputFile = input;
    cfg.roomMesh = !m_p->acoustic().roomMesh.isEmpty();
    m_runSolver = AcousticRunner::resolveSolver(cfg);
    m_runner->start(cfg);
}

void AcousticSolverTab::stopSolver()
{
    m_runner->stop();
}

// ── ハイブリッド実行 (FDTD → 幾何音響 → 合成) ──────────────────────────────
void AcousticSolverTab::startHybridRun()
{
    // 一括 (①→②→合成)。片方だけ走らせる場合は startHybridStage を直接呼ぶ。
    if (m_runner->isRunning() || m_hybridPhase != 0 || m_hyBusy) return;
    // 先に両方のバイナリを解決して、片方しか無い状態で走り出さないようにする
    const QString fdtdBin =
        AcousticRunner::resolveSolverForHybrid(AcousticBackend::ExternalFDTD);
    const QString gaBin = AcousticRunner::resolveSolverForHybrid(
        AcousticBackend::ExternalGeometric);
    if (fdtdBin.isEmpty() || gaBin.isEmpty()) {
        m_hyResult->setText(I18n::tr("acs_hy_missing_solver")
                                .arg(fdtdBin.isEmpty()
                                         ? I18n::tr("acs_hy_solver_fdtd")
                                         : I18n::tr("acs_hy_solver_ga")));
        m_hyResult->setVisible(true);
        return;
    }
    m_log->clear();
    if (!preflightOk()) return;
    startHybridStage(1);
}

// phase: 1 = 低域 (一括の第 1 段) / 2 = 高域 (一括の第 2 段)
//        3 = 低域のみ / 4 = 高域のみ (それぞれ欄を埋めて終わる)
void AcousticSolverTab::startHybridStage(int phase)
{
    if (m_runner->isRunning() || m_hyBusy || (m_hybridPhase != 0 && phase != 2)) return;
    const bool low = (phase == 1 || phase == 3);
    const AcousticBackend backend = low ? AcousticBackend::ExternalFDTD
                                        : AcousticBackend::ExternalGeometric;
    const QString bin = AcousticRunner::resolveSolverForHybrid(backend);
    if (bin.isEmpty()) {
        m_hyResult->setText(I18n::tr("acs_hy_missing_solver")
                                .arg(I18n::tr(low ? "acs_hy_solver_fdtd"
                                                  : "acs_hy_solver_ga")));
        m_hyResult->setVisible(true);
        return;
    }

    QString dir, err;
    const QString input = prepareRunInput(
        &dir, &err,
        low ? QStringLiteral("hybrid_fdtd") : QStringLiteral("hybrid_ga"));
    if (input.isEmpty()) {
        m_hyResult->setText(I18n::tr("acs_hy_failed").arg(err));
        m_hyResult->setVisible(true);
        return;
    }
    m_log->appendPlainText(
        I18n::tr(low ? "acs_hy_phase_fdtd" : "acs_hy_phase_ga").arg(bin));
    m_log->appendPlainText(I18n::tr("acs_prep_wrote").arg(input, dir));

    m_hybridPhase = phase;
    // 一括の第 1 段では両方の欄を作り直す。片側のみの実行はもう片方を残す。
    if (phase == 1) { m_hyLow->clear(); m_hyHigh->clear(); }
    else if (phase == 3) m_hyLow->clear();
    else if (phase == 4) m_hyHigh->clear();
    m_btnRun->setEnabled(false);
    m_btnStop->setEnabled(true);
    m_status->setText(I18n::tr("acs_status_running"));
    updateHybridUi();          // 実行中はハイブリッド系のボタンを全て無効化

    AcousticRunConfig cfg;
    cfg.backend = backend;
    cfg.executable = bin;
    cfg.threads = m_p->operaAcoustic().solverThreads;
    // 幾何音響は MPI を使わない
    cfg.processes = low ? m_p->operaAcoustic().solverProcesses : 1;
    cfg.workingDir = dir;
    cfg.inputFile = input;
    cfg.roomMesh = !m_p->acoustic().roomMesh.isEmpty();
    m_runSolver = bin;
    m_runner->start(cfg);
}

void AcousticSolverTab::advanceHybridRun(bool ok)
{
    if (m_hybridPhase == 0) return;
    const int phase = m_hybridPhase;

    const auto abort = [this](const QString &msg) {
        m_hybridPhase = 0;
        m_hyResult->setText(I18n::tr("acs_hy_failed").arg(msg));
        m_hyResult->setVisible(true);
        updateHybridUi();
        updateResolution();
    };
    if (!ok)
        return abort(m_runner->roomMeshIgnored()
                         ? I18n::tr("acs_no_roommesh").arg(m_runSolver)
                         : I18n::tr(phase == 1 || phase == 3
                                        ? "acs_hy_phase_fdtd_ng"
                                        : "acs_hy_phase_ga_ng"));

    // 片側のみの実行はここで終わり (欄は rirReady が埋めている)
    if (phase == 3 || phase == 4) {
        m_hybridPhase = 0;
        m_hyResult->setText(I18n::tr("acs_hy_stage_done")
                                .arg(I18n::tr(phase == 3 ? "acs_hy_solver_fdtd"
                                                         : "acs_hy_solver_ga"),
                                     (phase == 3 ? m_hyLow : m_hyHigh)->text()));
        m_hyResult->setVisible(true);
        updateHybridUi();
        updateResolution();
        return;
    }

    if (phase == 1) {
        m_hybridPhase = 0;      // startHybridStage の再入ガードを通すため
        startHybridStage(2);    // FDTD 完了 → 幾何音響へ
        return;
    }

    // 幾何音響も完了 → 合成 (両方の RIR は rirReady で欄に入っている)
    m_hybridPhase = 0;
    if (m_hyLow->text().trimmed().isEmpty() ||
        m_hyHigh->text().trimmed().isEmpty())
        return abort(I18n::tr("acs_hy_no_rir"));
    m_hyOut->clear();          // 既定 (低域 RIR の隣) を採り直す
    updateHybridUi();
    buildHybrid(true);         // 合成できたら可聴化の RIR に設定する (一括実行の目的地)
    updateResolution();
}

// ── ハイブリッド RIR 合成 ───────────────────────────────────────────────────
void AcousticSolverTab::updateHybridUi()
{
    if (!m_hyRun) return;
    // 低域が空なら直近のソルバー結果を既定にする (毎回選ばせない)
    if (m_hyLow->text().trimmed().isEmpty() &&
        !m_p->operaAcoustic().rirPath.trimmed().isEmpty())
        m_hyLow->setText(m_p->operaAcoustic().rirPath);

    const QString low = m_hyLow->text().trimmed();
    const QString high = m_hyHigh->text().trimmed();
    const bool busy = (m_hybridPhase != 0) || m_runner->isRunning() || m_hyBusy;
    QString why;
    if (busy)
        why = I18n::tr("acs_status_running");
    else if (low.isEmpty() || !QFileInfo::exists(low))
        why = I18n::tr("acs_hy_need_low");
    else if (high.isEmpty() || !QFileInfo::exists(high))
        why = I18n::tr("acs_hy_need_high");
    m_hyRun->setEnabled(why.isEmpty());
    m_hyRun->setToolTip(why);

    // 一括実行は 2 つのソルバーが両方解決できるときだけ (片方だけで
    // 走り出して途中で止まる、という体験にしない)
    if (m_hyRunAll) {
        const QString fdtdBin = AcousticRunner::resolveSolverForHybrid(
            AcousticBackend::ExternalFDTD);
        const QString gaBin = AcousticRunner::resolveSolverForHybrid(
            AcousticBackend::ExternalGeometric);
        QString whyAll;
        if (busy) whyAll = I18n::tr("acs_status_running");
        else if (fdtdBin.isEmpty())
            whyAll = I18n::tr("acs_hy_missing_solver")
                         .arg(I18n::tr("acs_hy_solver_fdtd"));
        else if (gaBin.isEmpty())
            whyAll = I18n::tr("acs_hy_missing_solver")
                         .arg(I18n::tr("acs_hy_solver_ga"));
        m_hyRunAll->setEnabled(whyAll.isEmpty());
        m_hyRunAll->setToolTip(whyAll.isEmpty()
                                   ? I18n::tr("acs_hy_runall_tip")
                                         .arg(fdtdBin, gaBin)
                                   : whyAll);
        // 片側実行はそのソルバーだけ解決できればよい
        const struct { QPushButton *b; const QString &bin; const char *nameKey;
                       const char *tipKey; }
        kStage[] = {
            { m_hyRunLow,  fdtdBin, "acs_hy_solver_fdtd", "acs_hy_runlow_tip" },
            { m_hyRunHigh, gaBin,   "acs_hy_solver_ga",   "acs_hy_runhigh_tip" },
        };
        for (const auto &st : kStage) {
            if (!st.b) continue;
            QString whyOne;
            if (busy) whyOne = I18n::tr("acs_status_running");
            else if (st.bin.isEmpty())
                whyOne = I18n::tr("acs_hy_missing_solver")
                             .arg(I18n::tr(st.nameKey));
            st.b->setEnabled(whyOne.isEmpty());
            st.b->setToolTip(whyOne.isEmpty()
                                 ? I18n::tr(st.tipKey).arg(st.bin)
                                 : whyOne);
        }
    }

    // 出力先の既定は低域 RIR と同じ場所の hybrid_rir.wav
    if (m_hyOut->text().trimmed().isEmpty() && !low.isEmpty()) {
        const QFileInfo fi(low);
        m_hyOut->setText(
            QDir(fi.absolutePath()).absoluteFilePath(
                QStringLiteral("hybrid_rir.wav")));
    }
}

void AcousticSolverTab::buildHybrid(bool assign)
{
    using namespace ofd::acoustics;
    if (m_hyBusy) return;
    const QString lowPath = m_hyLow->text().trimmed();
    const QString highPath = m_hyHigh->text().trimmed();
    QString outPath = m_hyOut->text().trimmed();
    if (outPath.isEmpty()) {
        const QFileInfo fi(lowPath);
        outPath = QDir(fi.absolutePath()).absoluteFilePath(
            QStringLiteral("hybrid_rir.wav"));
        m_hyOut->setText(outPath);
    }

    const auto fail = [this](const QString &msg) {
        m_hyResult->setText(I18n::tr("acs_hy_failed").arg(msg));
        m_hyResult->setVisible(true);
        m_hyAssign->setEnabled(false);
    };

    const AcousticResult<AudioBuffer> low = QtAcousticAdapter::readWav(lowPath);
    if (!low.success())
        return fail(QStringLiteral("low: ") +
                    QString::fromStdString(low.message()));
    const AcousticResult<AudioBuffer> high =
        QtAcousticAdapter::readWav(highPath);
    if (!high.success())
        return fail(QStringLiteral("high: ") +
                    QString::fromStdString(high.message()));

    // FDTD 側の metadata.json から有効帯域と音源パルスを取る (無ければ
    // 逆フィルタを行わず、その旨を warning として出す — 黙って進めない)
    const QtAcousticAdapter::SolverMetadata meta =
        QtAcousticAdapter::metadataForRir(lowPath);
    // 幾何音響側は valid_band_hz[0] (Schroeder 周波数) を申告する。両方
    // 分かるとクロスオーバーを重なり区間の幾何平均に置ける。
    const QtAcousticAdapter::SolverMetadata gaMeta =
        QtAcousticAdapter::metadataForRir(highPath);
    HybridRirConfig cfg;
    cfg.fdtdFmaxHz = meta.sourceFmaxHz;
    cfg.gaValidLoHz = gaMeta.validBandLoHz;
    cfg.sourceSigmaS = meta.sourceSigmaS;
    cfg.sourceT0S = meta.sourceT0S;
    cfg.firstSampleTimeS = meta.firstSampleTimeS;
    bool okCross = false;
    const double cross = m_hyCross->text().trimmed().toDouble(&okCross);
    if (okCross && cross > 0.0) cfg.crossoverHz = cross;
    if (!(cfg.crossoverHz > 0.0) && !(cfg.fdtdFmaxHz > 0.0))
        return fail(I18n::tr("acs_hy_no_cross"));

    // 2 本で吸音率の意味が揃っているか (ADR-0011)。合成は続けるが黙って
    // 混ぜない
    QStringList notes;
    switch (QtAcousticAdapter::hybridAbsorptionMatch(meta, gaMeta)) {
    case QtAcousticAdapter::AbsorptionMatch::BothOff:
        notes << I18n::tr("acs_hy_absorb_off");
        break;
    case QtAcousticAdapter::AbsorptionMatch::Mismatched:
        notes << I18n::tr("acs_hy_absorb_mixed");
        break;
    case QtAcousticAdapter::AbsorptionMatch::Consistent:
    case QtAcousticAdapter::AbsorptionMatch::Unknown:
        break;
    }
    if (m_hyWarnings > 0) notes << I18n::tr("acs_warn_count").arg(m_hyWarnings);

    // 周波数変換と畳み込みは数秒かかることがあるので、GUI スレッドで回さない
    m_hyBusy = true;
    m_hyAssign->setEnabled(false);
    m_btnRun->setEnabled(false);
    m_hyResult->setText(I18n::tr("acs_hy_building"));
    m_hyResult->setVisible(true);
    updateHybridUi();
    typedef AcousticResult<AudioBuffer> Mix;
    auto lowIn = std::make_shared<AudioBuffer>(low.value());
    auto highIn = std::make_shared<AudioBuffer>(high.value());
    auto info = std::make_shared<HybridRirInfo>();
    auto mix = std::make_shared<Mix>(
        Mix::error(AcousticErrorCode::EmptyInput, "not computed"));
    // 例外をスレッド外へ漏らさない (QThread 内で投げると std::terminate)
    QThread *th = QThread::create([lowIn, highIn, cfg, info, mix] {
        try {
            *mix = buildHybridRir(*lowIn, *highIn, cfg, info.get());
        } catch (const std::exception &e) {
            *mix = Mix::error(AcousticErrorCode::EmptyInput, e.what());
        } catch (...) {
            *mix = Mix::error(AcousticErrorCode::EmptyInput, "unknown exception");
        }
    });
    // 後始末はタブの寿命と切り離す (タブが先に消えても漏れない)
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    const auto inputs = [this] {
        return QStringList{ m_hyLow->text(), m_hyHigh->text(), m_hyOut->text(),
                            m_hyCross->text(), QString::number(m_loadCount) };
    };
    connect(th, &QThread::finished, this,
            [this, inputs, was = inputs(), outPath, assign, info, mix, notes] {
        m_hyBusy = false;
        if (inputs() != was) {
            m_hyResult->setText(I18n::tr("acs_hy_stale"));
            m_hyAssign->setEnabled(!m_hyLastOut.isEmpty());
        } else {
            finishHybrid(outPath, assign, *mix, *info, notes);
        }
        updateHybridUi();
        updateResolution();
    });
    th->start();
}

void AcousticSolverTab::finishHybrid(
    const QString &outPath, bool assign,
    const acoustics::AcousticResult<acoustics::AudioBuffer> &mix,
    const acoustics::HybridRirInfo &info, const QStringList &notes)
{
    const auto fail = [this](const std::string &msg) {
        m_hyResult->setText(
            I18n::tr("acs_hy_failed").arg(QString::fromStdString(msg)));
    };
    if (!mix.success()) return fail(mix.message());
    const acoustics::AcousticResult<bool> w =
        acoustics::writeWavFile(outPath.toStdString(), mix.value());
    if (!w.success()) return fail(w.message());

    QStringList lines;
    lines << I18n::tr("acs_hy_done")
                 .arg(outPath,
                      QString::number(info.crossoverHz, 'f', 1),
                      QString::number(info.outputRateHz, 'f', 0));
    lines << I18n::tr("acs_hy_detail")
                 .arg(QString::number(info.fdtdGainDb, 'f', 2),
                      I18n::tr(info.deconvolved ? "acs_hy_deconv_yes"
                                                : "acs_hy_deconv_no"),
                      QString::number(qulonglong(info.filterLength)));
    for (const std::string &s : info.warnings)
        lines << QStringLiteral("• ") + QString::fromStdString(s);
    lines << notes;
    m_hyResult->setText(lines.join(QStringLiteral("\n")));
    m_hyResult->setVisible(true);
    m_hyLastOut = outPath;
    m_hyAssign->setEnabled(true);
    if (assign) {
        m_p->operaAcoustic().rirPath = outPath;
        m_p->touch();
        emit rirAssigned(outPath);
    }
}
