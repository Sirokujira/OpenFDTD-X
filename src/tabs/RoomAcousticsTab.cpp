// RoomAcousticsTab.cpp
#include "RoomAcousticsTab.h"
#include "TabHelpers.h"
#include "../io/AbsorptionCsv.h"
#include "../io/MeshImporter.h"
#include "../io/MeshDiagnostics.h"
#include "../acoustics/core/AcousticMetrics.h"
#include "../acoustics/qt/QtAcousticAdapter.h"
#include "../core/OperaHalls.h"
#include "../core/Project.h"
#include "../core/RoomFill.h"
#include "../core/RoomMesh.h"
#include "../widgets/MiniPlot.h"
#include "../widgets/SectionBox.h"
#include "../I18n.h"
#include "../acoustics/core/RoomModes.h"
#include "../acoustics/core/StatisticalRir.h"
#include "../acoustics/io/WavWriter.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QPainter>
#include <QPushButton>
#include <QTableWidget>
#include <QTabWidget>
#include <QTextStream>
#include <QThread>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>
#include <memory>

using namespace ofd;
using namespace ofd::roomac;

// ── タブ固有の翻訳キー (rah_) — file-local 登録 (既存 ra_ は I18n.cpp) ──────
namespace {
const bool s_i18n = [] {
    using ofd::I18n;
    // このタブの役割 (どこで何が決まるか — 操作が分かりにくいという報告への対応)
    I18n::reg("rah_role_note",
              "▸ このタブで室の吸音を決めます — 「残響計算 (Sabine)」サブタブの"
              "吸音バジェット (面ごとの α と面積) が残響時間と"
              "「音響解析」タブの材質設定に直結します。\n"
              "▸ 吸音バジェットは .ofdx に保存され、「🔌 音響ソルバ連携」の"
              "実行時に入力としてソルバーへ渡されます (利用は外部ソルバー次第)。",
              "▸ This tab defines the room's absorption — the absorption "
              "budget (per-surface α and area) on the \"Reverb (Sabine)\" "
              "sub-tab drives the reverberation time and the surface "
              "materials on the \"Acoustic\" tab.\n"
              "▸ The budget is stored in the .ofdx sidecar and handed to the "
              "solver as input when you run \"🔌 Acoustic Solver\" (whether "
              "it is used is up to that solver).");
    // ホールプリセット
    I18n::reg("rah_hall_section", "ホールモデル / Hall preset (実測データ)",
              "Hall preset (measured data)");
    I18n::reg("rah_cat_concert", "🎻 コンサートホール (世界)",
              "🎻 Concert halls (world)");
    I18n::reg("rah_cat_opera", "🎭 オペラ対応ホール (日本)",
              "🎭 Opera-ready halls (Japan)");
    I18n::reg("rah_import_3d", "📁 3Dモデル取込", "📁 Import 3D model");
    I18n::reg("rah_col_rt_occ", "RT60(満席)", "RT60 (occupied)");
    I18n::reg("rah_col_g", "G (強さ)", "G (strength)");
    I18n::reg("rah_col_source", "出典", "Source");
    I18n::reg("rah_measured", "実測", "measured");
    I18n::reg("rah_estimated", "推定", "estimated");
    I18n::reg("rah_closed", "休館中", "Closed");
    I18n::reg("rah_col_pit", "オケピット", "Orchestra pit");
    I18n::reg("rah_col_ensemble", "編成", "Ensemble");
    I18n::reg("rah_col_stage", "舞台機構", "Stage machinery");
    I18n::reg("rah_concert_info", "%1 · 体積 %2 m³ · %3 席",
              "%1 · volume %2 m³ · %3 seats");
    I18n::reg("rah_opera_info", "%1年開館 · %2席 · 体積 ~%3 m³",
              "opened %1 · %2 seats · volume ~%3 m³");
    I18n::reg("rah_scenario", "解析シナリオ:", "Scenarios:");
    I18n::reg("rah_scn_pit_balance", "ピット内→客席バランス",
              "Pit → audience balance");
    I18n::reg("rah_scn_singer_pit", "歌手↔ピット相互聴取",
              "Singer ↔ pit mutual hearing");
    I18n::reg("rah_scn_pit_lid", "ピット蓋開閉の影響",
              "Pit-lid open/close effect");
    // 実行経路は音響ソルバ連携タブ (外部音響ソルバーの QProcess 起動) のみ。
    // 幾何音響 (Ray) の内製経路は無いので、ボタン名で名乗らない。
    I18n::reg("rah_run_hall", "▶ 音響ソルバ連携で計算する",
              "▶ Compute via the acoustic solver tab");
    I18n::reg("rah_run_hint",
              "音響ソルバ連携タブへ移動します。バイナリを確認して "
              "▶ 実行 を押すと外部音響ソルバーが動き、算出RIRの指標を"
              "実測値と比較できます。",
              "Switches to the acoustic solver tab. Check the binary, then press "
              "▶ Run to launch the external acoustic solver and compare the "
              "computed RIR metrics against measurements.");
    I18n::reg("rah_cov_ref",
              "▸ 実測 (公表値): RT=%1s · C80=%2dB · G=+%3dB · ITDG=%4ms"
              " — シミュレーションとの検証目標は誤差 ±0.1s / ±0.5dB 以内",
              "▸ Measured (published): RT=%1s · C80=%2dB · G=+%3dB · ITDG=%4ms"
              " — validation target: within ±0.1 s / ±0.5 dB");
    // サブタブ
    I18n::reg("rah_tab_ir", "IR解析 (Schroeder)", "IR analysis (Schroeder)");
    I18n::reg("rah_tab_spatial", "空間印象 IACC/LF", "Spatial IACC/LF");
    I18n::reg("rah_tab_stage", "ステージ/可変音響", "Stage / variable");
    I18n::reg("rah_tab_materials", "吸音材/散乱体DB", "Material DB");
    I18n::reg("rah_tab_reinforce", "電気音響設計", "Reinforcement");
    // IR解析
    I18n::reg("rah_ir_section", "インパルス応答解析 (ISO 3382-1)",
              "IR analysis (ISO 3382-1)");
    I18n::reg("rah_ir_hint",
              "シミュレーションIRまたは実測インパルス応答 (WAV) から Schroeder "
              "逆積分で減衰曲線を算出。実測WAV取込に対応 → シミュレーションとの"
              "検証が可能。",
              "Computes the decay curve by Schroeder backward integration from a "
              "simulated IR or a measured impulse response (WAV). Measured-WAV "
              "import enables validation against the simulation.");
    I18n::reg("rah_ir_source", "IRソース", "IR source");
    I18n::reg("rah_ir_src_meas", "実測WAV (スイープ/バルーン)",
              "Measured WAV (sweep/balloon)");
    I18n::reg("rah_ir_file", "実測ファイル", "Measured file");
    I18n::reg("rah_browse", "参照…", "Browse…");
    I18n::reg("rah_inv_filter", "逆フィルタ", "Inverse filter");
    I18n::reg("rah_ess", "ESS (Exponential Sine Sweep) 逆畳み込み",
              "ESS (exponential sine sweep) deconvolution");
    I18n::reg("rah_harm_sep", "高調波歪分離", "Harmonic-distortion separation");
    I18n::reg("rah_schroeder_section", "Schroeder 減衰曲線",
              "Schroeder decay curve");
    I18n::reg("rah_col_metric", "指標", "Metric");
    I18n::reg("rah_ess_tip",
              "上のファイルを「掃引正弦波を再生して収録した録音」として扱い、"
              "逆畳み込みで線形インパルス応答を取り出してから分析します "
              "(Farina, AES 108th Convention 2000)。測定に使った掃引と同じ "
              "開始/終了周波数と長さを指定してください — 違うと意味のある"
              "結果になりません。",
              "Treats the file above as a recording of a played sine sweep and "
              "extracts the linear impulse response by deconvolution before "
              "analysing it (Farina, AES 108th Convention, 2000). Enter the "
              "same start/end frequency and length as the sweep you used — "
              "anything else gives meaningless results.");
    I18n::reg("rah_harm_tip",
              "逆畳み込みでは N 次高調波が線形応答より T·ln(N)/ln(f2/f1) だけ"
              "前に現れます。その区間を切り出して次数別レベルと THD を出します。",
              "In the deconvolved response the N-th harmonic appears "
              "T·ln(N)/ln(f2/f1) ahead of the linear response. Those slots are "
              "extracted to report per-order levels and the THD.");
    I18n::reg("rah_sweep_params", "掃引 (f1〜f2 / 長さ)",
              "Sweep (f1 – f2 / length)");
    I18n::reg("rah_sweep_off",
              "▸ ESS 逆畳み込みは無効 — ファイルはインパルス応答そのものとして"
              "読み込みます。",
              "▸ ESS deconvolution is off — the file is read as an impulse "
              "response itself.");
    I18n::reg("rah_sweep_pending",
              "▸ ESS 逆畳み込みは有効。「実行」を押すと録音を逆畳み込みしてから"
              "分析します (未実行)。",
              "▸ ESS deconvolution is on. Press \"Run\" to deconvolve the "
              "recording before analysing it (not run yet).");
    I18n::reg("rah_sweep_done",
              "▸ ESS 逆畳み込み済み (%1〜%2 Hz, %3 s)。得られる指標は "
              "「掃引の帯域に制限された」インパルス応答に対する値です "
              "(帯域外は録音に含まれないため復元できません)。",
              "▸ Deconvolved from an ESS (%1–%2 Hz, %3 s). The metrics are "
              "those of an impulse response band-limited to the sweep "
              "range — anything outside it is not in the recording and "
              "cannot be recovered.");
    I18n::reg("rah_sweep_thd", "▸ 高調波歪み THD = %1 % (%2)",
              "▸ Harmonic distortion THD = %1 % (%2)");
    I18n::reg("rah_sweep_nothd",
              "▸ 高調波を切り出せませんでした (掃引が短いか帯域が狭く、"
              "次数どうしが重なっています)。",
              "▸ No harmonic slot could be separated (the sweep is too short "
              "or its range too narrow, so the orders overlap).");
    I18n::reg("rah_inr_check", "帯域内 INR (Impulse-to-Noise Ratio) を表示",
              "Show the per-band INR (impulse-to-noise ratio)");
    I18n::reg("rah_inr_tip",
              "帯域信号のピークと末尾ノイズフロアの差 [dB] (ISO 18233:2006 §3.6)。"
              "ISO 3382-2:2008 §5.3 / Table 1 は EDT に 20 dB、T20 に 35 dB、"
              "T30 に 45 dB を要求する (評価区間の下端よりさらに 10 dB 下まで"
              "ノイズが下がっていること)。実測 IR を解析したときだけ出せる。",
              "Difference between the band peak and the tail noise floor [dB] "
              "(ISO 18233:2006 §3.6). ISO 3382-2:2008 §5.3 / Table 1 requires "
              "20 dB for EDT, 35 dB for T20 and 45 dB for T30 (the noise must "
              "sit a further 10 dB below the bottom of the evaluation range). "
              "Only available once a measured IR has been analysed.");
    I18n::reg("rah_inr_row", "INR [dB]", "INR [dB]");
    I18n::reg("rah_inr_cell_tip",
              "INR = %1 dB — 必要値 EDT %2 / T20 %3 / T30 %4 dB\n"
              "EDT: %5   T20: %6   T30: %7",
              "INR = %1 dB — required EDT %2 / T20 %3 / T30 %4 dB\n"
              "EDT: %5   T20: %6   T30: %7");
    I18n::reg("rah_inr_yes", "足りている", "sufficient");
    I18n::reg("rah_inr_no", "不足", "insufficient");
    I18n::reg("rah_inr_none_band", "なし", "none");
    I18n::reg("rah_inr_measonly",
              "▸ INR は実測 IR を解析したときだけ出せる "
              "(統計推定にはノイズフロアが無いため)。",
              "▸ The INR is only available for an analysed measured IR "
              "(a statistical estimate has no noise floor).");
    I18n::reg("rah_inr_none", "▸ INR を推定できた帯域がない。",
              "▸ The INR could not be estimated in any band.");
    I18n::reg("rah_inr_all_ok",
              "▸ 全帯域が T30 の要求 (45 dB) を満たす (最小 %1 dB)。",
              "▸ Every band meets the T30 requirement of 45 dB "
              "(lowest %1 dB).");
    I18n::reg("rah_inr_short",
              "▸ T30 の 45 dB に足りない帯域: %1 Hz / T20 の 35 dB に"
              "足りない帯域: %2 Hz (最小 INR %3 dB)。"
              "その帯域の減衰時間が「—」なのはこのため — "
              "測定の S/N を上げる (音源出力を上げる・平均回数を増やす) 必要がある。",
              "▸ Bands short of the 45 dB needed for T30: %1 Hz; short of the "
              "35 dB needed for T20: %2 Hz (lowest INR %3 dB). This is why the "
              "decay time reads \"—\" in those bands — the measurement needs a "
              "better signal-to-noise ratio (louder source, more averages).");
    I18n::reg("rah_validation_section", "実測 vs シミュレーション",
              "Measured vs simulation");
    I18n::reg("rah_col_metric1k", "指標 @1kHz", "Metric @1 kHz");
    I18n::reg("rah_col_meas", "実測", "Measured");
    I18n::reg("rah_col_sim", "シミュ", "Sim");
    I18n::reg("rah_col_diff", "差", "Diff");
    I18n::reg("rah_jnd_ok", "JND内", "within JND");
    // 空間印象
    I18n::reg("rah_spatial_section", "空間印象指標 (ISO 3382-1)",
              "Spatial impression (ISO 3382-1)");
    I18n::reg("rah_spatial_hint",
              "音の広がり感 (ASW) と包まれ感 (LEV) を定量評価。LF/LFCは8字マイク、"
              "IACCはバイノーラル受音点 (HRTF) から算出。",
              "Quantifies apparent source width (ASW) and listener envelopment "
              "(LEV). LF/LFC use a figure-8 mic; IACC uses a binaural receiver "
              "(HRTF).");
    I18n::reg("rah_rcv_model", "受音モデル", "Receiver model");
    I18n::reg("rah_fig8", "8字マイク (LF/LFC)", "Figure-8 mic (LF/LFC)");
    I18n::reg("rah_binaural", "バイノーラル (IACC)", "Binaural (IACC)");
    I18n::reg("rah_results_section", "計算結果", "Results");
    I18n::reg("rah_col_value", "値", "Value");
    I18n::reg("rah_col_range", "推奨範囲", "Recommended");
    I18n::reg("rah_col_meaning", "意味", "Meaning");
    I18n::reg("rah_ok", "良", "good");
    I18n::reg("rah_apt", "適", "OK");
    I18n::reg("rah_bqi_note",
              "※ BQI = 1-IACC(E3) (500/1k/2kHz平均)。Beranekのホールランキング"
              "と最も相関の高い指標。",
              "* BQI = 1-IACC(E3) (mean of 500/1k/2 kHz). The metric best "
              "correlated with Beranek's hall ranking.");
    I18n::reg("rah_seatmap_section", "座席別空間印象マップ",
              "Per-seat spatial map");
    I18n::reg("rah_seatmap_hint",
              "側壁に近い席ほどLF大。ヴィンヤード型はテラス背面が側方反射面と"
              "して働く。",
              "Seats near side walls get higher LF. In vineyard halls the "
              "terrace backs act as lateral reflectors.");
    I18n::reg("rah_lf_map_btn", "🗺 LFマップを客席カバレッジに表示",
              "🗺 Show LF map in coverage");
    I18n::reg("rah_bqi_map_btn", "🗺 BQIマップ", "🗺 BQI map");
    // ステージ/可変音響
    I18n::reg("rah_st_section", "ステージ音響支援 (ST)", "Stage support (ST)");
    I18n::reg("rah_st_hint",
              "演奏者が自分と他者の音をどれだけ聞けるか。ステージ上 1m 間隔の"
              "音源・受音点で測定 (ISO 3382-1)。",
              "How well performers hear themselves and each other. Measured with "
              "source/receiver pairs at 1 m spacing on stage (ISO 3382-1).");
    I18n::reg("rah_st_grid", "ステージ上に測定グリッド (1m間隔) を自動配置",
              "Auto-place 1 m measurement grid on stage");
    I18n::reg("rah_st_matrix", "セクション別 (弦/管/打) の相互聴取マトリクス",
              "Mutual-hearing matrix per section (strings/winds/perc)");
    I18n::reg("rah_va_section", "可変音響", "Variable acoustics");
    I18n::reg("rah_va_hint",
              "可動反射板・吸音バナー・電子残響で用途別に音響を切替 (hitaru / "
              "びわ湖ホールの機構転換相当)。",
              "Switch acoustics per use with movable reflectors, absorption "
              "banners and electronic reverberation (as in hitaru / Biwako "
              "Hall).");
    I18n::reg("rah_col_mech", "機構", "Mechanism");
    I18n::reg("rah_col_state", "状態", "State");
    I18n::reg("rah_col_rtchange", "ΔT_mid (1番目 − 2番目)",
              "ΔT_mid (1st − 2nd state)");
    I18n::reg("rah_col_va_area", "面積", "Area");
    I18n::reg("rah_va_now",
              "表の状態での T_mid = %1 s (%2、吸音バジェットから計算)",
              "T_mid in the table's states = %1 s (%2, from the absorption "
              "budget)");
    I18n::reg("rah_va_model_hint",
              "各機構の状態を吸音バジェットの変化として計算します。反射板の"
              "合板・吸音バナーのベロア・舞台床は標準的な吸音率表の値、舞台"
              "開口とピット開口は慣用値 0.25〜0.75 の中央 0.50 です (最も不確かな"
              "入力)。開口の面は総表面積 S には含まれるが吸音バジェットの表には"
              "無い面 (吸音率≈0 として扱われていた面) に置くので、機構を入れると"
              "表だけの値より RT が短く出ることがあります。吸音バナーは側壁の"
              "面積を置き換えます。電子残響は能動系のため計算に含めません。"
              "面積は既定ホール (30×20×12 m) の代表値なので実ホールに合わせて"
              "編集してください。",
              "Each mechanism's state is computed as a change of the absorption "
              "budget. The shell's plywood, the banners' velour and the stage "
              "floor use standard absorption tables; the stage and pit openings "
              "use 0.50, the middle of the customary 0.25-0.75 (the least "
              "certain input). Openings are placed on surface that is part of "
              "the total area S but not listed in the budget (treated as α≈0), "
              "so adding mechanisms can make RT shorter than the budget alone. "
              "Banners replace side-wall area. Electronic reverberation is an "
              "active system and is not included. Areas are typical of the "
              "default hall (30×20×12 m) — edit them to match the real hall.");
    I18n::reg("rah_va_active_na", "能動系 — 計算対象外",
              "Active system — not computed");
    I18n::reg("rah_va_err_area",
              "%1 が覆う %2 m² に対し、同じ向きの面が %3 m² しかありません "
              "(吸音バジェットの面積を確認してください)",
              "%1 covers %2 m² but only %3 m² of that surface exists "
              "(check the absorption budget)");
    I18n::reg("rah_va_warn_surface",
              "注意: 吸音バジェットと機構の面積の合計 %1 m² が総表面積 "
              "S = %2 m² を超えています",
              "Note: budget + mechanism area %1 m² exceeds the total "
              "surface S = %2 m²");
    I18n::reg("rah_va_csv", "CSV 保存", "Save CSV");
    I18n::reg("rah_va_col_case", "構成", "Configuration");
    I18n::reg("rah_va_col_states", "機構の状態", "Mechanism states");
    I18n::reg("rah_va_case_concert", "コンサート", "Concert");
    I18n::reg("rah_va_case_opera", "オペラ", "Opera");
    I18n::reg("rah_va_case_speech", "講演", "Speech");
    I18n::reg("rah_va_case_popular", "ポピュラー", "Popular");
    I18n::reg("rah_va_result_note",
              "%1 で計算 (RT60 [s]、T_mid = 500 Hz と 1 kHz の平均)。"
              "講演とポピュラーは受動構成が同じなので同じ値になります (違いは"
              "拡声系)。電子残響は含めていません。",
              "Computed with %1 (RT60 [s], T_mid = mean of 500 Hz and "
              "1 kHz). Speech and popular share the same passive "
              "configuration, so their values are equal (the difference is "
              "the sound system). Electronic reverberation is not included.");
    I18n::reg("rah_va_stale",
              "入力 (機構・吸音バジェット) が変わったため、一括解析の結果を"
              "消しました。もう一度実行してください。",
              "The inputs (mechanisms or absorption budget) changed, so the "
              "batch result was cleared. Run it again.");
    I18n::reg("rah_va_batch", "▶ 各構成で一括解析 (4ケース)",
              "▶ Batch-run all configs (4 cases)");
    I18n::reg("rah_va_batch_hint",
              "コンサート/オペラ/講演/ポピュラーの構成比較表を出力",
              "Outputs a comparison table for concert/opera/speech/popular");
    I18n::reg("rah_cv_section", "カップルドボリューム", "Coupled volumes");
    I18n::reg("rah_cv_hint",
              "残響室を開閉して二段減衰を作る設計 (ルセルン・フィルハーモニー等)。",
              "Reverberation chambers opened/closed to create double-slope decay "
              "(e.g. Lucerne).");
    I18n::reg("rah_cv_aperture", "結合開口", "Coupling aperture");
    I18n::reg("rah_cv_aperture_unit", "m² (可変 0〜80)", "m² (variable 0–80)");
    I18n::reg("rah_cv_volume", "副室体積", "Chamber volume");
    I18n::reg("rah_cv_detect",
              "二段減衰検出 (T20/T30乖離 + Bayesian減衰分解)",
              "Double-slope detection (T20/T30 divergence + Bayesian decay "
              "decomposition)");
    // 吸音材/散乱体DB
    I18n::reg("rah_mat_section", "吸音材・散乱体データベース",
              "Absorber & scatterer DB");
    I18n::reg("rah_mat_hint",
              "表面材質ごとの吸音率α・散乱係数s をオクターブバンド別に管理。"
              "EASE/ODEON の材質ライブラリ相当。幾何音響では散乱係数が音場の質を"
              "左右する。",
              "Manages absorption α and scattering s per surface material by "
              "octave band. Equivalent to the EASE/ODEON material library; in "
              "geometrical acoustics the scattering coefficient governs sound-"
              "field quality.");
    I18n::reg("rah_mat_search", "🔎 材質を検索…", "🔎 Search materials…");
    I18n::reg("rah_mat_import", "📁 材質DB取込 (.csv/EASE .xhn)",
              "📁 Import DB (.csv/EASE .xhn)");
    I18n::reg("rah_alpha_section", "吸音率 α (オクターブバンド)",
              "Absorption α (octave bands)");
    I18n::reg("rah_col_material", "材質", "Material");
    I18n::reg("rah_add_material", "＋ 材質を追加…", "＋ Add material…");
    I18n::reg("rah_model_unit", "取込モデルの単位", "Unit of the imported model");
    I18n::reg("rah_model_hint",
              "「3Dモデル取込」で室形状 (STL / OBJ / PLY) を読むと、体積 V と "
              "表面積 S を数えて残響計算へ入れます。メッシュのファイルには "
              "単位が入っていないので、上の「取込モデルの単位」で指定して "
              "ください (体積は取り違えると 10⁶〜10⁹ 倍ずれます)。",
              "Import a room shape (STL / OBJ / PLY) with \"Import 3D model\" "
              "and its volume V and surface area S are measured and fed into "
              "the reverberation calculation. Mesh files carry no unit, so "
              "pick one above (getting it wrong scales the volume by 10^6 to "
              "10^9).");
    I18n::reg("rah_model_dlg", "室形状のモデルを開く", "Open a room model");
    I18n::reg("rah_model_fail", "取込に失敗しました: %1",
              "Import failed: %1");
    I18n::reg("rah_model_empty", "三角形が 1 枚もありません。",
              "The file contains no triangles.");
    // 穴があると体積は「数字は出るが体積ではない」— 入れてはいけない
    I18n::reg("rah_model_open",
              "%1 を読みましたが、閉じていないので体積を出せません "
              "(穴のある辺 %2 本 / 3 枚以上が共有する辺 %3 本)。残響計算は "
              "体積と表面積を対で使うため、「表面積も入れていません」 — "
              "片方だけ入れ替えると元の体積と混ざった残響時間が出ます。"
              "閉じたモデルで取り込み直してください。",
              "Read %1, but it is not closed, so no volume can be measured "
              "(%2 boundary edge(s), %3 non-manifold edge(s)). The "
              "reverberation calculation uses volume and surface area "
              "together, so the surface area was not filled in either — "
              "replacing only one of them would mix the imported area with "
              "the previous volume. Please re-import a closed model.");
    I18n::reg("rah_model_ok",
              "%1 を読みました (三角形 %2 枚、単位 %3)。体積 V = %4 m³、"
              "表面積 S = %5 m² を残響計算へ入れました。",
              "Read %1 (%2 triangles, unit %3). Volume V = %4 m3 and surface "
              "area S = %5 m2 were fed into the reverberation calculation.");
    I18n::reg("rah_model_flipped",
              " 面の向きが内向きでした (体積の符号が負)。大きさは同じなので "
              "そのまま使っています。",
              " The faces point inward (the signed volume came out negative). "
              "The magnitude is the same, so it is used as it is.");
    I18n::reg("rah_model_toobig",
              "%1 は三角形が多すぎて (%2 枚) 位相の検査を省略したため、"
              "閉じているかを確認できません。体積も表面積も入れていません。",
              "The topology check on %1 was skipped because it has too many "
              "triangles (%2), so it is unknown whether the mesh is closed. "
              "Neither volume nor surface area was filled in.");
    I18n::reg("rah_model_range",
              "%1 を単位 %2 で読むと体積 %3 m³ / 表面積 %4 m² になり、"
              "入力欄の範囲 (%5〜%6) に入りません。単位の指定が違う可能性が "
              "あります。黙って丸めると欄の数字とここの説明が食い違うので、"
              "入れていません。",
              "Reading %1 with the unit %2 gives a volume of %3 m3 and a "
              "surface area of %4 m2, which fall outside the input range "
              "(%5 to %6). The unit may be wrong. Nothing was filled in, "
              "because silently clamping would make the fields disagree with "
              "this message.");
    I18n::reg("rah_mat_import_hint",
              "取り込める形は「名称, α125, α250, α500, α1k, α2k, α4k」の "
              "CSV / TSV です (区切りは , ; TAB。名称に空白を含められるよう "
              "空白は区切りにしません)。NRC は取り込んだ α から ASTM C423 の "
              "定義で計算します。EASE の .xhn は書式が公開されていないため "
              "取り込めません。",
              "The importable form is \"name, a125, a250, a500, a1k, a2k, "
              "a4k\" as CSV / TSV (separated by , ; or TAB — a space is not a "
              "separator, so names may contain spaces). NRC is computed from "
              "the imported alpha values per ASTM C423. EASE .xhn files cannot "
              "be read because the format is not published.");
    I18n::reg("rah_mat_import_dlg", "吸音率の表を開く",
              "Open an absorption-coefficient table");
    I18n::reg("rah_mat_import_filter",
              "吸音率の表 (*.csv *.txt *.tsv);;すべて (*)",
              "Absorption tables (*.csv *.txt *.tsv);;All files (*)");
    I18n::reg("rah_mat_import_fail",
              "取込に失敗しました: %1 (「名称, α125, α250, α500, α1k, α2k, "
              "α4k」の 7 列が要ります)",
              "Import failed: %1 (seven columns are required: name, a125, "
              "a250, a500, a1k, a2k, a4k)");
    I18n::reg("rah_mat_import_ok", "%1 から %2 材質を取り込みました。",
              "Imported %2 material(s) from %1.");
    I18n::reg("rah_mat_import_skip", " 読めなかった行が %1 行ありました。",
              " %1 row(s) could not be read.");
    // 残響室法では α > 1 が普通に出る。捨てずに、そう出ていることだけ伝える
    I18n::reg("rah_mat_import_over",
              " α が 1 を超える材質が %1 件あります (残響室法 ISO 354 では "
              "試料端部の回折で普通に起こります。値はそのまま保持しています)。",
              " %1 material(s) have alpha above 1 (this is normal in the "
              "reverberation-room method of ISO 354, caused by diffraction at "
              "the specimen edges; the values are kept as they are).");
    I18n::reg("rah_nrc_note",
              "NRC 列は α から計算しています — ASTM C423 の定義で "
              "250/500/1k/2k Hz の平均を 0.05 刻みへ丸めた値です "
              "(125 Hz と 4 kHz は入りません)。吸音の小さい材質はこの丸めで "
              "0.00 になります。",
              "The NRC column is computed from the alpha values: per ASTM "
              "C423 it is the mean over 250/500/1k/2k Hz rounded to the "
              "nearest 0.05 (125 Hz and 4 kHz do not enter). A material with "
              "little absorption therefore rounds to 0.00.");
    I18n::reg("rah_scatter_section", "散乱係数 s (Scattering coefficient)",
              "Scattering coefficient s");
    I18n::reg("rah_scatter_hint",
              "ISO 17497。0=完全鏡面反射、1=完全拡散。幾何音響の反射モデルに直結。",
              "ISO 17497. 0 = fully specular, 1 = fully diffuse. Feeds the "
              "geometrical-acoustics reflection model directly.");
    I18n::reg("rah_col_surface", "表面", "Surface");
    I18n::reg("rah_col_kind", "種別", "Kind");
    I18n::reg("rah_scatter_assign", "表面ごとに散乱係数を割当 (面選択)",
              "Assign scattering per surface (face pick)");
    I18n::reg("rah_scatter_freq", "周波数依存散乱を有効化",
              "Enable frequency-dependent scattering");
    I18n::reg("rah_assign_section", "面への割当", "Surface assignment");
    I18n::reg("rah_col_face", "面", "Face");
    I18n::reg("rah_col_absorber", "吸音材", "Absorber");
    I18n::reg("rah_col_scatterer", "散乱体", "Scatterer");
    // 電気音響設計
    I18n::reg("rah_sr_section", "電気音響設計 (EASE相当)",
              "Sound reinforcement (EASE-like)");
    I18n::reg("rah_sr_hint",
              "スピーカーの配置・向き(エイミング)を最適化し、客席全体で均一な"
              "SPL・高いSTIを実現。拡声系のハウリングマージン(GBF)も評価。",
              "Optimises loudspeaker placement and aiming for uniform SPL and "
              "high STI across the audience. Also evaluates the feedback margin "
              "(GBF) of the reinforcement chain.");
    I18n::reg("rah_ls_section", "スピーカーシステム", "Loudspeaker system");
    I18n::reg("rah_col_model", "機種 (GLL)", "Model (GLL)");
    I18n::reg("rah_col_pos", "位置", "Position");
    I18n::reg("rah_col_aim", "エイミング(方位/仰角)", "Aiming (az/el)");
    I18n::reg("rah_col_gain", "ゲイン", "Gain");
    I18n::reg("rah_add_speaker", "＋ スピーカーを追加…", "＋ Add loudspeaker…");
    I18n::reg("rah_auto_aim", "🎯 自動エイミング最適化",
              "🎯 Auto-aim optimisation");
    I18n::reg("rah_gll_lib", "GLLライブラリ", "GLL library");
    // 無効化の理由は「なぜできないのか」を書く (汎用の「未実装」にしない)
    I18n::reg("rah_aim_why",
        "指向性モデルを持たないため、エイミングを変えても計算に影響しません "
        "(seatMetrics は距離とゲインだけの無指向近似)。最適化しても差が出ない "
        "ので出していません。表のエイミング欄は設計受音点への方向です",
        "There is no directivity model, so aiming cannot change any computed "
        "figure (seatMetrics is omnidirectional, distance and gain only). "
        "Optimising it would produce no difference. The aiming column shows "
        "the direction to the design receiver");
    I18n::reg("rah_gll_why",
        "スピーカーの指向性データ (GLL) を同梱していません。無指向近似のまま "
        "機種名だけ並べると、選んだ機種で結果が変わるように見えてしまいます",
        "No loudspeaker directivity data (GLL) is bundled. Listing model names "
        "while the model stays omnidirectional would suggest the choice "
        "changes the result");
    I18n::reg("rah_delay_section", "遅延・ディレイタワー", "Delay");
    I18n::reg("rah_delay_row", "ディレイ設定", "Delay settings");
    I18n::reg("rah_haas", "距離補正を自動適用 (Haas効果)",
              "Auto distance compensation (Haas effect)");
    I18n::reg("rah_sti_section", "客席カバレッジ / STI マッピング",
              "Coverage / STI mapping");
    I18n::reg("rah_sti_caption", "STI分布 (緑=高明瞭度)",
              "STI map (green = high intelligibility)");
    I18n::reg("rah_gbf_section", "ハウリング余裕 (GBF)",
              "Feedback margin (GBF)");
    I18n::reg("rah_mic_pos", "マイク位置", "Mic position");
    I18n::reg("rah_gbf_hint", "(推奨 >6dB) — リンギング前の余裕",
              "(recommend >6 dB) — margin before ringing");
    I18n::reg("rah_notch", "notch フィルタの候補を出す",
              "Suggest notch filter candidates");
    // **鳴く周波数の予測ではない**ことを必ず併記する
    I18n::reg("rah_notch_note",
        "▸ 室のモード (剛壁・直方体の閉形式) のうち、シュレーダー周波数 %1 Hz "
        "以下のものを候補として出しています。「どの周波数で鳴くかはマイクと "
        "スピーカの位置・指向性を含むループ応答で決まり、ここでは予測して "
        "いません」。提案 Q はモードの半値幅 Δf = 2.2/T60 = %2 Hz から "
        "Q = f/Δf として出した値です (T60(mid) = %3 s を使用)。"
        "面 2 つで往復する軸モードが最も強く、接線 (4 面)・斜め (6 面) の順に "
        "弱くなります。「重なり」は半値幅の中に重なるモードの数です",
        "▸ Listed are the room modes (rigid-wall shoebox closed form) below "
        "the Schroeder frequency %1 Hz. The frequency at which the system "
        "actually rings depends on the loop response including microphone and "
        "loudspeaker placement and directivity, which is not predicted here. "
        "The suggested Q comes from the modal bandwidth "
        "df = 2.2/T60 = %2 Hz as Q = f/df (using T60(mid) = %3 s). "
        "Axial modes (2 surfaces) are the strongest, then tangential (4) and "
        "oblique (6). Coincident counts modes within one bandwidth");
    I18n::reg("rah_lf_caption", "客席面の LF (側方エネルギー比)",
              "LF over the seating area");
    I18n::reg("rah_lf_map_note",
        "▸ 舞台前中央の想定音源から、客席面 (x 0.10L〜0.95L, y 0.08W〜0.92W, "
        "z = 1.2 m) の各点で LF を計算しています。「1 次鏡像法のエコーグラム "
        "だけを使った幾何推定」で、2 次以上の反射・拡散反射は含みません。"
        "色は ISO 3382-1 の望ましい範囲 0.10〜0.35 を赤 (下端) 〜 緑 (上端) に "
        "割り当てたものです。平均 %1 · 範囲 %2 〜 %3",
        "▸ LF is computed at each point of the seating area "
        "(x 0.10L to 0.95L, y 0.08W to 0.92W, z = 1.2 m) from a source at "
        "the front centre of the stage. It is a geometric estimate from the "
        "first-order image-source echogram only; second and higher order and "
        "diffuse reflections are not included. Colour maps the ISO 3382-1 "
        "preferred range 0.10 to 0.35 from red (low) to green (high). "
        "mean %1, range %2 to %3");
    I18n::reg("rah_bqi_map_why",
        "BQI は室ごとの公表値を引いているだけで、客席面の分布を求める模型を "
        "持っていません。分布を描くと持っていない情報を見せることになるため "
        "出していません",
        "BQI here is a published per-hall figure; there is no model for its "
        "variation over the seating area, so no map is drawn");
    I18n::reg("rah_notch_none",
        "候補がありません (室の寸法か T60 が読めません)",
        "No candidates (the room dimensions or T60 cannot be read)");
    I18n::reg("rah_notch_col_f", "周波数 [Hz]", "frequency [Hz]");
    I18n::reg("rah_notch_col_kind", "モード", "mode");
    I18n::reg("rah_notch_col_q", "提案 Q", "suggested Q");
    I18n::reg("rah_notch_col_n", "重なり", "coincident");
    I18n::reg("rah_notch_axial", "軸", "axial");
    I18n::reg("rah_notch_tang", "接線", "tangential");
    I18n::reg("rah_notch_obl", "斜め", "oblique");
    // 出力 (追加ボタン)
    I18n::reg("rah_export_aural", "🎧 各席の可聴化", "🎧 Per-seat auralization");
    I18n::reg("rah_aural_pick_dry", "可聴化するドライ (無響) WAV",
              "Dry (anechoic) WAV to auralize");
    I18n::reg("rah_aural_pick_dir", "各席の RIR と可聴化 WAV の出力先",
              "Output folder for the per-seat RIRs and auralized WAVs");
    I18n::reg("rah_aural_running", "可聴化中… (%1 席)", "Auralizing… (%1 seats)");
    I18n::reg("rah_aural_seat",
              "%1: r = %2 m、拡散音の始まり %3 ms、1 kHz の拡散音/直接音 %4 dB、"
              "出力ピーク %5 dBFS%6",
              "%1: r = %2 m, diffuse onset %3 ms, 1 kHz diffuse/direct %4 dB, "
              "output peak %5 dBFS%6");
    I18n::reg("rah_aural_clip", " — クリップ %1 サンプル", " — %1 samples clipped");
    I18n::reg("rah_aural_resampled", " — RIR を %1 Hz へ変換",
              " — RIR resampled to %1 Hz");
    I18n::reg("rah_aural_seat_fail", "%1: 失敗 — %2", "%1: failed — %2");
    I18n::reg("rah_aural_note",
              "▸ 統計モデルの RIR です (波動計算・音線追跡ではありません): "
              "直接音 (振幅 1/r、到達 r/c) + 1 次鏡像法の反射 (エコーグラムと同じ) + "
              "帯域別 (125 Hz〜4 kHz) の指数減衰する拡散音。拡散音は最初の反射 (ITDG) から"
              "始まり、大きさと減衰は Barron の修正理論の反射音エネルギーと現在の式の "
              "T(f) に従います (1 次反射は別に足すので、初期のエネルギーは Barron より"
              "その分だけ大きくなります)。6 帯域の外の拡散音・2 次以上の反射の時間構造・両耳/指向性は含みません。"
              "席の間で相対レベルを保つため正規化はしていません (絶対音圧ではありません)。"
              "出力先に rir_P1〜P4.wav と <ドライ名>_P1〜P4.wav を書きます — 可聴化タブの"
              "「フォルダから自動割当」は受音点名 P1〜P4 の行へ RIR を割り当てます。",
              "▸ A statistical-model RIR (not a wave or ray simulation): direct sound "
              "(amplitude 1/r, arriving at r/c) + first-order image reflections (the "
              "same as the echogram) + an exponentially decaying diffuse part per "
              "band (125 Hz–4 kHz). The diffuse part starts at the first "
              "reflection (ITDG) and follows Barron's revised-theory reflected "
              "energy and T(f) from the current formula (the first-order "
              "reflections are added on top, so the early energy exceeds Barron's "
              "by that amount). Diffuse sound outside the six bands, "
              "the time structure of higher-order reflections, and binaural/"
              "directivity are not included. Nothing is normalized so the seats keep "
              "their relative levels (this is not an absolute sound pressure). "
              "rir_P1–P4.wav and <dry name>_P1–P4.wav are written to the output "
              "folder — the auralization tab's \"assign from folder\" maps the RIRs "
              "to receivers named P1–P4.");
    I18n::reg("rah_aural_internal", "可聴化が内部エラーで止まりました: %1",
              "Auralization stopped with an internal error: %1");
    I18n::reg("rah_export_ease", "📐 ODEON/EASE 形式エクスポート",
              "📐 Export ODEON/EASE format");
    // ── 表データ / 行ラベル (mock の静的テーブル) ──────────────────────────
    I18n::reg("rah_pit_split", "(分割可)", "(split)");
    I18n::reg("rah_time_s", "時間 [s]", "time [s]");
    I18n::reg("rah_col_recommend", "推奨", "Recommended");
    I18n::reg("rah_on", "ON", "ON");
    I18n::reg("rah_off", "OFF", "OFF");
    I18n::reg("rah_bqi_range", "≥0.55 (優良)", "≥0.55 (excellent)");
    // 空間印象の行
    I18n::reg("rah_lf", "LF (初期側方エネルギー比)",
              "LF (early lateral energy fraction)");
    I18n::reg("rah_lfc", "LFC", "LFC");
    I18n::reg("rah_bqi_row", "1-IACC_E3 (BQI)", "1-IACC_E3 (BQI)");
    I18n::reg("rah_iacc_l", "IACC_L (後期)", "IACC_L (late)");
    I18n::reg("rah_glate", "G_late", "G_late");
    I18n::reg("rah_mean_asw", "ASW (音の幅)", "ASW (source width)");
    I18n::reg("rah_mean_lfc", "同 (余弦重み)", "same (cosine weighted)");
    I18n::reg("rah_mean_bqi", "初期側方反射の質",
              "Quality of early lateral reflections");
    I18n::reg("rah_mean_lev", "LEV (包まれ感)", "LEV (envelopment)");
    I18n::reg("rah_mean_late", "残響エネルギー", "Reverberant energy");
    // ステージ支援 ST の行
    I18n::reg("rah_st_early", "ST_early (ST1)", "ST_early (ST1)");
    I18n::reg("rah_st_late", "ST_late", "ST_late");
    I18n::reg("rah_st_canopy", "上部反射板高さ", "Canopy height");
    I18n::reg("rah_st_m_ensemble", "アンサンブルのしやすさ", "Ease of ensemble");
    I18n::reg("rah_st_m_return", "響きの返り", "Reverberant return");
    I18n::reg("rah_st_m_delay", "初期反射の遅延", "Early-reflection delay");
    // 可変音響の機構
    I18n::reg("rah_va_shell", "音響反射板 (オーケストラシェル)",
              "Acoustic shell (orchestra shell)");
    I18n::reg("rah_va_banner", "吸音バナー (側壁上部)",
              "Absorptive banners (upper side walls)");
    I18n::reg("rah_va_pitlid", "床迫り・オケピット蓋",
              "Stage lift / orchestra-pit lid");
    I18n::reg("rah_va_electronic", "電子残響 (Constellation/ERES相当)",
              "Electronic reverberation (Constellation/ERES-like)");
    I18n::reg("rah_va_deployed", "設置", "Deployed");
    I18n::reg("rah_va_stored", "収納", "Stored");
    I18n::reg("rah_va_unrolled", "展開", "Unrolled");
    I18n::reg("rah_va_rolled", "巻取", "Rolled up");
    I18n::reg("rah_va_concert", "コンサート", "Concert");
    I18n::reg("rah_va_opera", "オペラ", "Opera");
    // 吸音材DB (材質名)
    I18n::reg("rah_m_concrete", "コンクリート打放し", "Bare concrete");
    I18n::reg("rah_m_gypsum", "石膏ボード t12.5", "Gypsum board 12.5 mm");
    I18n::reg("rah_m_wood_floor", "木質フローリング", "Wood flooring");
    I18n::reg("rah_m_carpet", "カーペット (厚手)", "Carpet (thick)");
    I18n::reg("rah_m_gw50", "グラスウール 50mm", "Glass wool 50 mm");
    I18n::reg("rah_m_perf_gw", "有孔ボード + GW", "Perforated board + GW");
    I18n::reg("rah_m_curtain", "音響カーテン", "Acoustic curtain");
    I18n::reg("rah_m_seats_full", "客席 (満席)", "Audience seats (occupied)");
    I18n::reg("rah_m_seats_empty", "客席 (空席)", "Audience seats (empty)");
    // 散乱体DB (表面名 / 種別)
    I18n::reg("rah_s_smooth", "平滑面 (ガラス・塗装)",
              "Smooth surface (glass/paint)");
    I18n::reg("rah_s_smooth_short", "平滑面", "Smooth");
    I18n::reg("rah_s_slight", "軽微な凹凸", "Slight relief");
    I18n::reg("rah_s_qrd", "QRD拡散体", "QRD diffuser");
    I18n::reg("rah_s_poly", "多面体拡散体", "Polyhedral diffuser");
    I18n::reg("rah_s_seats", "客席・不規則面", "Seating / irregular surface");
    I18n::reg("rah_k_specular", "鏡面", "Specular");
    I18n::reg("rah_k_semi", "準鏡面", "Semi-specular");
    I18n::reg("rah_k_diffuse", "拡散", "Diffuse");
    I18n::reg("rah_k_high", "高拡散", "Highly diffuse");
    // 面への割当
    I18n::reg("rah_f_ceiling", "天井", "Ceiling");
    I18n::reg("rah_f_sidewall", "側壁", "Side wall");
    I18n::reg("rah_f_rearwall", "後壁", "Rear wall");
    I18n::reg("rah_f_floor", "床", "Floor");
    I18n::reg("rah_a_panel_t15", "音響パネル T15", "Acoustic panel T15");
    I18n::reg("rah_a_wood_panel", "木質パネル", "Wood panel");
    // 電気音響設計
    I18n::reg("rah_sp_line8", "Line array 8box", "Line array 8box");
    I18n::reg("rah_sp_point", "Point source CD", "Point source CD");
    I18n::reg("rah_sp_front", "Front fill", "Front fill");
    // 残響式 (Fitzroy)
    I18n::reg("rah_fitzroy", "Fitzroy (非均一)", "Fitzroy (non-uniform)");
    // 騒音源内訳
    I18n::reg("rah_ns_section", "騒音源内訳", "Noise source breakdown");
    I18n::reg("rah_ns_hint",
              "暗騒音を構成する騒音源ごとの寄与と対策。チェックを外した行は"
              "対策済み・対象外として扱う。",
              "Per-source contribution to the background noise and its "
              "countermeasure. Unchecked rows are treated as resolved or out "
              "of scope.");
    I18n::reg("rah_ns_col_source", "音源名", "Source");
    I18n::reg("rah_ns_col_level", "寄与 dB(A)", "Contribution dB(A)");
    I18n::reg("rah_ns_col_measure", "対策", "Countermeasure");
    I18n::reg("rah_ns_add", "＋ 行追加", "＋ Add row");
    I18n::reg("rah_ns_del", "− 行削除", "− Delete row");
    I18n::reg("rah_ns_new", "新規騒音源", "New noise source");
    // 音響障害診断: 改善後の再シミュレーション (試算)
    I18n::reg("rah_resim", "▶ 改善後を再シミュレーション",
              "▶ Re-simulate after improvements");
    I18n::reg("rah_resim_hint",
              "提案をすべて適用した場合の試算 (フラッター対象面 α≥0.30 / "
              "エコー対象面 α≥0.40 に引き上げ)。モデルは変更しません。",
              "Estimate with all proposals applied (raises flutter faces to "
              "α≥0.30 and echo faces to α≥0.40). The model is not modified.");
    I18n::reg("rah_resim_result",
              "提案をすべて適用した場合の試算: RT60(mid) %1 s → %2 s ・ "
              "A@1k %3 Sabin → %4 Sabin ・ 検出障害 %5 件 → %6 件",
              "Estimate with all proposals applied: RT60(mid) %1 s → %2 s · "
              "A@1k %3 Sabin → %4 Sabin · defects %5 → %6");

    // ── IR解析 (統計推定 / 実測WAV) ────────────────────────────────────────
    I18n::reg("rah_ir_src_stat", "統計推定 (Sabine/Eyring + Barron)",
              "Statistical (Sabine/Eyring + Barron)");
    I18n::reg("rah_ir_run", "▶ 実測IRを解析", "▶ Analyse measured IR");
    I18n::reg("rah_rcv_shared", "受音点 %1 (「エコーグラム」タブで選択)",
              "Receiver %1 (selected on the “Echogram” tab)");
    I18n::reg("rah_ir_method_stat",
              "▸ 吸音バジェットの帯域別 RT60 から Barron 修正理論の Schroeder "
              "曲線を作り、ISO 3382-1 の回帰区間 (EDT: 0〜−10 dB, T20: −5〜−25 dB, "
              "T30: −5〜−35 dB) を最小二乗で当てて算出。C80/D50/Ts は同理論の"
              "閉形式。%1 · V = %2 m³。FDTD/幾何音響ソルバーの実行結果ではない。",
              "▸ Built from the octave-band RT60 of the absorption budget: the "
              "Barron-model Schroeder curve is fitted by least squares over the "
              "ISO 3382-1 ranges (EDT 0…−10 dB, T20 −5…−25 dB, T30 −5…−35 dB). "
              "C80/D50/Ts come from the closed form of the same theory. %1 · "
              "V = %2 m³. Not the output of an FDTD/geometrical solver.");
    I18n::reg("rah_ir_method_meas",
              "▸ 実測インパルス応答の解析値 (ISO 3382-1, src/acoustics/core)。"
              "動的レンジ不足などで評価できない帯域は「—」。",
              "▸ Values analysed from the measured impulse response "
              "(ISO 3382-1). Bands that cannot be evaluated show “—”.");
    I18n::reg("rah_ir_notloaded",
              "▸ 実測WAVが未読込 (または未解析) のため空欄。ファイルを選んで "
              "[▶ 実測IRを解析] を押すと実解析値で埋まる。",
              "▸ Empty: no measured WAV loaded/analysed yet. Pick a file and "
              "press [▶ Analyse measured IR] to fill it with real values.");
    I18n::reg("rah_ir_status_ok", "解析済: %1", "Analysed: %1");
    I18n::reg("rah_ir_status_err", "解析失敗: %1", "Analysis failed: %1");
    I18n::reg("rah_ir_status_none", "未解析", "Not analysed");
    I18n::reg("rah_t2030_ok", "T20/T30 乖離 %1 % (直線減衰)",
              "T20/T30 divergence %1 % (linear decay)");
    I18n::reg("rah_t2030_warn",
              "⚠ T20/T30 乖離 %1 % — 非線形減衰 (カップルドボリューム等) の疑い",
              "⚠ T20/T30 divergence %1 % — non-linear decay (coupled volume?)");
    I18n::reg("rah_t2030_na", "T20/T30 乖離: 算出不能",
              "T20/T30 divergence: not computable");
    I18n::reg("rah_val_note_ir",
              "▸ 実測列 = 実測IRの解析値、シミュ列 = 吸音バジェットからの統計推定 "
              "(いずれも 1 kHz 帯域)。JND は ISO 3382-1 Table A.1。",
              "▸ Measured column = analysis of the measured IR; Sim column = "
              "statistical estimate from the absorption budget (both at 1 kHz). "
              "JND values from ISO 3382-1 Table A.1.");
    I18n::reg("rah_val_note_pub",
              "▸ 実測列 = ホールプリセットの公表実測値、シミュ列 = 吸音バジェット"
              "からの統計推定 (1 kHz)。プリセットは容積 V だけをモデルへ反映する"
              "ので、両列が同じ室を表すとは限らない。実測IRを読み込むと実測列は"
              "その解析値に置き換わる。JND は ISO 3382-1 Table A.1。",
              "▸ Measured column = published measured data of the hall preset; "
              "Sim column = statistical estimate from the absorption budget "
              "(1 kHz). The preset only feeds the volume V into the model, so "
              "the two columns need not describe the same room. Loading a "
              "measured IR replaces the measured column. JND: ISO 3382-1 A.1.");
    I18n::reg("rah_val_nomeas", "未読込", "not loaded");
    I18n::reg("rah_val_est",
              "* 印はホールの公表値が実測ではなく推定であることを示す。",
              "* marks a published value that is an estimate, not a "
              "measurement.");
    I18n::reg("rah_notcomputed", "未計算", "not computed");
    // ── 空間印象 ────────────────────────────────────────────────────────────
    I18n::reg("rah_spatial_method",
              "▸ LF/LFC は1次鏡像法のエコーグラムに ISO 3382-1 A.2.6 の定義を"
              "適用した幾何推定 (2次以上の反射・拡散反射は未考慮のため参考値)。"
              "G_late は Barron 修正理論の 80 ms 以降エネルギー。IACC 系は両耳"
              "インパルス応答 (HRTF 受音) が必要なため未計算。%1",
              "▸ LF/LFC are geometrical estimates: ISO 3382-1 A.2.6 applied to "
              "the first-order image-source echogram (2nd-order and diffuse "
              "reflections are not included, so treat them as indicative). "
              "G_late is the post-80 ms energy of Barron's revised theory. IACC "
              "metrics need a binaural (HRTF) impulse response and are not "
              "computed. %1");
    I18n::reg("rah_bqi_pub", "ホール公表値 (実測)",
              "published measurement of the hall");
    I18n::reg("rah_bqi_none",
              "BQI はこのホールでは公表値が無く、両耳IRも無いため未計算。",
              "BQI: no published value for this hall and no binaural IR — not "
              "computed.");
    I18n::reg("rah_iacc_need", "両耳IR (HRTF) が必要",
              "needs a binaural (HRTF) IR");
    // ── 電気音響設計 ────────────────────────────────────────────────────────
    I18n::reg("rah_sp_tower", "ディレイタワー", "Delay tower");
    I18n::reg("rah_sp_note",
              "▸ 位置とエイミングはホール寸法から自動配置・自動算出した既定構成 "
              "(機種選択・指向性 GLL・個別ゲインの編集は未対応、相対ゲインは "
              "0 dB)。ディレイタワーは奥行 25 m 以上のときだけ有効にする。",
              "▸ Positions and aiming are auto-derived from the hall dimensions "
              "(model/GLL directivity and per-box gain editing are not "
              "supported; relative gain is 0 dB). The delay tower is enabled "
              "only when the hall is at least 25 m deep.");
    I18n::reg("rah_col_designpt", "設計受音点", "Design point");
    I18n::reg("rah_col_dmain", "d(メイン) [m]", "d(main) [m]");
    I18n::reg("rah_col_dsp", "d(当該SP) [m]", "d(this SP) [m]");
    I18n::reg("rah_col_delay", "ディレイ [ms]", "Delay [ms]");
    I18n::reg("rah_delay_method",
              "▸ Δt = (d(メイン) − d(当該SP)) / c, c = %1 m/s (20 °C 乾燥空気, "
              "ISO 9613-1)。設計受音点は各スピーカーに最も近い解析受音点 P1..P4。"
              "Haas 補正 ON で先行音効果のため +%2 ms する。",
              "▸ Δt = (d(main) − d(this SP)) / c with c = %1 m/s (dry air at "
              "20 °C, ISO 9613-1). The design point is the analysis receiver "
              "P1..P4 closest to each loudspeaker. With Haas compensation on, "
              "+%2 ms is added for the precedence effect.");
    I18n::reg("rah_sti_avg_v", "STI平均 %1", "STI mean %1");
    I18n::reg("rah_sti_sd_v", "±%1 (%2)", "±%1 (%2)");
    I18n::reg("rah_sti_method",
              "▸ 客席面グリッドの各点で、有効なスピーカーまでの距離から Barron "
              "修正理論 + MTF (Houtgast–Steeneken) の STI を算出。無指向近似・"
              "無騒音仮定・拡声系の直接音のみ (自然音源は含まない)。",
              "▸ At each grid point of the audience area the STI is computed "
              "from the distances to the active loudspeakers using Barron's "
              "revised theory + the MTF method (Houtgast–Steeneken). "
              "Omnidirectional approximation, no background noise, "
              "reinforcement direct sound only.");
    I18n::reg("rah_spl_uncal",
              "▸ 絶対 SPL: スピーカー感度・駆動レベルの校正値がモデルに無いため"
              "表示しない (未校正の絶対 SPL は出さない)。相対分布は STI マップを"
              "参照。",
              "▸ Absolute SPL is not shown: the model holds no loudspeaker "
              "sensitivity/drive calibration (uncalibrated absolute SPL is "
              "never displayed). See the STI map for the relative distribution.");
    I18n::reg("rah_mic_auto", "%1, %2, %3 m (演台マイク: 話者の 0.5 m 前方)",
              "%1, %2, %3 m (lectern mic: 0.5 m in front of the talker)");
    I18n::reg("rah_gbf_d0", "D0 話者→最遠聴取点", "D0 talker → farthest seat");
    I18n::reg("rah_gbf_d1", "D1 話者→マイク", "D1 talker → mic");
    I18n::reg("rah_gbf_d2", "D2 スピーカー→最遠聴取点",
              "D2 loudspeaker → farthest seat");
    I18n::reg("rah_gbf_ds", "Ds スピーカー→マイク", "Ds loudspeaker → mic");
    I18n::reg("rah_gbf_ead", "EAD 等価音響距離", "EAD equivalent acoustic dist.");
    I18n::reg("rah_gbf_nag", "NAG 必要音響利得", "NAG needed acoustic gain");
    I18n::reg("rah_gbf_pag", "PAG 可能音響利得", "PAG potential acoustic gain");
    I18n::reg("rah_gbf_margin", "余裕 PAG − NAG", "Margin PAG − NAG");
    I18n::reg("rah_gbf_value", "余裕 (PAG − NAG) = %1 dB",
              "Margin (PAG − NAG) = %1 dB");
    I18n::reg("rah_gbf_na", "余裕: 算出不能", "Margin: not computable");
    I18n::reg("rah_gbf_method",
              "▸ PAG/NAG 標準式 (D. Davis & E. Patronis, \"Sound System "
              "Engineering\", 3rd ed., Focal Press 2006)。NOM=%1, FSM=%2 dB, "
              "EAD=%3 m。マイク (演台) とスピーカーはホール寸法からの自動配置、"
              "最遠聴取点は解析受音点 P1..P4 のうち話者から最も遠い点。",
              "▸ Standard PAG/NAG equations (D. Davis & E. Patronis, \"Sound "
              "System Engineering\", 3rd ed., Focal Press 2006). NOM=%1, "
              "FSM=%2 dB, EAD=%3 m. The lectern mic and the loudspeakers are "
              "auto-placed from the hall dimensions; the farthest seat is the "
              "analysis receiver P1..P4 farthest from the talker.");
    return true;
}();

// 読取専用テーブル生成 (q-table 相当)
QTableWidget *makeStaticTable(QWidget *parent, const QStringList &headers,
                              int rows)
{
    auto *t = new QTableWidget(rows, headers.size(), parent);
    t->setHorizontalHeaderLabels(headers);
    t->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    t->verticalHeader()->setVisible(false);
    t->setEditTriggers(QAbstractItemView::NoEditTriggers);
    t->setMinimumHeight(rows * 30 + 42);
    return t;
}

void setRowCells(QTableWidget *t, int row, const QStringList &cells)
{
    for (int c = 0; c < cells.size(); ++c)
        t->setItem(row, c, new QTableWidgetItem(cells[c]));
}

// バッジ相当のテーブルセル (前景色のみ最小限)
QTableWidgetItem *badgeItem(const QString &text, const char *color)
{
    auto *it = new QTableWidgetItem(text);
    it->setForeground(QColor(color));
    return it;
}

// バッジ相当の QLabel
QLabel *makeBadge(const QString &text, const char *color, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setStyleSheet(
        QStringLiteral("color:%1; font-weight:600;").arg(QLatin1String(color)));
    return l;
}

// 3桁区切り (mock の toLocaleString 相当)
QString groupNum(double v)
{
    return QLocale(QLocale::English).toString(qint64(qRound64(v)));
}

// mock の CSS クラス色 (badge acc / ok / warn / err)
const char kAcc[]  = "#0078D4";
const char kOk[]   = "#2E8B57";
const char kWarn[] = "#B45309";
const char kErr[]  = "#B91C1C";

QLabel *makeHint(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    return l;
}

QCheckBox *makeCheck(const QString &text, bool on, QWidget *parent)
{
    auto *c = new QCheckBox(text, parent);
    c->setChecked(on);
    return c;
}

// 数値セル (右寄せ)
QTableWidgetItem *numItem(const QString &s)
{
    auto *it = new QTableWidgetItem(s);
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}

// 先頭列のチェックボックスセル (mock の <input type="checkbox">)
QTableWidgetItem *checkItem(bool on)
{
    auto *it = new QTableWidgetItem;
    it->setCheckState(on ? Qt::Checked : Qt::Unchecked);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
    return it;
}

// 「値 + 単位」の Row (mock の <input> + <span className="muted">)
QHBoxLayout *unitRow(QWidget *w, const QString &unit, QWidget *parent)
{
    auto *h = new QHBoxLayout();
    h->addWidget(w);
    h->addWidget(new QLabel(unit, parent));
    h->addStretch(1);
    return h;
}

QDoubleSpinBox *plainSpin(QWidget *parent, double lo, double hi, double value)
{
    auto *w = new QDoubleSpinBox(parent);
    w->setRange(lo, hi);
    w->setDecimals(0);
    w->setValue(value);
    w->setMaximumWidth(110);
    return w;
}

// ── ホールプリセットの正規化ビュー ─────────────────────────────────────────
// コンサートホール表 (ConcertHall) とオペラホール表 (OperaHall) は列が違うので、
// 派生表示 (IR解析 / 空間印象 / ステージ …) が共通に使える形へ畳む。
struct HallView {
    QString name, type, info, note;
    double  V = 0;
    double  RT = 0, EDT = 0, C80 = 0, G = 0;
    int     ITDG = 0;
    double  BQI = 0;
    bool    bqiEstimated = false;   // オペラ表は BQI 非公表 → ITDG から推定
    bool    measured = true;        // RT の出典 (実測 / 推定)
    bool    closed = false;
    QString closure, pit, ensemble, stage;
};

HallView currentHallView(bool opera, int concertIdx, int operaIdx)
{
    using ofd::I18n;
    HallView h;
    if (!opera) {
        const ofd::halls::ConcertHall &c = ofd::halls::kConcertHalls[
            qBound(0, concertIdx, ofd::halls::kConcertHallCount - 1)];
        h.name = QString::fromUtf8(c.name);
        h.type = QString::fromUtf8(c.type);
        h.note = QString::fromUtf8(c.note);
        h.info = I18n::tr("rah_concert_info")
                     .arg(QString::fromUtf8(c.dims), groupNum(c.V),
                          groupNum(c.N));
        h.V = c.V;
        h.RT = c.RT; h.EDT = c.EDT; h.C80 = c.C80; h.G = c.G;
        h.ITDG = c.ITDG; h.BQI = c.BQI;
        return h;
    }
    const ofd::halls::OperaHall &o = ofd::halls::kOperaHalls[
        qBound(0, operaIdx, ofd::halls::kOperaHallCount - 1)];
    h.name = QString::fromUtf8(o.name);
    h.type = QString::fromUtf8(o.type);
    h.note = QString::fromUtf8(o.note);
    h.info = I18n::tr("rah_opera_info")
                 .arg(QString::number(o.opened), groupNum(o.seats),
                      groupNum(o.volume_m3));
    h.V = o.volume_m3;
    h.RT = o.RT_occupied; h.EDT = o.EDT; h.C80 = o.C80; h.G = o.G;
    h.ITDG = o.ITDG;
    // BQI 非公表 → コンサート5ホールの傾向 (BQI ≈ 0.70 − 0.005·ITDG) で推定。
    h.BQI = qBound(0.40, 0.70 - 0.005 * o.ITDG, 0.75);
    h.bqiEstimated = true;
    h.measured = o.rtMeasured;
    h.closed = o.closed;
    h.closure = QString::fromUtf8(o.closure);
    h.pit = QString::fromUtf8(o.pitType)
            + (o.pitSplit ? " " + I18n::tr("rah_pit_split") : QString());
    h.ensemble = QString::fromUtf8(o.pitCapacity);
    h.stage = QString::fromUtf8(o.stage);
    return h;
}

// 3 次元距離
double dist3(const double p[3], const double q[3])
{
    const double dx = p[0]-q[0], dy = p[1]-q[1], dz = p[2]-q[2];
    return std::sqrt(dx*dx + dy*dy + dz*dz);
}

// STI マップのグリッド数 (客席面)
const int kStiRows = 12, kStiCols = 16;

} // namespace

// 受音点の相対位置 (奥行き比, 幅比) — mock の P1..P4 に対応
static const struct { double dl, dw; const char *key; } kReceivers[4] = {
    { 0.30, 0.50, "ra_p1" },   // 中央前列
    { 0.60, 0.20, "ra_p2" },   // 左サイド
    { 0.60, 0.80, "ra_p3" },   // 右サイド
    { 0.85, 0.50, "ra_p4" },   // 後方中央
};

// ── CoverageMap ─────────────────────────────────────────────────────────────
CoverageMap::CoverageMap(Project *project, QWidget *parent)
    : QWidget(parent), m_p(project)
{
    setMinimumSize(360, 250);
    recompute();
}

double CoverageMap::cellValue(double r) const
{
    const AcousticOpts &a = m_p->acoustic();
    auto metricAt = [&](int band) {
        const double T = rt60(a, band);
        const SeatMetrics m = seatMetrics(r, T, a.volume);
        switch (m_metric) {
            case 0: return m.G;
            case 1: return m.C80;
            case 2: return m.STI;
            default: return m.RT;
        }
    };
    if (m_band >= 6) {   // 平均
        double s = 0;
        for (int b = 0; b < 6; ++b) s += metricAt(b);
        return s / 6.0;
    }
    return metricAt(m_band);
}

void CoverageMap::recompute()
{
    const AcousticOpts &a = m_p->acoustic();
    m_values.clear();
    double sum = 0, sum2 = 0;
    int n = 0;
    for (int row = 0; row <= 10; ++row) {
        const double t = row / 10.0;
        for (int col = 0; col <= 10; ++col) {
            const double halfW = (0.15 + 0.35 * t) * a.roomW;
            const double x = (col - 5) / 5.0 * halfW;
            if (std::fabs(x) > halfW + 1e-9) { m_values.push_back(NAN); continue; }
            const double y = 2.0 + t * (a.roomL - 4.0);   // 舞台前 2m から
            const double r = std::sqrt(x * x + y * y);
            const double v = cellValue(r);
            m_values.push_back(v);
            sum += v; sum2 += v * v; ++n;
        }
    }
    m_mean = n ? sum / n : 0;
    m_std = n ? std::sqrt(std::max(0.0, sum2 / n - m_mean * m_mean)) : 0;
    update();
}

void CoverageMap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());
    p.setPen(QPen(palette().mid().color(), 1));
    p.drawRect(rect().adjusted(0, 0, -1, -1));

    const double W = width(), H = height();
    // 扇形ホール外形 (mock と同じ構図)
    QPolygonF hall;
    hall << QPointF(W/2, 18) << QPointF(W*0.17, H-30) << QPointF(W*0.83, H-30);
    p.setPen(QPen(palette().text().color(), 1.2));
    p.setBrush(Qt::NoBrush);
    p.drawPolygon(hall);
    // 舞台
    p.setBrush(QColor(146, 64, 14, 150));
    p.setPen(Qt::NoPen);
    p.drawRect(QRectF(W/2 - 30, 12, 60, 14));
    p.setPen(palette().text().color());
    QFont f = p.font(); f.setPointSizeF(7.5); p.setFont(f);
    p.drawText(QRectF(W/2 - 30, 0, 60, 12), Qt::AlignCenter, "STAGE");

    // 値レンジ (色スケール正規化)
    double lo = 1e300, hi = -1e300;
    for (double v : m_values)
        if (!std::isnan(v)) { lo = std::min(lo, v); hi = std::max(hi, v); }
    if (lo >= hi) { lo -= 1; hi += 1; }

    // セル
    int idx = 0;
    for (int row = 0; row <= 10; ++row) {
        const double t = row / 10.0;
        for (int col = 0; col <= 10; ++col, ++idx) {
            const double v = m_values.value(idx, NAN);
            if (std::isnan(v)) continue;
            const double halfWpx = (0.13 + 0.33 * t) * W;
            const double cx = W/2 + (col - 5) / 5.0 * halfWpx;
            const double cy = 34 + t * (H - 70);
            if (std::fabs(cx - W/2) > halfWpx) continue;
            double norm = (v - lo) / (hi - lo);
            if (m_metric == 3) norm = 1.0 - norm;   // RT は短いほど「良」= 緑
            const QColor c = QColor::fromHsl(int(norm * 120), 178, 128);
            p.setPen(Qt::NoPen);
            p.setBrush(QColor(c.red(), c.green(), c.blue(), 200));
            p.drawRoundedRect(QRectF(cx - 9, cy - 7, 18, 15), 2, 2);
        }
    }

    // 受音点
    for (const auto &r : kReceivers) {
        const double t = r.dl;
        const double halfWpx = (0.13 + 0.33 * t) * W;
        const double cx = W/2 + (r.dw - 0.5) * 2.0 * halfWpx;
        const double cy = 34 + t * (H - 70);
        p.setPen(QPen(Qt::black, 1));
        p.setBrush(Qt::white);
        p.drawEllipse(QPointF(cx, cy), 3.5, 3.5);
    }

    // カラースケール
    QLinearGradient grad(W - 130, 0, W - 10, 0);
    grad.setColorAt(0, QColor::fromHsl(0, 178, 128));
    grad.setColorAt(0.5, QColor::fromHsl(60, 178, 128));
    grad.setColorAt(1, QColor::fromHsl(120, 178, 128));
    p.setPen(Qt::NoPen);
    p.setBrush(grad);
    p.drawRect(QRectF(W - 130, H - 22, 120, 10));
    p.setPen(palette().text().color());
    const bool inv = (m_metric == 3);
    p.drawText(QPointF(W - 130, H - 26), QString::number(inv ? hi : lo, 'g', 3));
    p.drawText(QPointF(W - 40, H - 26), QString::number(inv ? lo : hi, 'g', 3));
}

// ── StiMapWidget ────────────────────────────────────────────────────────────
// 客席面 (x: 0.10L〜0.95L, y: 0.08W〜0.92W, z=1.2 m) を kStiRows×kStiCols に
// 区切り、各点で「有効な全スピーカーまでの距離」から STI を実計算する。
// RT は中音域 (500 Hz / 1 kHz の平均) を使う。
StiMapWidget::StiMapWidget(Project *project, QWidget *parent)
    : QWidget(parent), m_p(project)
{
    setMinimumSize(300, 160);
    setMaximumWidth(360);
    recompute();
}

void StiMapWidget::setSpeakers(const QVector<PaSpeaker> &sp)
{
    m_sp = sp;
    recompute();
}

void StiMapWidget::recompute()
{
    const AcousticOpts &a = m_p->acoustic();
    const double T = (rt60(a, 2) + rt60(a, 3)) / 2.0;   // 中音域 RT60

    QVector<double> dists, gains;
    for (const PaSpeaker &s : m_sp)
        if (s.on) gains.push_back(s.gainDb);

    m_values.clear();
    m_valid = !gains.isEmpty() && T > 0;
    double sum = 0, sum2 = 0;
    int n = 0;
    for (int r = 0; r < kStiRows; ++r) {
        for (int c = 0; c < kStiCols; ++c) {
            if (!m_valid) { m_values.push_back(NAN); continue; }
            const double t = (r + 0.5) / kStiRows;
            const double u = (c + 0.5) / kStiCols;
            const double pos[3] = { (0.10 + 0.85 * t) * a.roomL,
                                    (0.08 + 0.84 * u) * a.roomW, 1.2 };
            dists.clear();
            for (const PaSpeaker &s : m_sp)
                if (s.on) dists.push_back(dist3(s.pos, pos));
            const SeatMetrics m = seatMetrics(dists.constData(),
                                              gains.constData(),
                                              int(dists.size()), T, a.volume);
            m_values.push_back(m.STI);
            sum += m.STI; sum2 += m.STI * m.STI; ++n;
        }
    }
    m_mean = n ? sum / n : 0;
    m_std = n ? std::sqrt(std::max(0.0, sum2 / n - m_mean * m_mean)) : 0;
    m_valid = m_valid && n > 0;
    update();
}

void StiMapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    p.setPen(QPen(palette().mid().color(), 1));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    p.save();
    p.scale(width() / 300.0, height() / 160.0);
    QFont f = p.font();
    f.setPointSizeF(7.5);
    p.setFont(f);
    if (!m_valid) {
        p.setPen(palette().text().color());
        p.drawText(QRectF(0, 60, 300, 20), Qt::AlignCenter,
                   ofd::I18n::tr("rah_notcomputed"));
        p.restore();
        return;
    }
    for (int r = 0; r < kStiRows; ++r) {
        for (int c = 0; c < kStiCols; ++c) {
            const double sti = m_values.value(r * kStiCols + c, NAN);
            if (std::isnan(sti)) continue;
            // STI 0.45 (可) 〜 0.75 (優) を赤→緑で表示 (IEC 60268-16 の区分)
            const double g = qBound(0.0, (sti - 0.45) / 0.30, 1.0);
            p.fillRect(QRectF(10 + c * 17, 10 + r * 11, 16, 10),
                       QColor(int(220 - g * 180), int(60 + g * 150), 40));
        }
    }
    p.setPen(palette().text().color());
    p.drawText(QRectF(0, 144, 300, 14), Qt::AlignCenter,
               ofd::I18n::tr("rah_sti_caption"));
    p.restore();
}

// ── LfMapWidget ─────────────────────────────────────────────────────────────
// STI マップと同じ客席面の格子で、各点の LF を lateralEnergy で実計算する。
// 音源は舞台上の想定音源 (sourcePos と同じ位置) 1 点。
LfMapWidget::LfMapWidget(Project *project, QWidget *parent)
    : QWidget(parent), m_p(project)
{
    setMinimumSize(300, 160);
    setMaximumWidth(360);
    recompute();
}

void LfMapWidget::recompute()
{
    const AcousticOpts &a = m_p->acoustic();
    // 音源は舞台前中央 (RoomAcousticsTab::sourcePos と同じ定義)
    const double src[3] = { 0.05 * a.roomL, 0.50 * a.roomW, 1.5 };

    m_values.clear();
    double sum = 0.0;
    int n = 0;
    m_lo = 1e300; m_hi = -1e300;
    for (int r = 0; r < kStiRows; ++r) {
        for (int c = 0; c < kStiCols; ++c) {
            const double t = (r + 0.5) / kStiRows;
            const double u = (c + 0.5) / kStiCols;
            const double pos[3] = { (0.10 + 0.85 * t) * a.roomL,
                                    (0.08 + 0.84 * u) * a.roomW, 1.2 };
            const LateralEnergy le = lateralEnergy(a, src, pos);
            if (!le.valid) { m_values.push_back(NAN); continue; }
            m_values.push_back(le.LF);
            sum += le.LF; ++n;
            m_lo = std::min(m_lo, le.LF);
            m_hi = std::max(m_hi, le.LF);
        }
    }
    m_valid = (n > 0);
    m_mean = m_valid ? sum / n : 0.0;
    if (!m_valid) { m_lo = m_hi = 0.0; }
    update();
}

void LfMapWidget::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), palette().base());
    p.setPen(QPen(palette().mid().color(), 1));
    p.drawRect(rect().adjusted(0, 0, -1, -1));
    p.save();
    p.scale(width() / 300.0, height() / 160.0);
    QFont f = p.font();
    f.setPointSizeF(7.5);
    p.setFont(f);
    if (!m_valid) {
        p.setPen(palette().text().color());
        p.drawText(QRectF(0, 60, 300, 20), Qt::AlignCenter,
                   ofd::I18n::tr("rah_notcomputed"));
        p.restore();
        return;
    }
    for (int r = 0; r < kStiRows; ++r) {
        for (int c = 0; c < kStiCols; ++c) {
            const double lf = m_values.value(r * kStiCols + c, NAN);
            if (std::isnan(lf)) continue;
            // ISO 3382-1 の望ましい範囲 0.10〜0.35 を赤→緑で表示する
            // (STI マップと同じ「範囲の下端が赤・上端が緑」の読み方)
            const double g = qBound(0.0, (lf - 0.10) / 0.25, 1.0);
            p.fillRect(QRectF(10 + c * 17, 10 + r * 11, 16, 10),
                       QColor(int(220 - g * 180), int(60 + g * 150), 40));
        }
    }
    p.setPen(palette().text().color());
    p.drawText(QRectF(0, 144, 300, 14), Qt::AlignCenter,
               ofd::I18n::tr("rah_lf_caption"));
    p.restore();
}

// ── RoomAcousticsTab ────────────────────────────────────────────────────────
RoomAcousticsTab::RoomAcousticsTab(Project *project, QWidget *parent)
    : QScrollArea(parent), m_p(project)
{
    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);

    auto *hint = new QLabel(I18n::tr("ra_model_hint"), body);
    hint->setWordWrap(true);
    v->addWidget(hint);

    // このタブの役割 (吸音率をどこで決め、どこへ効くか) を先頭に明示する
    auto *role = new QLabel(I18n::tr("rah_role_note"), body);
    role->setWordWrap(true);
    role->setStyleSheet("font-size:11px; color:palette(mid);");
    v->addWidget(role);

    // ホールモデル / Hall preset (サブタブ全体の前提 → タブの外に置く)
    v->addWidget(buildHallPresetSection());

    m_tabs = new QTabWidget(body);
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(buildCoveragePage(),  I18n::tr("ra_tab_coverage"));
    m_tabs->addTab(buildEchogramPage(),  I18n::tr("ra_tab_echogram"));
    m_tabs->addTab(buildIRPage(),        I18n::tr("rah_tab_ir"));
    m_tabs->addTab(buildReverbPage(),    I18n::tr("ra_tab_reverb"));
    m_tabs->addTab(buildSpatialPage(),   I18n::tr("rah_tab_spatial"));
    m_tabs->addTab(buildStagePage(),     I18n::tr("rah_tab_stage"));
    m_tabs->addTab(buildMaterialsPage(), I18n::tr("rah_tab_materials"));
    m_tabs->addTab(buildReinforcePage(), I18n::tr("rah_tab_reinforce"));
    m_tabs->addTab(buildNoisePage(),     I18n::tr("ra_tab_noise"));
    m_tabs->addTab(buildDefectsPage(),   I18n::tr("ra_tab_defects"));
    v->addWidget(m_tabs);

    // export
    auto *sExp = new SectionBox(I18n::tr("ra_export"), body);
    auto *row = new QHBoxLayout();
    auto *repBtn = new QPushButton(I18n::tr("ra_export_report"), sExp);
    auto *pngBtn = new QPushButton(I18n::tr("ra_export_png"), sExp);
    row->addWidget(repBtn);
    row->addWidget(pngBtn);
    // 可聴化は統計モデルの RIR で実計算。ODEON・EASE エクスポートは未配線 (絶対規則 5)
    auto *auralBtn = new QPushButton(I18n::tr("rah_export_aural"), sExp);
    auto *easeBtn  = new QPushButton(I18n::tr("rah_export_ease"), sExp);
    m_auralBtn = auralBtn;
    tabhelp::markNotImplemented(easeBtn, I18n::tr(tabhelp::notimpl::kFormat));
    row->addWidget(auralBtn);
    row->addWidget(easeBtn);
    row->addStretch(1);
    sExp->vbox()->addLayout(row);
    m_auralStatus = new QLabel(sExp);
    m_auralStatus->setWordWrap(true);
    m_auralStatus->setVisible(false);
    sExp->vbox()->addWidget(m_auralStatus);
    v->addWidget(sExp);

    v->addStretch(1);
    setWidget(body);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);

    connect(repBtn, &QPushButton::clicked, this, &RoomAcousticsTab::exportReport);
    connect(auralBtn, &QPushButton::clicked, this, &RoomAcousticsTab::runSeatAuralization);
    connect(pngBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, I18n::tr("ra_export_png"), "coverage.png", "PNG (*.png)");
        if (!path.isEmpty()) m_map->grab().save(path);
    });

    connect(project, &Project::loaded, this, &RoomAcousticsTab::refresh);
    refresh();
}

// ── 各席の可聴化 ────────────────────────────────────────────────────────────
// 4 席それぞれに統計モデルの RIR (acoustics::synthesizeStatisticalRir) を作り、
// ドライ WAV と畳み込んで書き出す。RIR の材料 (距離・1 次鏡像の反射・T(f)・
// Barron の反射音エネルギー) はすべてこのタブの他の表示と同じ関数から取る。
void RoomAcousticsTab::runSeatAuralization()
{
    if (m_auralBusy) return;
    const QString dry = QFileDialog::getOpenFileName(
        this, I18n::tr("rah_aural_pick_dry"), QString(), "WAV (*.wav)");
    if (dry.isEmpty()) return;
    const QString dir = QFileDialog::getExistingDirectory(
        this, I18n::tr("rah_aural_pick_dir"), QFileInfo(dry).absolutePath());
    if (dir.isEmpty()) return;
    startSeatAuralization(dry, dir);
}

void RoomAcousticsTab::startSeatAuralization(const QString &dry, const QString &dir)
{
    if (m_auralBusy) return;
    struct Seat {
        QString id, label;
        acoustics::StatisticalRirConfig cfg;
        double r = 0, lateDb1k = 0, onsetMs = 0;
        QString rirPath, wetPath;
    };
    const AcousticOpts &a = m_p->acoustic();
    const double c = roomac::soundSpeed();
    const double V = std::max(1.0, a.volume);
    double src[3];
    sourcePos(src);
    QVector<Seat> seats;
    for (int i = 0; i < 4; ++i) {
        Seat st;
        st.id = QStringLiteral("P%1").arg(i + 1);
        st.label = I18n::tr(kReceivers[i].key);
        double rcv[3];
        receiverPos(i, rcv);
        const double dx = rcv[0] - src[0], dy = rcv[1] - src[1], dz = rcv[2] - src[2];
        st.r = std::max(1.0, std::sqrt(dx * dx + dy * dy + dz * dz));
        acoustics::StatisticalRirConfig &cfg = st.cfg;
        cfg.sampleRateHz = 48000.0;
        cfg.directDelaySeconds = st.r / c;
        cfg.directAmplitude = 1.0 / st.r;      // 1 m 基準 (席の間の相対レベル)
        cfg.seed = unsigned(i + 1);
        const QVector<roomac::Reflection> refl = roomac::echogram(a, src, rcv);
        for (int k = 1; k < refl.size(); ++k)       // 先頭は直接音
            cfg.reflections.push_back(acoustics::StatRirReflection(
                refl[k].timeMs * 1e-3, std::pow(10.0, refl[k].levelDb / 20.0)));
        // 拡散音は最初の反射 (ITDG) から始める — それより前は直接音だけ、が
        // ITDG の定義。1 次反射を拡散音から差し引くと、前方の席では 1 次反射
        // だけで Barron の反射音を超える帯域が出て残響が消える (実測で 4 kHz の
        // T30 が 0.34 s になった) ので差し引かない
        const double onset = std::max(0.0, roomac::itdgMs(refl) * 1e-3);
        cfg.diffuseOnsetSeconds = onset;
        st.onsetMs = onset * 1e3;
        // Barron の修正理論: 直接音 d = 100/r²、反射音 (31200T/V)·e^{−0.04r/T}
        // (音の放射時刻から e^{−13.82 t/T} で減衰)。始まり以降のぶんは
        // さらに e^{−13.82·onset/T}
        const double d = 100.0 / (st.r * st.r);
        for (int b = 0; b < acoustics::kStatRirBands; ++b) {
            const double T = std::max(0.05, roomac::rt60(a, b));
            const double rev = (31200.0 * T / V) * std::exp(-0.04 * st.r / T);
            cfg.rt60[b] = T;
            cfg.lateToDirect[b] = rev / d * std::exp(-13.8155 * onset / T);
        }
        st.lateDb1k = (cfg.lateToDirect[3] > 0.0)
                          ? 10.0 * std::log10(cfg.lateToDirect[3]) : -999.0;
        const QString base = QFileInfo(dry).completeBaseName();
        st.rirPath = QDir(dir).filePath(QStringLiteral("rir_%1.wav").arg(st.id));
        st.wetPath = QDir(dir).filePath(QStringLiteral("%1_%2.wav").arg(base, st.id));
        seats << st;
    }

    struct Out {
        bool ok = false;
        QString error;
        double peakDbfs = 0;
        long long clipped = 0;
        double resampledTo = 0;
    };
    auto outs = std::make_shared<QVector<Out>>(seats.size());
    auto fault = std::make_shared<std::string>();
    m_auralBusy = true;
    m_auralBtn->setEnabled(false);
    m_auralStatus->setVisible(true);
    m_auralStatus->setText(I18n::tr("rah_aural_running").arg(seats.size()));
    // 入力 (席ごとの設定とパス) は値で捕捉する — gui.md の非同期の流儀
    QThread *th = QThread::create([seats, dry, outs, fault] {
        try {
            for (int i = 0; i < seats.size(); ++i) {
                Out &o = (*outs)[i];
                const acoustics::AcousticResult<acoustics::AudioBuffer> rir =
                    acoustics::synthesizeStatisticalRir(seats[i].cfg);
                if (!rir.success()) {
                    o.error = QString::fromStdString(rir.message());
                    continue;
                }
                const acoustics::AcousticResult<bool> wr = acoustics::writeWavFile(
                    std::string(QFile::encodeName(seats[i].rirPath).constData()),
                    rir.value(), acoustics::WavSampleFormat::Float32);
                if (!wr.success()) {
                    o.error = QString::fromStdString(wr.message());
                    continue;
                }
                QtAcousticAdapter::RirResampleNote note;
                const acoustics::AcousticResult<acoustics::ConvolutionInfo> cv =
                    QtAcousticAdapter::convolveFiles(dry, seats[i].rirPath,
                                                     seats[i].wetPath, 0, nullptr,
                                                     nullptr, nullptr, &note);
                if (!cv.success()) {
                    o.error = QString::fromStdString(cv.message());
                    continue;
                }
                o.ok = true;
                o.peakDbfs = cv.value().outputPeakDbfs;
                o.clipped = (long long)cv.value().clippedSampleCount;
                if (note.resampled) o.resampledTo = note.toHz;
            }
        } catch (const std::exception &e) {
            *fault = e.what();
        } catch (...) {
            *fault = "unknown exception";
        }
    });
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    connect(th, &QThread::finished, this, [this, seats, outs, fault] {
        m_auralBusy = false;
        m_auralBtn->setEnabled(true);
        QStringList lines;
        if (!fault->empty())
            lines << I18n::tr("rah_aural_internal").arg(QString::fromStdString(*fault));
        for (int i = 0; i < seats.size(); ++i) {
            const Seat &st = seats[i];
            const Out &o = (*outs)[i];
            if (!o.ok) {
                lines << I18n::tr("rah_aural_seat_fail").arg(st.label, o.error);
                continue;
            }
            QString extra;
            if (o.clipped > 0) extra += I18n::tr("rah_aural_clip").arg(o.clipped);
            if (o.resampledTo > 0)
                extra += I18n::tr("rah_aural_resampled").arg(o.resampledTo, 0, 'f', 0);
            lines << I18n::tr("rah_aural_seat")
                         .arg(st.label, QString::number(st.r, 'f', 1),
                              QString::number(st.onsetMs, 'f', 1),
                              st.lateDb1k > -900 ? QString::number(st.lateDb1k, 'f', 1)
                                                 : QString::fromUtf8("—"),
                              QString::number(o.peakDbfs, 'f', 1), extra);
        }
        lines << I18n::tr("rah_aural_note");
        m_auralStatus->setText(lines.join(QStringLiteral("\n")));
        emit auralizationFinished();
    });
    th->start();
}

void RoomAcousticsTab::sourcePos(double out[3]) const
{
    const AcousticOpts &a = m_p->acoustic();
    out[0] = 0.05 * a.roomL;
    out[1] = 0.50 * a.roomW;
    out[2] = 1.5;
}

void RoomAcousticsTab::receiverPos(int index, double out[3]) const
{
    const AcousticOpts &a = m_p->acoustic();
    index = qBound(0, index, 3);
    out[0] = kReceivers[index].dl * a.roomL;
    out[1] = kReceivers[index].dw * a.roomW;
    out[2] = 1.2;
}

// ── page builders ───────────────────────────────────────────────────────────
// ホールモデル / Hall preset — 実在ホールの実測データ (core/OperaHalls.h)。
// カテゴリ (世界のコンサートホール / 日本のオペラ対応ホール) を排他ボタンで
// 切替え、選択されたホールの公表値を表示する。V だけ AcousticOpts に反映。
QWidget *RoomAcousticsTab::buildHallPresetSection()
{
    auto *s = new SectionBox(I18n::tr("rah_hall_section"));

    // カテゴリ (mock の <Seg>) — 排他 checkable ボタン行
    auto *cat = new QHBoxLayout();
    m_catConcert = new QPushButton(I18n::tr("rah_cat_concert"), s);
    m_catOpera   = new QPushButton(I18n::tr("rah_cat_opera"), s);
    for (auto *b : { m_catConcert, m_catOpera }) {
        b->setCheckable(true);
        b->setStyleSheet("padding:2px 10px;");
        cat->addWidget(b);
    }
    m_catConcert->setChecked(true);
    cat->addStretch(1);
    s->vbox()->addLayout(cat);

    // ── 世界のコンサートホール ──
    m_concertPane = new QWidget(s);
    auto *cv = new QVBoxLayout(m_concertPane);
    cv->setContentsMargins(0, 0, 0, 0);
    cv->setSpacing(4);
    auto *crow = new QHBoxLayout();
    m_hallBox = new QComboBox(m_concertPane);
    for (int i = 0; i < halls::kConcertHallCount; ++i)
        m_hallBox->addItem(QString::fromUtf8(halls::kConcertHalls[i].name));
    crow->addWidget(m_hallBox, 1);
    auto *imp3dConcert = new QPushButton(I18n::tr("rah_import_3d"),
                                         m_concertPane);
    connect(imp3dConcert, &QPushButton::clicked, this,
            &RoomAcousticsTab::importRoomModel);
    crow->addWidget(imp3dConcert);
    cv->addLayout(crow);

    auto *cinfo = new QHBoxLayout();
    m_hallType = makeBadge(QString(), kAcc, m_concertPane);
    m_hallInfo = makeHint(QString(), m_concertPane);
    cinfo->addWidget(m_hallType);
    cinfo->addWidget(m_hallInfo, 1);
    cv->addLayout(cinfo);

    m_hallMetrics = makeStaticTable(m_concertPane,
        { I18n::tr("rah_col_rt_occ"), "EDT", "C80", I18n::tr("rah_col_g"),
          "ITDG", "BQI" }, 1);
    cv->addWidget(m_hallMetrics);
    m_hallNote = makeHint(QString(), m_concertPane);
    cv->addWidget(m_hallNote);
    s->vbox()->addWidget(m_concertPane);

    // ── 日本のオペラ対応ホール ──
    m_operaPane = new QWidget(s);
    auto *ov = new QVBoxLayout(m_operaPane);
    ov->setContentsMargins(0, 0, 0, 0);
    ov->setSpacing(4);
    auto *orow = new QHBoxLayout();
    m_operaBox = new QComboBox(m_operaPane);
    for (int i = 0; i < halls::kOperaHallCount; ++i) {
        const halls::OperaHall &o = halls::kOperaHalls[i];
        m_operaBox->addItem(QString::fromUtf8(o.closed ? "⚠ " : "")
            + QStringLiteral("[%1] %2").arg(QString::fromUtf8(o.region),
                                            QString::fromUtf8(o.name)));
    }
    orow->addWidget(m_operaBox, 1);
    auto *imp3dOpera = new QPushButton(I18n::tr("rah_import_3d"), m_operaPane);
    connect(imp3dOpera, &QPushButton::clicked, this,
            &RoomAcousticsTab::importRoomModel);
    orow->addWidget(imp3dOpera);
    ov->addLayout(orow);

    auto *oinfo = new QHBoxLayout();
    m_operaType   = makeBadge(QString(), kAcc, m_operaPane);
    m_operaInfo   = makeHint(QString(), m_operaPane);
    m_operaClosed = makeBadge(QString(), kErr, m_operaPane);
    oinfo->addWidget(m_operaType);
    oinfo->addWidget(m_operaInfo, 1);
    oinfo->addWidget(m_operaClosed);
    ov->addLayout(oinfo);

    m_operaMetrics = makeStaticTable(m_operaPane,
        { I18n::tr("rah_col_rt_occ"), "EDT", "C80", "G", "ITDG",
          I18n::tr("rah_col_source") }, 1);
    ov->addWidget(m_operaMetrics);
    m_operaPit = makeStaticTable(m_operaPane,
        { I18n::tr("rah_col_pit"), I18n::tr("rah_col_ensemble"),
          I18n::tr("rah_col_stage") }, 1);
    ov->addWidget(m_operaPit);
    m_operaNote = makeHint(QString(), m_operaPane);
    ov->addWidget(m_operaNote);

    auto *scn = new QHBoxLayout();
    scn->addWidget(new QLabel(I18n::tr("rah_scenario"), m_operaPane));
    scn->addWidget(makeCheck(I18n::tr("rah_scn_pit_balance"), true, m_operaPane));
    scn->addWidget(makeCheck(I18n::tr("rah_scn_singer_pit"), true, m_operaPane));
    scn->addWidget(makeCheck(I18n::tr("rah_scn_pit_lid"), false, m_operaPane));
    scn->addStretch(1);
    ov->addLayout(scn);
    s->vbox()->addWidget(m_operaPane);
    m_operaPane->setVisible(false);

    // 共通: 取込モデルの単位と結果。メッシュのファイルには単位が入って
    // いない (STL / OBJ / PLY のいずれも) ので、**推測せず利用者に選ばせ、
    // 使った単位を結果に書く**。体積は 1000 倍・10^9 倍で狂う量なので、
    // 黙って決めると RT60 が静かにずれる。
    auto *urow = new QHBoxLayout();
    urow->addWidget(new QLabel(I18n::tr("rah_model_unit"), s));
    m_modelUnit = new QComboBox(s);
    m_modelUnit->addItems({ QStringLiteral("m"), QStringLiteral("mm"),
                            QStringLiteral("cm") });
    m_modelUnit->setMaximumWidth(90);
    urow->addWidget(m_modelUnit);
    urow->addStretch(1);
    s->vbox()->addLayout(urow);
    m_modelNote = new QLabel(I18n::tr("rah_model_hint"), s);
    m_modelNote->setWordWrap(true);
    m_modelNote->setStyleSheet("font-size:11px; color:#6B7280;");
    s->vbox()->addWidget(m_modelNote);

    // 共通: 実測 vs シミュレーションの検証実行
    auto *run = new QHBoxLayout();
    auto *runBtn = new QPushButton(I18n::tr("rah_run_hall"), s);
    runBtn->setStyleSheet("font-weight:600;");
    // 実行そのものは音響ソルバ連携タブが持つ (バイナリ解決・出力契約の確認が
    // 要るため、ここでは起動せず移動だけ依頼する)。タブ間の直接依存を作らない
    // よう、AcousticTab と同じく MainWindow がナビ切替を中継する。
    connect(runBtn, &QPushButton::clicked, this,
            [this] { emit runSolverRequested(); });
    run->addWidget(runBtn);
    run->addWidget(makeHint(I18n::tr("rah_run_hint"), s), 1);
    s->vbox()->addLayout(run);

    // 選択変更 → プリセットの V を AcousticOpts へ
    connect(m_hallBox, &QComboBox::currentIndexChanged, this,
            &RoomAcousticsTab::applyHallPreset);
    connect(m_operaBox, &QComboBox::currentIndexChanged, this,
            &RoomAcousticsTab::applyHallPreset);
    auto pickCat = [this](bool opera) {
        m_catConcert->setChecked(!opera);
        m_catOpera->setChecked(opera);
        m_concertPane->setVisible(!opera);
        m_operaPane->setVisible(opera);
        applyHallPreset();
    };
    connect(m_catConcert, &QPushButton::clicked, this,
            [pickCat] { pickCat(false); });
    connect(m_catOpera, &QPushButton::clicked, this,
            [pickCat] { pickCat(true); });
    return s;
}

QWidget *RoomAcousticsTab::buildCoveragePage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("ra_coverage_section"), page);
    auto *hint = new QLabel(I18n::tr("ra_coverage_hint"), s);
    hint->setWordWrap(true);
    s->vbox()->addWidget(hint);

    m_metricBox = new QComboBox(s);
    m_metricBox->addItems({ "G (SPL) [dB]", "C80 [dB]", "STI", "RT60 [s]" });
    m_bandBox = new QComboBox(s);
    m_bandBox->addItems({ "125Hz", "250Hz", "500Hz", "1kHz", "2kHz", "4kHz",
                          I18n::tr("ra_band_avg") });
    m_bandBox->setCurrentIndex(3);
    s->form()->addRow(I18n::tr("ra_metric"), m_metricBox);
    s->form()->addRow(I18n::tr("ra_band"), m_bandBox);
    v->addWidget(s);

    auto *sm = new SectionBox(I18n::tr("ra_map_section"), page);
    auto *h = new QHBoxLayout();
    m_map = new CoverageMap(m_p, sm);
    h->addWidget(m_map, 1);
    m_covStats = new QLabel(sm);
    m_covStats->setAlignment(Qt::AlignTop | Qt::AlignLeft);
    h->addWidget(m_covStats);
    sm->vbox()->addLayout(h);
    v->addWidget(sm);

    auto *st = new SectionBox(I18n::tr("ra_seat_section"), page);
    m_seatTable = new QTableWidget(4, 7, st);
    m_seatTable->setHorizontalHeaderLabels({
        I18n::tr("ra_receiver"), "G [dB]", "C80 [dB]", "D50", "STI",
        "RT60 [s]", I18n::tr("ra_verdict") });
    m_seatTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_seatTable->verticalHeader()->setVisible(false);
    m_seatTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_seatTable->setMinimumHeight(140);
    st->vbox()->addWidget(m_seatTable);
    // ▸ 実測 (公表値) — ホールプリセット由来の検証目標 (refreshHallDerived)
    m_covRefNote = makeHint(QString(), st);
    st->vbox()->addWidget(m_covRefNote);
    v->addWidget(st);
    v->addStretch(1);

    connect(m_metricBox, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_map->setMetric(i);
        recomputeAll();
    });
    connect(m_bandBox, &QComboBox::currentIndexChanged, this, [this](int i) {
        m_map->setBand(i);
        recomputeAll();
    });
    return page;
}

QWidget *RoomAcousticsTab::buildEchogramPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("ra_echo_section"), page);
    auto *hint = new QLabel(I18n::tr("ra_echo_hint"), s);
    hint->setWordWrap(true);
    s->vbox()->addWidget(hint);
    m_rcvBox = new QComboBox(s);
    for (const auto &r : kReceivers)
        m_rcvBox->addItem(I18n::tr(r.key));
    s->form()->addRow(I18n::tr("ra_receiver"), m_rcvBox);
    v->addWidget(s);

    auto *sp = new SectionBox(I18n::tr("ra_reflectogram"), page);
    m_echoPlot = new MiniPlot(sp);
    m_echoPlot->setImpulseMode(true);
    m_echoPlot->setLabels(I18n::tr("ra_time_ms"), I18n::tr("ra_level_db"));
    m_echoPlot->setMinimumHeight(150);
    sp->vbox()->addWidget(m_echoPlot);
    m_itdgLabel = new QLabel(sp);
    sp->vbox()->addWidget(m_itdgLabel);
    v->addWidget(sp);

    auto *st = new SectionBox(I18n::tr("ra_refl_section"), page);
    m_reflTable = new QTableWidget(0, 5, st);
    m_reflTable->setHorizontalHeaderLabels({
        I18n::tr("ra_reflection"), I18n::tr("ra_delay_ms"),
        I18n::tr("ra_level_db"), I18n::tr("ra_refl_surface"),
        I18n::tr("ra_verdict") });
    m_reflTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_reflTable->verticalHeader()->setVisible(false);
    m_reflTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_reflTable->setMinimumHeight(170);
    st->vbox()->addWidget(m_reflTable);
    v->addWidget(st);
    v->addStretch(1);

    connect(m_rcvBox, &QComboBox::currentIndexChanged, this,
            &RoomAcousticsTab::recomputeAll);
    return page;
}

// IR解析 — Schroeder 逆積分の減衰曲線 + 帯域別指標 + 実測 vs シミュレーション。
//   統計推定: 吸音バジェット → 帯域別 RT60 → Barron の Schroeder 曲線 →
//             ISO 3382-1 の回帰区間で EDT/T20/T30、C80/D50/Ts は閉形式。
//   実測WAV : src/acoustics/core の RirAnalyzer で実解析 (ボタン起動)。
// 実測ファイルは OperaAcousticSettings::rirPath (実測RIR分析タブと同じ実体)
// をモデルとして共有する。
QWidget *RoomAcousticsTab::buildIRPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("rah_ir_section"), page);
    s->vbox()->addWidget(makeHint(I18n::tr("rah_ir_hint"), s));
    m_irSrcBox = new QComboBox(s);
    m_irSrcBox->addItems({ I18n::tr("rah_ir_src_stat"),
                           I18n::tr("rah_ir_src_meas") });
    s->form()->addRow(I18n::tr("rah_ir_source"), m_irSrcBox);

    auto *fileRow = new QHBoxLayout();
    m_irFileEdit = new QLineEdit(s);
    auto *browse = new QPushButton(I18n::tr("rah_browse"), s);
    m_irRunBtn = new QPushButton(I18n::tr("rah_ir_run"), s);
    m_irRunBtn->setStyleSheet("font-weight:600;");
    fileRow->addWidget(m_irFileEdit, 1);
    fileRow->addWidget(browse);
    fileRow->addWidget(m_irRunBtn);
    s->form()->addRow(I18n::tr("rah_ir_file"), fileRow);
    m_irStatus = makeHint(QString(), s);
    s->vbox()->addWidget(m_irStatus);

    // ── ESS (指数掃引正弦波) 逆畳み込み ──
    // 有効にすると上のファイルを「掃引を再生して収録した録音」として扱い、
    // 逆畳み込みで線形 IR を取り出してから分析する (Farina 2000)。
    const OperaAcousticSettings &oa0 = m_p->operaAcoustic();
    auto *invRow = new QHBoxLayout();
    m_essCheck = makeCheck(I18n::tr("rah_ess"), oa0.sweepDeconvolve, s);
    m_essCheck->setToolTip(I18n::tr("rah_ess_tip"));
    m_harmCheck = makeCheck(I18n::tr("rah_harm_sep"), oa0.sweepHarmonics, s);
    m_harmCheck->setToolTip(I18n::tr("rah_harm_tip"));
    invRow->addWidget(m_essCheck);
    invRow->addWidget(m_harmCheck);
    invRow->addStretch(1);
    s->form()->addRow(I18n::tr("rah_inv_filter"), invRow);

    auto *swRow = new QHBoxLayout();
    m_sweepF1 = new QLineEdit(QString::number(oa0.sweepStartHz, 'g', 6), s);
    m_sweepF2 = new QLineEdit(QString::number(oa0.sweepEndHz, 'g', 6), s);
    m_sweepT  = new QLineEdit(QString::number(oa0.sweepSec, 'g', 6), s);
    for (QLineEdit *e : { m_sweepF1, m_sweepF2, m_sweepT }) e->setMaximumWidth(70);
    swRow->addWidget(m_sweepF1);
    swRow->addWidget(new QLabel(QString::fromUtf8("〜"), s));
    swRow->addWidget(m_sweepF2);
    swRow->addWidget(new QLabel("Hz  /", s));
    swRow->addWidget(m_sweepT);
    swRow->addWidget(new QLabel("s", s));
    swRow->addStretch(1);
    s->form()->addRow(I18n::tr("rah_sweep_params"), swRow);
    m_sweepNote = makeHint(QString(), s);
    s->vbox()->addWidget(m_sweepNote);
    for (QLineEdit *e : { m_sweepF1, m_sweepF2, m_sweepT })
        connect(e, &QLineEdit::editingFinished, this,
                &RoomAcousticsTab::applySweepSettings);
    connect(m_essCheck, &QCheckBox::toggled, this,
            &RoomAcousticsTab::applySweepSettings);
    connect(m_harmCheck, &QCheckBox::toggled, this,
            &RoomAcousticsTab::applySweepSettings);
    v->addWidget(s);

    auto *sd = new SectionBox(I18n::tr("rah_schroeder_section"), page);
    m_schroederPlot = new MiniPlot(sd);
    m_schroederPlot->setLabels(I18n::tr("rah_time_s"), I18n::tr("ra_level_db"));
    m_schroederPlot->setYRange(-80, 0);
    m_schroederPlot->setMinimumHeight(150);
    sd->vbox()->addWidget(m_schroederPlot);
    m_irBandTable = makeStaticTable(sd,
        { I18n::tr("rah_col_metric"), "125", "250", "500", "1k", "2k",
          "4k [Hz]" }, 6);
    sd->vbox()->addWidget(m_irBandTable);
    // 算出方法の明示 (統計推定 / 実測解析 / 未読込 を refreshIrPage が切替)
    m_irMethodNote = makeHint(QString(), sd);
    sd->vbox()->addWidget(m_irMethodNote);
    m_irT2030Note = makeHint(QString(), sd);   // T20/T30 乖離の判定結果
    sd->vbox()->addWidget(m_irT2030Note);
    // 帯域内 INR (ISO 3382-2 の動的範囲要求) の表示切替。
    // 減衰時間が「—」になった帯域の理由を数値で示すのが目的。
    m_inrCheck = makeCheck(I18n::tr("rah_inr_check"), false, sd);
    m_inrCheck->setToolTip(I18n::tr("rah_inr_tip"));
    sd->vbox()->addWidget(m_inrCheck);
    m_inrNote = makeHint(QString(), sd);
    sd->vbox()->addWidget(m_inrNote);
    connect(m_inrCheck, &QCheckBox::toggled, this,
            [this] { refreshIrPage(); });
    v->addWidget(sd);

    auto *sv = new SectionBox(I18n::tr("rah_validation_section"), page);
    m_irValTable = makeStaticTable(sv,
        { I18n::tr("rah_col_metric1k"), I18n::tr("rah_col_meas"),
          I18n::tr("rah_col_sim"), I18n::tr("rah_col_diff"), "JND",
          I18n::tr("ra_verdict") }, 3);
    sv->vbox()->addWidget(m_irValTable);
    m_irValNote = makeHint(QString(), sv);
    sv->vbox()->addWidget(m_irValNote);
    v->addWidget(sv);
    v->addStretch(1);

    connect(browse, &QPushButton::clicked, this, [this] {
        const QString p = QFileDialog::getOpenFileName(
            this, I18n::tr("rah_ir_file"), m_irFileEdit->text(), "WAV (*.wav)");
        if (p.isEmpty()) return;
        m_irFileEdit->setText(p);       // textEdited は出ないので明示的に反映
        m_p->operaAcoustic().rirPath = p;
        m_p->operaAcoustic().enabled = true;
        m_measIr = MeasuredIrBands();   // 別ファイル → 前の解析結果は破棄
        m_irSrcBox->setCurrentIndex(1);
        refreshIrPage();
        m_p->touch();
    });
    connect(m_irFileEdit, &QLineEdit::textEdited, this, [this](const QString &t) {
        if (m_updating) return;
        m_p->operaAcoustic().rirPath = t;
        m_measIr = MeasuredIrBands();   // パスが変わったら再解析が必要
        refreshIrPage();
        m_p->touch();
    });
    connect(m_irRunBtn, &QPushButton::clicked, this,
            &RoomAcousticsTab::runMeasuredIr);
    connect(m_irSrcBox, &QComboBox::currentIndexChanged, this,
            [this] { refreshIrPage(); });
    return page;
}

QWidget *RoomAcousticsTab::buildReverbPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("ra_reverb_section"), page);
    auto *hint = new QLabel(I18n::tr("ra_reverb_hint"), s);
    hint->setWordWrap(true);
    s->vbox()->addWidget(hint);

    auto dsb = [&s](double lo, double hi, const char *suffix) {
        auto *w = new QDoubleSpinBox(s);
        w->setRange(lo, hi);
        w->setDecimals(1);
        w->setSuffix(QString::fromUtf8(suffix));
        return w;
    };
    m_roomL = dsb(2, 500, " m");
    m_roomW = dsb(2, 500, " m");
    m_roomH = dsb(2, 100, " m");
    m_volume = dsb(10, 1e6, " m³");
    m_surface = dsb(10, 1e6, " m²");
    auto *dims = new QHBoxLayout();
    dims->addWidget(new QLabel("L", s)); dims->addWidget(m_roomL);
    dims->addWidget(new QLabel("W", s)); dims->addWidget(m_roomW);
    dims->addWidget(new QLabel("H", s)); dims->addWidget(m_roomH);
    auto *fromDims = new QPushButton(I18n::tr("ra_from_dims"), s);
    dims->addWidget(fromDims);
    auto *fromModel = new QPushButton(I18n::tr("ra_from_model"), s);
    fromModel->setObjectName(QStringLiteral("raFromModel"));
    fromModel->setToolTip(I18n::tr("ra_from_model_tip"));
    dims->addWidget(fromModel);
    dims->addStretch(1);
    s->form()->addRow(I18n::tr("ra_room_dims"), dims);
    s->form()->addRow(I18n::tr("ra_volume"), m_volume);
    s->form()->addRow(I18n::tr("ra_surface"), m_surface);
    auto *modelMsg = new QLabel(s);
    modelMsg->setObjectName(QStringLiteral("raFromModelNote"));
    modelMsg->setWordWrap(true);
    modelMsg->setVisible(false);
    s->vbox()->addWidget(modelMsg);

    m_occupancy = new QComboBox(s);
    m_occupancy->addItems({ I18n::tr("ra_occ_empty"), I18n::tr("ra_occ_half"),
                            I18n::tr("ra_occ_full") });
    m_formula = new QComboBox(s);
    m_formula->addItems({ "Sabine", I18n::tr("ra_eyring"),
                          I18n::tr("rah_fitzroy") });
    s->form()->addRow(I18n::tr("ra_occupancy"), m_occupancy);
    s->form()->addRow(I18n::tr("ra_formula"), m_formula);
    v->addWidget(s);

    auto *sb = new SectionBox(I18n::tr("ra_budget_section"), page);
    m_budget = new QTableWidget(0, 8, sb);
    m_budget->setHorizontalHeaderLabels({
        "", I18n::tr("ra_element"), I18n::tr("ra_area"),
        "α125", "α500", "α1k", "α4k", "A@1k" });
    m_budget->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_budget->horizontalHeader()->setStretchLastSection(true);
    m_budget->verticalHeader()->setVisible(false);
    m_budget->setMinimumHeight(200);
    sb->vbox()->addWidget(m_budget);
    v->addWidget(sb);

    auto *sr = new SectionBox(I18n::tr("ra_rt_section"), page);
    m_rtPlot = new MiniPlot(sr);
    m_rtPlot->setLabels("f [Hz]", "RT60 [s]");
    m_rtPlot->setXTickPow10(true);
    m_rtPlot->setMinimumHeight(140);
    sr->vbox()->addWidget(m_rtPlot);
    m_rtBadge = new QLabel(sr);
    m_rtBadge->setStyleSheet("font-weight:600; font-size:13px;");
    sr->vbox()->addWidget(m_rtBadge);
    auto *targets = new QLabel(I18n::tr("ra_rt_targets"), sr);
    targets->setWordWrap(true);
    sr->vbox()->addWidget(targets);
    v->addWidget(sr);
    v->addStretch(1);

    auto applyScalar = [this] {
        if (m_updating) return;
        AcousticOpts &a = m_p->acoustic();
        a.roomL = m_roomL->value();
        a.roomW = m_roomW->value();
        a.roomH = m_roomH->value();
        a.volume = m_volume->value();
        a.surface = m_surface->value();
        a.occupancy = m_occupancy->currentIndex();
        a.rtFormula = m_formula->currentIndex();
        refreshBudgetDerived();
        recomputeAll();
        m_p->touch();
    };
    for (auto *w : { m_roomL, m_roomW, m_roomH, m_volume, m_surface })
        connect(w, &QDoubleSpinBox::valueChanged, this, applyScalar);
    connect(m_occupancy, &QComboBox::currentIndexChanged, this, applyScalar);
    connect(m_formula, &QComboBox::currentIndexChanged, this, applyScalar);
    connect(fromDims, &QPushButton::clicked, this, [this] {
        AcousticOpts &a = m_p->acoustic();
        const double L = m_roomL->value(), W = m_roomW->value(),
                     H = m_roomH->value();
        a.volume = L * W * H;
        a.surface = 2.0 * (L * W + L * H + W * H);
        refresh();
        recomputeAll();
        m_p->touch();
    });
    // 計算モデル (メッシュ範囲 − 室の一部、または三角形メッシュの室) の値を
    // 入れる。入力欄の範囲外の値は黙って丸められるので、入れずに理由を出す
    connect(fromModel, &QPushButton::clicked, this, [this, modelMsg] {
        const auto show = [modelMsg](const QString &text, bool ok) {
            modelMsg->setText(text);
            modelMsg->setStyleSheet(ok ? "font-size:11px; color:#2E7D32;"
                                       : "font-size:11px; color:#C0392B;");
            modelMsg->setVisible(true);
        };
        roomfill::Measure m;
        if (!m_p->acoustic().roomMesh.isEmpty()) {
            const roommesh::Check c =
                roommesh::Model(m_p->acoustic().roomMesh).check();
            if (!c.ok())
                return show(I18n::tr("ra_from_model_badmesh")
                                .arg(roommesh::describe(c)), false);
            for (int k = 0; k < 3; ++k) m.size[k] = c.hi[k] - c.lo[k];
            m.volume = c.volume;
            m.surface = c.surface;
        } else {
            m = roomfill::measure(*m_p);
            if (m.status == roomfill::Measure::Status::NoMesh)
                return show(I18n::tr("ra_from_model_nomesh"), false);
            if (m.status == roomfill::Measure::Status::BadPart)
                return show(I18n::tr("ra_from_model_badpart").arg(m.geometry), false);
            if (!m.ok()) return show(I18n::tr("ra_from_model_noroom"), false);
        }
        const QDoubleSpinBox *box[] = { m_roomL, m_roomW, m_roomH, m_volume,
                                        m_surface };
        const double val[] = { m.size[0], m.size[1], m.size[2], m.volume,
                               m.surface };
        const QString text = I18n::tr("ra_from_model_vals")
            .arg(m.size[0], 0, 'g', 4).arg(m.size[1], 0, 'g', 4)
            .arg(m.size[2], 0, 'g', 4).arg(m.volume, 0, 'g', 6)
            .arg(m.surface, 0, 'g', 6);
        for (int i = 0; i < 5; ++i)
            if (val[i] < box[i]->minimum() || val[i] > box[i]->maximum())
                return show(I18n::tr("ra_from_model_range").arg(text), false);
        AcousticOpts &a = m_p->acoustic();
        a.roomL = m.size[0];
        a.roomW = m.size[1];
        a.roomH = m.size[2];
        a.volume = m.volume;
        a.surface = m.surface;
        refresh();
        recomputeAll();
        m_p->touch();
        show(I18n::tr("ra_from_model_ok").arg(text), true);
    });
    connect(m_budget, &QTableWidget::cellChanged, this, [this] {
        if (m_updating) return;
        applyBudgetTable();
        refreshBudgetDerived();
        recomputeAll();
        m_p->touch();
    });
    return page;
}

// 空間印象 — LF / LFC / BQI (1-IACC_E3) / IACC_late / G_late (ISO 3382-1)。
QWidget *RoomAcousticsTab::buildSpatialPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("rah_spatial_section"), page);
    s->vbox()->addWidget(makeHint(I18n::tr("rah_spatial_hint"), s));
    auto *rm = new QHBoxLayout();
    rm->addWidget(makeCheck(I18n::tr("rah_fig8"), true, s));
    rm->addWidget(makeCheck(I18n::tr("rah_binaural"), true, s));
    rm->addStretch(1);
    s->form()->addRow(I18n::tr("rah_rcv_model"), rm);
    v->addWidget(s);

    auto *sr = new SectionBox(I18n::tr("rah_results_section"), page);
    m_spatialTable = makeStaticTable(sr,
        { I18n::tr("rah_col_metric"), I18n::tr("rah_col_value"),
          I18n::tr("rah_col_range"), I18n::tr("rah_col_meaning"),
          I18n::tr("ra_verdict") }, 5);
    sr->vbox()->addWidget(m_spatialTable);
    // 算出方法と未計算項目の明示 (refreshSpatialPage が更新)
    m_spatialNote = makeHint(QString(), sr);
    sr->vbox()->addWidget(m_spatialNote);
    sr->vbox()->addWidget(makeHint(I18n::tr("rah_bqi_note"), sr));
    v->addWidget(sr);

    auto *sm = new SectionBox(I18n::tr("rah_seatmap_section"), page);
    sm->vbox()->addWidget(makeHint(I18n::tr("rah_seatmap_hint"), sm));
    auto *maps = new QHBoxLayout();
    // LF/BQI マップ表示は未配線 (絶対規則 5)
    auto *lfMapBtn  = new QPushButton(I18n::tr("rah_lf_map_btn"), sm);
    auto *bqiMapBtn = new QPushButton(I18n::tr("rah_bqi_map_btn"), sm);
    connect(lfMapBtn, &QPushButton::clicked, this,
            &RoomAcousticsTab::showLfMap);
    // BQI は室ごとの公表値で、客席面の分布を求める模型が無い。
    // 分布を描くと持っていない情報を見せることになるので出さない
    tabhelp::markNotImplemented(bqiMapBtn, I18n::tr("rah_bqi_map_why"));
    maps->addWidget(lfMapBtn);
    maps->addWidget(bqiMapBtn);
    maps->addStretch(1);
    sm->vbox()->addLayout(maps);
    m_lfMap = new LfMapWidget(m_p, sm);
    m_lfMap->setVisible(false);
    sm->vbox()->addWidget(m_lfMap);
    m_lfMapNote = makeHint(QString(), sm);
    m_lfMapNote->setVisible(false);
    sm->vbox()->addWidget(m_lfMapNote);
    v->addWidget(sm);
    v->addStretch(1);
    return page;
}

// ステージ支援 ST + 可変音響 (可動反射板/バナー/電子残響) + カップルドボリューム。
// 可変音響の状態の表示名 (roomac::defaultVaMechanisms() の行順・状態順)
static const char *const kVaStates[4][2] = {
    { "rah_va_deployed", "rah_va_stored" },   // 反射板
    { "rah_va_unrolled", "rah_va_rolled" },   // 吸音バナー
    { "rah_va_concert",  "rah_va_opera" },    // 床迫り・ピット蓋
    { "rah_off",         "rah_on" },          // 電子残響
};

QWidget *RoomAcousticsTab::buildStagePage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    // ── ステージ音響支援 (ST)
    auto *s = new SectionBox(I18n::tr("rah_st_section"), page);
    s->vbox()->addWidget(makeHint(I18n::tr("rah_st_hint"), s));
    auto *st = makeStaticTable(s,
        { I18n::tr("rah_col_metric"), I18n::tr("rah_col_value"),
          I18n::tr("rah_col_recommend"), I18n::tr("rah_col_meaning"),
          I18n::tr("ra_verdict") }, 3);
    static const struct { const char *key, *val, *rec, *mean, *verdict; }
    kSt[3] = {
        { "rah_st_early",  "-12.8 dB", "-14 〜 -12", "rah_st_m_ensemble",
          "rah_ok" },
        { "rah_st_late",   "-14.5 dB", "-16 〜 -13", "rah_st_m_return",
          "rah_ok" },
        { "rah_st_canopy", "9.5 m",    "8〜12 m",    "rah_st_m_delay",
          "rah_apt" },
    };
    for (int r = 0; r < 3; ++r) {
        st->setItem(r, 0, new QTableWidgetItem(I18n::tr(kSt[r].key)));
        st->setItem(r, 1, numItem(QString::fromUtf8(kSt[r].val)));
        st->setItem(r, 2, numItem(QString::fromUtf8(kSt[r].rec)));
        st->setItem(r, 3, new QTableWidgetItem(I18n::tr(kSt[r].mean)));
        st->setItem(r, 4, badgeItem(I18n::tr(kSt[r].verdict), kOk));
    }
    s->vbox()->addWidget(st);
    s->vbox()->addWidget(makeCheck(I18n::tr("rah_st_grid"), true, s));
    s->vbox()->addWidget(makeCheck(I18n::tr("rah_st_matrix"), false, s));
    v->addWidget(s);

    // ── 可変音響 (機構の状態 → 吸音バジェット → rt60。roomac の VaMechanism)
    auto *sv = new SectionBox(I18n::tr("rah_va_section"), page);
    sv->vbox()->addWidget(makeHint(I18n::tr("rah_va_hint"), sv));
    sv->vbox()->addWidget(makeHint(I18n::tr("rah_va_model_hint"), sv));
    const QVector<roomac::VaMechanism> vaDef = roomac::defaultVaMechanisms();
    m_vaTable = makeStaticTable(sv,
        { "", I18n::tr("rah_col_mech"), I18n::tr("rah_col_state"),
          I18n::tr("rah_col_va_area"), I18n::tr("rah_col_rtchange") },
        vaDef.size());
    // 状態の表示名は kVaStates (状態 0 / 状態 1)。初期状態はコンサート構成
    const QVector<int> concert = roomac::vaPresetStates(0);
    m_vaState.clear();
    m_vaArea.clear();
    for (int r = 0; r < vaDef.size(); ++r) {
        const roomac::VaMechanism &mech = vaDef[r];
        m_vaTable->setItem(r, 0, checkItem(true));
        m_vaTable->setItem(r, 1, new QTableWidgetItem(I18n::tr(mech.key)));
        auto *seg = new QComboBox(m_vaTable);
        seg->addItems({ I18n::tr(kVaStates[r][0]), I18n::tr(kVaStates[r][1]) });
        seg->setCurrentIndex(concert.value(r));
        m_vaTable->setCellWidget(r, 2, seg);
        m_vaState << seg;
        auto *area = plainSpin(m_vaTable, 0, 5000, mech.area);
        area->setSuffix(QString::fromUtf8(" m²"));
        area->setEnabled(!mech.active);   // 能動系に面積は無い
        m_vaTable->setCellWidget(r, 3, area);
        m_vaArea << area;
        m_vaTable->setItem(r, 4, numItem(QString()));
        connect(seg, &QComboBox::currentIndexChanged, this,
                [this](int) { refreshVariableAcoustics(); });
        connect(area, &QDoubleSpinBox::valueChanged, this,
                [this](double) { refreshVariableAcoustics(); });
    }
    connect(m_vaTable, &QTableWidget::itemChanged, this,
            [this](QTableWidgetItem *it) {
        if (it && it->column() == 0) refreshVariableAcoustics();
    });
    sv->vbox()->addWidget(m_vaTable);
    m_stageRtBadge = makeBadge(QString(), kAcc, sv);
    m_stageRtBadge->setWordWrap(true);
    sv->vbox()->addWidget(m_stageRtBadge);
    auto *batch = new QHBoxLayout();
    auto *batchBtn = new QPushButton(I18n::tr("rah_va_batch"), sv);
    batchBtn->setStyleSheet("font-weight:600;");
    batch->addWidget(batchBtn);
    batch->addWidget(makeHint(I18n::tr("rah_va_batch_hint"), sv), 1);
    m_vaCsvBtn = new QPushButton(I18n::tr("rah_va_csv"), sv);
    m_vaCsvBtn->setEnabled(false);   // 一括解析の結果があるときだけ
    batch->addWidget(m_vaCsvBtn);
    sv->vbox()->addLayout(batch);
    QStringList resHead { I18n::tr("rah_va_col_case"),
                          I18n::tr("rah_va_col_states") };
    for (double f : roomac::kBandHz)
        resHead << (f >= 1000 ? QString::number(f / 1000) + "k" : QString::number(f));
    resHead << QStringLiteral("T_mid");
    m_vaResult = makeStaticTable(sv, resHead, 4);
    m_vaResult->setVisible(false);   // 押されるまで出さない (未実行の表を見せない)
    sv->vbox()->addWidget(m_vaResult);
    m_vaResultNote = makeHint(QString(), sv);
    m_vaResultNote->setVisible(false);
    sv->vbox()->addWidget(m_vaResultNote);
    connect(batchBtn, &QPushButton::clicked, this,
            &RoomAcousticsTab::runVariableAcousticsBatch);
    connect(m_vaCsvBtn, &QPushButton::clicked, this,
            &RoomAcousticsTab::exportVariableAcousticsCsv);
    v->addWidget(sv);

    // ── カップルドボリューム
    auto *sc = new SectionBox(I18n::tr("rah_cv_section"), page);
    sc->vbox()->addWidget(makeHint(I18n::tr("rah_cv_hint"), sc));
    sc->form()->addRow(I18n::tr("rah_cv_aperture"),
        unitRow(plainSpin(sc, 0, 80, 45), I18n::tr("rah_cv_aperture_unit"), sc));
    sc->form()->addRow(I18n::tr("rah_cv_volume"),
        unitRow(plainSpin(sc, 0, 100000, 3200), QString::fromUtf8("m³"), sc));
    sc->vbox()->addWidget(makeCheck(I18n::tr("rah_cv_detect"), true, sc));
    v->addWidget(sc);
    v->addStretch(1);
    return page;
}

// 室形状の 3D モデル (STL / OBJ / PLY) を読んで体積 V と表面積 S を数え、
// 残響計算のページへ入れる。読み取りは既存の io/MeshImporter、体積と位相は
// io/MeshDiagnostics を使う (このタブに幾何の計算を書かない)。
//
// **閉じていないメッシュに体積は無い。** 発散定理の和は穴があっても数字を
// 返すが、それは体積ではないので入れない (V は残響時間にそのまま効く)。
void RoomAcousticsTab::importRoomModel()
{
    const QString path = QFileDialog::getOpenFileName(
        this, I18n::tr("rah_model_dlg"), QString(),
        MeshImporter::fileDialogFilter());
    if (path.isEmpty()) return;

    auto fail = [this](const QString &why) {
        m_modelNote->setText(I18n::tr("rah_model_fail").arg(why));
        m_modelNote->setStyleSheet("font-size:11px; color:#C0392B;");
    };

    QString err;
    ImportedMesh mesh;
    if (!MeshImporter::load(path, mesh, &err) || mesh.numTriangles <= 0) {
        fail(err.isEmpty() ? I18n::tr("rah_model_empty") : err);
        return;
    }

    // ファイル単位 → m。長さが k 倍なら面積は k²、体積は k³ 倍
    const QString unit = m_modelUnit ? m_modelUnit->currentText()
                                     : QStringLiteral("m");
    const double k = (unit == QStringLiteral("mm")) ? 1.0e-3
                   : (unit == QStringLiteral("cm")) ? 1.0e-2
                                                    : 1.0;
    const MeshDiagnostics d = analyzeMesh(mesh);
    const double area_m2 = mesh.surfaceArea * k * k;

    // 体積が出せないときは **表面積も入れない**。残響計算は V と S を対で
    // 使う (Sabine: RT = 0.161 V / (S·α)) ので、片方だけ差し替えると
    // 元の V と取り込んだ S が混ざった RT60 が静かに出てしまう。
    if (d.skippedTooLarge || !d.valid) {
        m_modelNote->setText(I18n::tr("rah_model_toobig")
                                 .arg(QFileInfo(path).fileName())
                                 .arg(mesh.numTriangles));
        m_modelNote->setStyleSheet("font-size:11px; color:#B8860B;");
        return;
    }
    if (!d.watertight()) {
        m_modelNote->setText(I18n::tr("rah_model_open")
                                 .arg(QFileInfo(path).fileName())
                                 .arg(d.boundaryEdges)
                                 .arg(d.nonManifoldEdges));
        m_modelNote->setStyleSheet("font-size:11px; color:#B8860B;");
        return;
    }

    const double vol_m3 = d.volume() * k * k * k;
    // 入力欄には最小・最大がある。範囲外の値を渡すと **黙って丸められ**、
    // 画面の説明と欄の数字が食い違う (単位を mm と取り違えたときに実際に
    // 起きた: 説明は 0.0 m³、欄は下限の 10)。入れずに理由を出す。
    if (vol_m3 < m_volume->minimum() || vol_m3 > m_volume->maximum()
        || area_m2 < m_surface->minimum() || area_m2 > m_surface->maximum()) {
        m_modelNote->setText(I18n::tr("rah_model_range")
                                 .arg(QFileInfo(path).fileName())
                                 .arg(unit)
                                 .arg(QString::number(vol_m3, 'g', 3))
                                 .arg(QString::number(area_m2, 'g', 3))
                                 .arg(QString::number(m_volume->minimum(), 'g', 3),
                                      QString::number(m_volume->maximum(), 'g', 3)));
        m_modelNote->setStyleSheet("font-size:11px; color:#C0392B;");
        return;
    }
    // 値を入れると valueChanged 経由で applyScalar が走り、RT60 まで更新される
    m_volume->setValue(vol_m3);
    m_surface->setValue(area_m2);

    QString note = I18n::tr("rah_model_ok")
                       .arg(QFileInfo(path).fileName())
                       .arg(mesh.numTriangles)
                       .arg(unit)
                       .arg(QString::number(vol_m3, 'f', 1))
                       .arg(QString::number(area_m2, 'f', 1));
    if (d.signedVolume < 0.0) note += I18n::tr("rah_model_flipped");
    m_modelNote->setText(note);
    m_modelNote->setStyleSheet("font-size:11px; color:#2E7D32;");
}

// 吸音率 α の表 (CSV / TSV) を読んで材質表へ足す。
// NRC は内蔵材と同じく io/AbsorptionCsv の定義 (ASTM C423) で計算するので、
// 取り込んだ行と内蔵行で NRC の意味が食い違わない。
void RoomAcousticsTab::importMaterials()
{
    if (!m_alphaTable) return;
    const QString path = QFileDialog::getOpenFileName(
        this, I18n::tr("rah_mat_import_dlg"), QString(),
        I18n::tr("rah_mat_import_filter"));
    if (path.isEmpty()) return;

    const AbsorptionTable t = readAbsorptionCsv(path);
    if (!t.ok) {
        m_matImportNote->setText(I18n::tr("rah_mat_import_fail").arg(t.error));
        m_matImportNote->setStyleSheet("font-size:11px; color:#C0392B;");
        return;
    }

    // 「＋ 材質を追加…」の行 (最終行) の手前へ挿し込む
    int at = m_alphaTable->rowCount() - 1;
    if (at < 0) at = 0;
    for (const AbsorptionMaterial &m : t.materials) {
        m_alphaTable->insertRow(at);
        m_alphaTable->setItem(at, 0, new QTableWidgetItem(m.name));
        for (int b = 0; b < 6; ++b)
            m_alphaTable->setItem(at, b + 1,
                                  numItem(QString::number(m.alpha[b], 'f', 2)));
        auto *nrc = numItem(QString::number(nrcFromAlpha(m.alpha), 'f', 2));
        QFont bold = nrc->font();
        bold.setBold(true);
        nrc->setFont(bold);
        m_alphaTable->setItem(at, 7, nrc);
        ++at;
    }
    m_alphaTable->setMinimumHeight(m_alphaTable->rowCount() * 30 + 42);

    QString note = I18n::tr("rah_mat_import_ok")
                       .arg(QFileInfo(path).fileName())
                       .arg(int(t.materials.size()));
    if (t.skipped > 0)   note += I18n::tr("rah_mat_import_skip").arg(t.skipped);
    if (t.overUnity > 0) note += I18n::tr("rah_mat_import_over").arg(t.overUnity);
    m_matImportNote->setText(note);
    m_matImportNote->setStyleSheet("font-size:11px; color:#2E7D32;");
}

// 吸音材・散乱体DB — α / s のオクターブバンド表と面への割当 (EASE/ODEON 相当)。
QWidget *RoomAcousticsTab::buildMaterialsPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("rah_mat_section"), page);
    s->vbox()->addWidget(makeHint(I18n::tr("rah_mat_hint"), s));
    auto *tools = new QHBoxLayout();
    auto *search = new QLineEdit(s);
    search->setPlaceholderText(I18n::tr("rah_mat_search"));
    tools->addWidget(search, 1);
    auto *matImport = new QPushButton(I18n::tr("rah_mat_import"), s);
    connect(matImport, &QPushButton::clicked, this,
            &RoomAcousticsTab::importMaterials);
    tools->addWidget(matImport);
    s->vbox()->addLayout(tools);
    m_matImportNote = new QLabel(I18n::tr("rah_mat_import_hint"), s);
    m_matImportNote->setWordWrap(true);
    m_matImportNote->setStyleSheet("font-size:11px; color:#6B7280;");
    s->vbox()->addWidget(m_matImportNote);
    v->addWidget(s);

    // ── 吸音率 α
    auto *sa = new SectionBox(I18n::tr("rah_alpha_section"), page);
    // NRC は持たせない — α から計算する (nrcFromAlpha)。値を並記すると
    // 定義とずれても気付けないため、出所をひとつにする。
    static const struct { const char *key; double a[6]; } kMat[9] = {
        { "rah_m_concrete",    { 0.01, 0.01, 0.02, 0.02, 0.02, 0.03 } },
        { "rah_m_gypsum",      { 0.29, 0.10, 0.05, 0.04, 0.07, 0.09 } },
        { "rah_m_wood_floor",  { 0.15, 0.11, 0.10, 0.07, 0.06, 0.07 } },
        { "rah_m_carpet",      { 0.08, 0.24, 0.57, 0.69, 0.71, 0.73 } },
        { "rah_m_gw50",        { 0.22, 0.60, 0.90, 0.95, 0.90, 0.85 } },
        { "rah_m_perf_gw",     { 0.40, 0.75, 0.85, 0.60, 0.45, 0.30 } },
        { "rah_m_curtain",     { 0.07, 0.31, 0.49, 0.75, 0.70, 0.60 } },
        { "rah_m_seats_full",  { 0.39, 0.57, 0.80, 0.94, 0.92, 0.87 } },
        { "rah_m_seats_empty", { 0.19, 0.37, 0.56, 0.67, 0.61, 0.59 } },
    };
    m_alphaTable = makeStaticTable(sa,
        { I18n::tr("rah_col_material"), "125", "250", "500", "1k", "2k", "4k",
          "NRC" }, 10);
    QTableWidget *alpha = m_alphaTable;
    for (int r = 0; r < 9; ++r) {
        alpha->setItem(r, 0, new QTableWidgetItem(I18n::tr(kMat[r].key)));
        for (int b = 0; b < 6; ++b)
            alpha->setItem(r, b + 1,
                           numItem(QString::number(kMat[r].a[b], 'f', 2)));
        // NRC は表に書いた値ではなく **α から計算する** (ASTM C423)。
        // 表へ直接書くと定義とずれても誰も気付かない — 実際に内蔵表の
        // コンクリートだけ別の流儀 (平均を小数 2 桁へ丸めた 0.02) が
        // 入っていて、残り 8 行 (0.05 刻み) と定義が食い違っていた。
        auto *nrc = numItem(QString::number(nrcFromAlpha(kMat[r].a), 'f', 2));
        QFont bold = nrc->font();
        bold.setBold(true);
        nrc->setFont(bold);
        alpha->setItem(r, 7, nrc);
    }
    auto *addMat = new QTableWidgetItem(I18n::tr("rah_add_material"));
    QFont ital = addMat->font();
    ital.setItalic(true);
    addMat->setFont(ital);
    alpha->setItem(9, 0, addMat);
    alpha->setSpan(9, 0, 1, 8);
    sa->vbox()->addWidget(alpha);
    // NRC が α から計算されていることと、その定義を画面に書く。
    // 書かないと丸めで 0.00 になった行が「値が無い」に見える。
    sa->vbox()->addWidget(makeHint(I18n::tr("rah_nrc_note"), sa));
    v->addWidget(sa);

    // ── 散乱係数 s
    auto *ss = new SectionBox(I18n::tr("rah_scatter_section"), page);
    ss->vbox()->addWidget(makeHint(I18n::tr("rah_scatter_hint"), ss));
    static const struct { const char *key; double s[4]; const char *kind; }
    kScat[5] = {
        { "rah_s_smooth", { 0.05, 0.05, 0.05, 0.10 }, "rah_k_specular" },
        { "rah_s_slight", { 0.05, 0.10, 0.15, 0.25 }, "rah_k_semi" },
        { "rah_s_qrd",    { 0.10, 0.45, 0.70, 0.85 }, "rah_k_diffuse" },
        { "rah_s_poly",   { 0.15, 0.50, 0.75, 0.90 }, "rah_k_diffuse" },
        { "rah_s_seats",  { 0.30, 0.60, 0.70, 0.80 }, "rah_k_high" },
    };
    auto *scat = makeStaticTable(ss,
        { I18n::tr("rah_col_surface"), "125", "500", "1k", "4k",
          I18n::tr("rah_col_kind") }, 5);
    for (int r = 0; r < 5; ++r) {
        scat->setItem(r, 0, new QTableWidgetItem(I18n::tr(kScat[r].key)));
        for (int b = 0; b < 4; ++b)
            scat->setItem(r, b + 1,
                          numItem(QString::number(kScat[r].s[b], 'f', 2)));
        scat->setItem(r, 5, new QTableWidgetItem(I18n::tr(kScat[r].kind)));
    }
    ss->vbox()->addWidget(scat);
    ss->vbox()->addWidget(makeCheck(I18n::tr("rah_scatter_assign"), true, ss));
    ss->vbox()->addWidget(makeCheck(I18n::tr("rah_scatter_freq"), true, ss));
    v->addWidget(ss);

    // ── 面への割当
    auto *sf = new SectionBox(I18n::tr("rah_assign_section"), page);
    static const struct { const char *face, *absorber, *scat, *area; }
    kAssign[4] = {
        { "rah_f_ceiling",  "rah_a_panel_t15",  "rah_s_poly",         "300" },
        { "rah_f_sidewall", "rah_a_wood_panel", "rah_s_qrd",          "180" },
        { "rah_f_rearwall", "rah_m_gw50",       "rah_s_smooth_short", "60"  },
        { "rah_f_floor",    "rah_m_wood_floor", "rah_s_smooth_short", "300" },
    };
    auto *assign = makeStaticTable(sf,
        { I18n::tr("rah_col_face"), I18n::tr("rah_col_absorber"),
          I18n::tr("rah_col_scatterer"), I18n::tr("ra_area") }, 4);
    for (int r = 0; r < 4; ++r) {
        assign->setItem(r, 0, new QTableWidgetItem(I18n::tr(kAssign[r].face)));
        assign->setItem(r, 1,
                        new QTableWidgetItem(I18n::tr(kAssign[r].absorber)));
        assign->setItem(r, 2, new QTableWidgetItem(I18n::tr(kAssign[r].scat)));
        assign->setItem(r, 3, numItem(QString::fromUtf8(kAssign[r].area)));
    }
    sf->vbox()->addWidget(assign);
    v->addWidget(sf);
    v->addStretch(1);

    // 材質名でのインクリメンタル絞り込み (末尾の「材質を追加」行は常に表示)
    connect(search, &QLineEdit::textChanged, this, [alpha](const QString &q) {
        for (int r = 0; r < 9; ++r) {
            const QTableWidgetItem *it = alpha->item(r, 0);
            alpha->setRowHidden(r, !q.isEmpty() && it
                                && !it->text().contains(q, Qt::CaseInsensitive));
        }
    });
    return page;
}

// 電気音響設計 — スピーカー配置/エイミング, ディレイ, STIマップ, GBF (EASE相当)。
QWidget *RoomAcousticsTab::buildReinforcePage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("rah_sr_section"), page);
    s->vbox()->addWidget(makeHint(I18n::tr("rah_sr_hint"), s));
    v->addWidget(s);

    // ── スピーカーシステム (位置・エイミングは室寸法から自動算出)
    auto *sl = new SectionBox(I18n::tr("rah_ls_section"), page);
    m_spTable = makeStaticTable(sl,
        { "", "SP", I18n::tr("rah_col_model"), I18n::tr("rah_col_pos"),
          I18n::tr("rah_col_aim"), I18n::tr("rah_col_gain") }, 5);
    sl->vbox()->addWidget(m_spTable);
    m_spNote = makeHint(I18n::tr("rah_sp_note"), sl);
    sl->vbox()->addWidget(m_spNote);
    auto *lsBtns = new QHBoxLayout();
    // 機種追加 / 自動エイミング / GLL ライブラリは未配線 (絶対規則 5)
    auto *addSpBtn = new QPushButton(I18n::tr("rah_add_speaker"), sl);
    auto *aimBtn = new QPushButton(I18n::tr("rah_auto_aim"), sl);
    auto *gllBtn = new QPushButton(I18n::tr("rah_gll_lib"), sl);
    tabhelp::markNotImplemented(addSpBtn, I18n::tr(tabhelp::notimpl::kData));
    tabhelp::markNotImplemented(aimBtn, I18n::tr("rah_aim_why"));
    tabhelp::markNotImplemented(gllBtn, I18n::tr("rah_gll_why"));
    lsBtns->addWidget(addSpBtn);
    lsBtns->addWidget(aimBtn);
    lsBtns->addWidget(gllBtn);
    lsBtns->addStretch(1);
    sl->vbox()->addLayout(lsBtns);
    v->addWidget(sl);

    // ── 遅延・ディレイタワー (Δt = Δd/c の実計算)
    auto *sd = new SectionBox(I18n::tr("rah_delay_section"), page);
    m_haasCheck = makeCheck(I18n::tr("rah_haas"), true, sd);
    sd->form()->addRow(I18n::tr("rah_delay_row"), m_haasCheck);
    m_delayTable = makeStaticTable(sd,
        { "SP", I18n::tr("rah_col_designpt"), I18n::tr("rah_col_dmain"),
          I18n::tr("rah_col_dsp"), I18n::tr("rah_col_delay") }, 0);
    sd->vbox()->addWidget(m_delayTable);
    m_delayNote = makeHint(QString(), sd);
    sd->vbox()->addWidget(m_delayNote);
    v->addWidget(sd);

    // ── STI マッピング (客席面グリッドで実計算)
    auto *sm = new SectionBox(I18n::tr("rah_sti_section"), page);
    m_stiMap = new StiMapWidget(m_p, sm);
    sm->vbox()->addWidget(m_stiMap);
    auto *badges = new QHBoxLayout();
    m_stiBadge = makeBadge(QString(), kOk, sm);
    m_stiUniBadge = makeBadge(QString(), kOk, sm);
    badges->addWidget(m_stiBadge);
    badges->addWidget(m_stiUniBadge);
    badges->addStretch(1);
    sm->vbox()->addLayout(badges);
    sm->vbox()->addWidget(makeHint(I18n::tr("rah_sti_method"), sm));
    // 校正が無い以上、絶対 SPL は出さない (絶対規則 6)
    m_splNote = makeHint(I18n::tr("rah_spl_uncal"), sm);
    sm->vbox()->addWidget(m_splNote);
    v->addWidget(sm);

    // ── ハウリング余裕 (PAG/NAG)
    auto *sg = new SectionBox(I18n::tr("rah_gbf_section"), page);
    m_micPos = makeHint(QString(), sg);
    sg->form()->addRow(I18n::tr("rah_mic_pos"), m_micPos);
    m_gbfTable = makeStaticTable(sg,
        { I18n::tr("rah_col_metric"), I18n::tr("rah_col_value") }, 8);
    sg->vbox()->addWidget(m_gbfTable);
    auto *gbf = new QHBoxLayout();
    m_gbfBadge = makeBadge(QString(), kOk, sg);
    gbf->addWidget(m_gbfBadge);
    gbf->addWidget(makeHint(I18n::tr("rah_gbf_hint"), sg), 1);
    sg->vbox()->addLayout(gbf);
    m_gbfNote = makeHint(QString(), sg);
    sg->vbox()->addWidget(m_gbfNote);
    auto *notch = makeCheck(I18n::tr("rah_notch"), false, sg);
    sg->vbox()->addWidget(notch);
    m_notchTable = makeStaticTable(sg,
        { I18n::tr("rah_notch_col_f"), I18n::tr("rah_notch_col_kind"),
          I18n::tr("rah_notch_col_q"), I18n::tr("rah_notch_col_n") }, 1);
    m_notchTable->setVisible(false);
    sg->vbox()->addWidget(m_notchTable);
    m_notchNote = makeHint(QString(), sg);
    m_notchNote->setVisible(false);
    sg->vbox()->addWidget(m_notchNote);
    connect(notch, &QCheckBox::toggled, this,
            [this](bool on) { refreshNotchSuggestions(on); });
    v->addWidget(sg);
    v->addStretch(1);

    connect(m_haasCheck, &QCheckBox::toggled, this,
            [this] { refreshReinforcePage(); });
    return page;
}



// ── LF マップ (客席面) ────────────────────────────────────────────────────
// 押されたときだけ計算して出す (常時計算しない — 格子 × 1 次鏡像法なので
// 室が大きいと重い)。何をどう出したかは注記に必ず書く。
void RoomAcousticsTab::showLfMap()
{
    if (!m_lfMap || !m_lfMapNote) return;
    m_lfMap->recompute();
    m_lfMap->setVisible(true);
    m_lfMapNote->setVisible(true);
    const QString dash = QString::fromUtf8("—");
    m_lfMapNote->setText(I18n::tr("rah_lf_map_note")
        .arg(m_lfMap->valid() ? QString::number(m_lfMap->mean(), 'f', 2) : dash,
             m_lfMap->valid() ? QString::number(m_lfMap->lo(), 'f', 2) : dash,
             m_lfMap->valid() ? QString::number(m_lfMap->hi(), 'f', 2) : dash));
}

// ── notch フィルタの候補 ──────────────────────────────────────────────────
// 室のモード (剛壁・直方体の閉形式) のうち、シュレーダー周波数以下のものを
// 候補として出す。**どの周波数で鳴くかはループ応答で決まるのでここでは
// 予測しない** — その区別を注記に必ず書く (絶対規則 5 と同じ趣旨)。
void RoomAcousticsTab::refreshNotchSuggestions(bool on)
{
    if (!m_notchTable || !m_notchNote) return;
    if (!on) {
        m_notchTable->setVisible(false);
        m_notchNote->setVisible(false);
        return;
    }
    namespace rm = ofd::acoustics::roommodes;
    const AcousticOpts &a = m_p->acoustic();
    // T60 は中音域 (500 Hz / 1 kHz の平均) — 画面の他の指標と同じ取り方
    const double T = (rt60(a, 2) + rt60(a, 3)) / 2.0;
    const double c = rm::soundSpeed(20.0);       // 20 ℃ の乾燥空気
    const std::vector<rm::NotchCandidate> cs =
        rm::notchCandidates(a.roomL, a.roomW, a.roomH, c, T, 24);

    m_notchNote->setVisible(true);
    if (cs.empty()) {
        m_notchTable->setVisible(false);
        m_notchNote->setText(I18n::tr("rah_notch_none"));
        return;
    }
    const double fs = rm::schroederFrequency(T, a.roomL * a.roomW * a.roomH);
    const double bw = 2.2 / T;

    // 行数が変わるので高さも合わせる (makeStaticTable は生成時の行数で
    // 最小高さを決めるため、増やしただけでは表示領域が足りない)
    m_notchTable->setRowCount(int(cs.size()));
    m_notchTable->setMinimumHeight(int(cs.size()) * 30 + 42);
    for (int i = 0; i < int(cs.size()); ++i) {
        const rm::NotchCandidate &n = cs[std::size_t(i)];
        const char *kindKey = (n.mode.kind == rm::ModeAxial) ? "rah_notch_axial"
                            : (n.mode.kind == rm::ModeTangential)
                                  ? "rah_notch_tang" : "rah_notch_obl";
        m_notchTable->setItem(i, 0, numItem(QString::number(n.freqHz, 'f', 1)));
        m_notchTable->setItem(i, 1, new QTableWidgetItem(
            QStringLiteral("%1 (%2,%3,%4)").arg(I18n::tr(kindKey))
                .arg(n.mode.nx).arg(n.mode.ny).arg(n.mode.nz)));
        m_notchTable->setItem(i, 2, numItem(QString::number(n.q, 'f', 1)));
        m_notchTable->setItem(i, 3, numItem(QString::number(n.coincident)));
    }
    m_notchTable->setVisible(true);
    m_notchNote->setText(I18n::tr("rah_notch_note")
        .arg(QString::number(fs, 'f', 1),
             QString::number(bw, 'f', 2),
             QString::number(T, 'f', 2)));
}

QWidget *RoomAcousticsTab::buildNoisePage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("ra_noise_section"), page);
    auto *hint = new QLabel(I18n::tr("ra_noise_hint"), s);
    hint->setWordWrap(true);
    s->vbox()->addWidget(hint);

    m_noise = new QTableWidget(1, 7, s);
    m_noise->setHorizontalHeaderLabels(
        { "63", "125", "250", "500", "1k", "2k", "4k" });
    m_noise->setVerticalHeaderLabels({ I18n::tr("ra_noise_row") });
    m_noise->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_noise->setMaximumHeight(70);
    s->vbox()->addWidget(m_noise);
    v->addWidget(s);

    auto *sp = new SectionBox(I18n::tr("ra_nc_section"), page);
    m_ncPlot = new MiniPlot(sp);
    m_ncPlot->setLabels(I18n::tr("ra_octave_hz"), "SPL [dB]");
    m_ncPlot->setXTickPow10(true);
    m_ncPlot->setMinimumHeight(160);
    sp->vbox()->addWidget(m_ncPlot);
    m_ncBadge = new QLabel(sp);
    m_ncBadge->setStyleSheet("font-weight:600; font-size:13px;");
    sp->vbox()->addWidget(m_ncBadge);
    auto *guide = new QLabel(I18n::tr("ra_nc_guide"), sp);
    guide->setWordWrap(true);
    sp->vbox()->addWidget(guide);
    v->addWidget(sp);

    // ── 騒音源内訳 (mock room-acoustics.jsx:697-709) — 編集可テーブル ──
    auto *sn = new SectionBox(I18n::tr("rah_ns_section"), page);
    sn->vbox()->addWidget(makeHint(I18n::tr("rah_ns_hint"), sn));
    m_noiseSrc = new QTableWidget(0, 4, sn);
    m_noiseSrc->setHorizontalHeaderLabels({
        "", I18n::tr("rah_ns_col_source"), I18n::tr("rah_ns_col_level"),
        I18n::tr("rah_ns_col_measure") });
    m_noiseSrc->horizontalHeader()->setSectionResizeMode(
        QHeaderView::ResizeToContents);
    m_noiseSrc->horizontalHeader()->setStretchLastSection(true);
    m_noiseSrc->verticalHeader()->setVisible(false);
    m_noiseSrc->setMinimumHeight(150);
    sn->vbox()->addWidget(m_noiseSrc);
    auto *nsBtns = new QHBoxLayout();
    auto *nsAdd = new QPushButton(I18n::tr("rah_ns_add"), sn);
    auto *nsDel = new QPushButton(I18n::tr("rah_ns_del"), sn);
    nsBtns->addWidget(nsAdd);
    nsBtns->addWidget(nsDel);
    nsBtns->addStretch(1);
    sn->vbox()->addLayout(nsBtns);
    v->addWidget(sn);
    v->addStretch(1);

    connect(m_noise, &QTableWidget::cellChanged, this, [this] {
        if (m_updating) return;
        AcousticOpts &a = m_p->acoustic();
        for (int b = 0; b < 7; ++b)
            if (auto *it = m_noise->item(0, b))
                a.noiseLevels[b] = it->text().toDouble();
        recomputeAll();
        m_p->touch();
    });
    connect(m_noiseSrc, &QTableWidget::cellChanged, this, [this] {
        if (m_updating) return;
        applyNoiseSources();
        m_p->touch();
    });
    connect(nsAdd, &QPushButton::clicked, this, [this] {
        NoiseSourceRow r;
        r.name = I18n::tr("rah_ns_new");
        r.measure = QString::fromUtf8("—");
        m_p->acoustic().noiseSources.push_back(r);
        refreshNoiseSources();
        m_p->touch();
    });
    connect(nsDel, &QPushButton::clicked, this, [this] {
        const int r = m_noiseSrc->currentRow();
        auto &rows = m_p->acoustic().noiseSources;
        if (r >= 0 && r < rows.size()) {
            rows.removeAt(r);
            refreshNoiseSources();
            m_p->touch();
        }
    });
    return page;
}

QWidget *RoomAcousticsTab::buildDefectsPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("ra_defect_section"), page);
    auto *hint = new QLabel(I18n::tr("ra_defect_hint"), s);
    hint->setWordWrap(true);
    s->vbox()->addWidget(hint);
    m_defects = new QTableWidget(0, 4, s);
    m_defects->setHorizontalHeaderLabels({
        I18n::tr("ra_defect"), I18n::tr("ra_place"),
        I18n::tr("ra_cause"), I18n::tr("ra_severity") });
    m_defects->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_defects->verticalHeader()->setVisible(false);
    m_defects->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_defects->setMinimumHeight(140);
    s->vbox()->addWidget(m_defects);
    v->addWidget(s);

    auto *sr = new SectionBox(I18n::tr("ra_recommend_section"), page);
    m_recommend = new QLabel(sr);
    m_recommend->setWordWrap(true);
    m_recommend->setTextFormat(Qt::RichText);
    sr->vbox()->addWidget(m_recommend);

    // ── 改善後の再シミュレーション (mock room-acoustics.jsx:735) ──
    // 検出障害の対象面 α をフラッター ≥0.30 / エコー ≥0.40 に引き上げた
    // コピーで試算する。モデル (AcousticOpts) は書き換えない。
    auto *resimRow = new QHBoxLayout();
    auto *resimBtn = new QPushButton(I18n::tr("rah_resim"), sr);
    resimBtn->setStyleSheet("font-weight:600;");
    resimRow->addWidget(resimBtn);
    resimRow->addWidget(makeHint(I18n::tr("rah_resim_hint"), sr), 1);
    sr->vbox()->addLayout(resimRow);
    m_resimResult = new QLabel(sr);
    m_resimResult->setWordWrap(true);
    m_resimResult->setStyleSheet("font-weight:600;");
    m_resimResult->setVisible(false);
    sr->vbox()->addWidget(m_resimResult);
    v->addWidget(sr);
    v->addStretch(1);

    connect(resimBtn, &QPushButton::clicked, this,
            &RoomAcousticsTab::resimulateImproved);
    return page;
}

// 騒音源内訳: widgets → model (先頭列チェック / 名前 / dB(A) / 対策)
void RoomAcousticsTab::applyNoiseSources()
{
    auto &rows = m_p->acoustic().noiseSources;
    for (int r = 0; r < m_noiseSrc->rowCount() && r < rows.size(); ++r) {
        NoiseSourceRow &row = rows[r];
        if (auto *en = m_noiseSrc->item(r, 0))
            row.enabled = en->checkState() == Qt::Checked;
        if (auto *nm = m_noiseSrc->item(r, 1))
            row.name = nm->text();
        if (auto *lv = m_noiseSrc->item(r, 2))
            row.level_dBA = lv->text().toDouble();
        if (auto *ms = m_noiseSrc->item(r, 3))
            row.measure = ms->text();
    }
}

// 騒音源内訳: model → widgets (行追加/削除・refresh 共用)
void RoomAcousticsTab::refreshNoiseSources()
{
    m_updating = true;
    const auto &rows = m_p->acoustic().noiseSources;
    m_noiseSrc->setRowCount(rows.size());
    for (int r = 0; r < rows.size(); ++r) {
        const NoiseSourceRow &row = rows[r];
        m_noiseSrc->setItem(r, 0, checkItem(row.enabled));
        m_noiseSrc->setItem(r, 1, new QTableWidgetItem(row.name));
        m_noiseSrc->setItem(r, 2, numItem(
            QString::number(row.level_dBA, 'f', 0)));
        m_noiseSrc->setItem(r, 3, new QTableWidgetItem(row.measure));
    }
    m_updating = false;
}

// 改善後の再シミュレーション — 検出障害の対象面 α を引き上げた試算。
// フラッターエコー: 対向面ペアの両面を α≥0.30 へ、
// ロングディレイエコー: 反射面を α≥0.40 へ (全帯域)。モデルは不変。
void RoomAcousticsTab::resimulateImproved()
{
    const AcousticOpts &a0 = m_p->acoustic();
    double src[3], rcv[3];
    sourcePos(src);
    receiverPos(m_rcvBox->currentIndex(), rcv);
    const QVector<Defect> before = detectDefects(a0, src, rcv);

    AcousticOpts trial = a0;   // コピーで試算 (モデルは書き換えない)
    auto raiseRole = [&trial](int role, double target) {
        for (AbsorptionRow &r : trial.absorption)
            if (r.enabled && r.role == role)
                for (double &al : r.alpha)
                    al = std::max(al, target);
    };
    const QString kFloor = QString::fromUtf8("床");
    const QString kCeil  = QString::fromUtf8("天井");
    const QString kSide  = QString::fromUtf8("側壁");
    const QString kRear  = QString::fromUtf8("後壁");
    for (const Defect &d : before) {
        if (d.name.contains(QString::fromUtf8("フラッター"))) {
            // place: 側壁L-R間 / 床-天井間 / 舞台-後壁間 (detectDefects)
            if (d.place.contains(kSide)) {
                raiseRole(AbsorptionRow::SideWall, 0.30);
            } else if (d.place.contains(kFloor)) {
                raiseRole(AbsorptionRow::Floor, 0.30);
                raiseRole(AbsorptionRow::Ceiling, 0.30);
            } else {
                raiseRole(AbsorptionRow::SideWall, 0.30);
                raiseRole(AbsorptionRow::RearWall, 0.30);
            }
        } else {
            // place: 反射面名 (床/天井/側壁L/側壁R/舞台側/後壁)
            if (d.place.contains(kFloor))     raiseRole(AbsorptionRow::Floor, 0.40);
            else if (d.place.contains(kCeil)) raiseRole(AbsorptionRow::Ceiling, 0.40);
            else if (d.place.contains(kRear)) raiseRole(AbsorptionRow::RearWall, 0.40);
            else                              raiseRole(AbsorptionRow::SideWall, 0.40);
        }
    }
    const QVector<Defect> after = detectDefects(trial, src, rcv);

    auto rtMid = [](const AcousticOpts &x) {
        return (rt60(x, 2) + rt60(x, 3)) / 2.0;
    };
    m_resimResult->setText(I18n::tr("rah_resim_result")
        .arg(QString::number(rtMid(a0), 'f', 2),
             QString::number(rtMid(trial), 'f', 2),
             QString::number(totalAbsorption(a0, 3), 'f', 0),
             QString::number(totalAbsorption(trial, 3), 'f', 0),
             QString::number(before.size()),
             QString::number(after.size())));
    m_resimResult->setVisible(true);
}

// ── model → widgets ─────────────────────────────────────────────────────────
void RoomAcousticsTab::refresh()
{
    m_updating = true;
    const AcousticOpts &a = m_p->acoustic();

    m_roomL->setValue(a.roomL);
    m_roomW->setValue(a.roomW);
    m_roomH->setValue(a.roomH);
    m_volume->setValue(a.volume);
    m_surface->setValue(a.surface);
    m_occupancy->setCurrentIndex(qBound(0, a.occupancy, 2));
    m_formula->setCurrentIndex(qBound(0, a.rtFormula, 2));

    // 吸音バジェット表
    m_budget->setRowCount(a.absorption.size());
    for (int r = 0; r < a.absorption.size(); ++r) {
        const AbsorptionRow &row = a.absorption[r];
        auto *en = new QTableWidgetItem;
        en->setCheckState(row.enabled ? Qt::Checked : Qt::Unchecked);
        en->setFlags(Qt::ItemIsEnabled | Qt::ItemIsUserCheckable);
        m_budget->setItem(r, 0, en);
        auto *nm = new QTableWidgetItem(row.name);
        m_budget->setItem(r, 1, nm);
        const bool air = row.role == AbsorptionRow::Air;
        auto num = [air](double v, bool editable) {
            auto *it = new QTableWidgetItem(
                air && !editable ? QStringLiteral("—")
                                 : QString::number(v, 'g', 4));
            if (air && !editable)
                it->setFlags(it->flags() & ~Qt::ItemIsEditable);
            return it;
        };
        m_budget->setItem(r, 2, num(row.area, false));
        m_budget->setItem(r, 3, num(row.alpha[0], false));
        m_budget->setItem(r, 4, num(row.alpha[2], false));
        m_budget->setItem(r, 5, num(row.alpha[3], false));
        m_budget->setItem(r, 6, num(row.alpha[5], false));
        // A@1k (Air は airA を直接編集)
        const double A1k = air
            ? row.airA
            : row.alpha[3] * row.area
              * (row.role == AbsorptionRow::Audience
                     ? occupancyFactor(a.occupancy) : 1.0);
        auto *aItem = new QTableWidgetItem(QString::number(A1k, 'f', 0));
        if (!air) aItem->setFlags(aItem->flags() & ~Qt::ItemIsEditable);
        m_budget->setItem(r, 7, aItem);
    }

    // 騒音レベル
    for (int b = 0; b < 7; ++b)
        m_noise->setItem(0, b, new QTableWidgetItem(
            QString::number(a.noiseLevels[b], 'f', 0)));

    m_updating = false;
    refreshNoiseSources();
    refreshHallDerived();
    recomputeAll();
}

// ── ホールプリセット ────────────────────────────────────────────────────────
// 選択されたホールの室容積 V を AcousticOpts へ (唯一の永続化フック)。
// 残響計算・カバレッジは V に依存するので refresh() 経由で全ページを更新する。
void RoomAcousticsTab::applyHallPreset()
{
    if (m_updating) return;
    const HallView H = currentHallView(m_catOpera->isChecked(),
                                       m_hallBox->currentIndex(),
                                       m_operaBox->currentIndex());
    AcousticOpts &a = m_p->acoustic();
    a.volume = H.V;
    refresh();
    m_p->touch();
}

// プリセット由来の表示 (公表値テーブル / IR解析 / 空間印象 / ステージ) を更新。
void RoomAcousticsTab::refreshHallDerived()
{
    const HallView C = currentHallView(false, m_hallBox->currentIndex(), 0);
    const HallView O = currentHallView(true, 0, m_operaBox->currentIndex());
    const HallView &H = m_catOpera->isChecked() ? O : C;

    auto sec = [](double v) { return QString::number(v, 'f', 2) + " s"; };
    auto db  = [](double v) {
        return (v > 0 ? QStringLiteral("+") : QString())
               + QString::number(v, 'f', 1) + " dB";
    };
    auto ms  = [](int v) { return QString::number(v) + " ms"; };
    const QString arrow = QString::fromUtf8("▸ ");

    // ── 世界のコンサートホール pane
    m_hallType->setText(C.type);
    m_hallInfo->setText(C.info);
    m_hallNote->setText(arrow + C.note);
    setRowCells(m_hallMetrics, 0, { sec(C.RT), sec(C.EDT), db(C.C80),
                                    "+" + QString::number(C.G, 'f', 1) + " dB",
                                    ms(C.ITDG),
                                    QString::number(C.BQI, 'f', 2) });

    // ── 日本のオペラ対応ホール pane
    m_operaType->setText(O.type);
    m_operaInfo->setText(O.info);
    m_operaClosed->setText(I18n::tr("rah_closed") + ": " + O.closure);
    m_operaClosed->setVisible(O.closed);
    m_operaNote->setText(arrow + O.note);
    m_operaNote->setVisible(!O.note.isEmpty());
    setRowCells(m_operaMetrics, 0, { sec(O.RT), sec(O.EDT), db(O.C80),
                                     "+" + QString::number(O.G, 'f', 1) + " dB",
                                     ms(O.ITDG) });
    m_operaMetrics->setItem(0, 5, badgeItem(
        I18n::tr(O.measured ? "rah_measured" : "rah_estimated"),
        O.measured ? kOk : kWarn));
    setRowCells(m_operaPit, 0, { O.pit, O.ensemble, O.stage });

    // ── 客席カバレッジ: 実測 (公表値) の検証目標
    m_covRefNote->setText(I18n::tr("rah_cov_ref")
        .arg(QString::number(H.RT, 'f', 2), QString::number(H.C80, 'f', 1),
             QString::number(H.G, 'f', 1), QString::number(H.ITDG)));

    // IR解析 / 空間印象は実計算 (refreshIrPage / refreshSpatialPage) 側で更新。

    // ステージ/可変音響の RT は吸音バジェットからの実計算
    // (refreshVariableAcoustics) 側で更新する。
}

// ── 可変音響 ────────────────────────────────────────────────────────────────
// 表 (有無・状態・面積) は .ofdx に保存しない画面上の検討用の入力。計算は
// roomac::variableAcousticsCase (吸音バジェットへ機構の面を適用して rt60)。
QVector<roomac::VaMechanism> RoomAcousticsTab::vaMechanismsFromTable() const
{
    QVector<roomac::VaMechanism> m = roomac::defaultVaMechanisms();
    for (int r = 0; r < m.size() && m_vaTable && r < m_vaTable->rowCount(); ++r) {
        const QTableWidgetItem *en = m_vaTable->item(r, 0);
        m[r].enabled = !en || en->checkState() == Qt::Checked;
        if (r < m_vaArea.size()) m[r].area = m_vaArea[r]->value();
    }
    return m;
}

QVector<int> RoomAcousticsTab::vaStatesFromTable() const
{
    QVector<int> st;
    for (QComboBox *c : m_vaState) st << c->currentIndex();
    return st;
}

static QString vaFormulaName(int f)
{
    return f == 0 ? QStringLiteral("Sabine")
         : f == 2 ? QStringLiteral("Fitzroy") : QStringLiteral("Eyring");
}

static QString vaErrorText(const roomac::VaCase &c,
                           const QVector<roomac::VaMechanism> &m)
{
    const roomac::VaMechanism &x = m.value(c.failedMech);
    return I18n::tr("rah_va_err_area")
        .arg(I18n::tr(x.key), QString::number(x.area, 'f', 0),
             QString::number(c.haveArea, 'f', 0));
}

void RoomAcousticsTab::refreshVariableAcoustics()
{
    if (!m_vaTable) return;
    const AcousticOpts &a = m_p->acoustic();
    const QVector<roomac::VaMechanism> mech = vaMechanismsFromTable();
    const QVector<int> st = vaStatesFromTable();
    const int f = qBound(0, a.rtFormula, 2);

    const roomac::VaCase now = roomac::variableAcousticsCase(a, mech, st, f);
    if (now.ok) {
        QString t = I18n::tr("rah_va_now")
            .arg(QString::number(now.rtMid, 'f', 2), vaFormulaName(f));
        if (now.overSurface)
            t += QStringLiteral("\n") + I18n::tr("rah_va_warn_surface")
                .arg(QString::number(now.listedArea, 'f', 0),
                     QString::number(a.surface, 'f', 0));
        m_stageRtBadge->setText(t);
        m_stageRtBadge->setStyleSheet(QStringLiteral("color:%1; font-weight:600;")
            .arg(QLatin1String(now.overSurface ? kWarn : kAcc)));
    } else {
        m_stageRtBadge->setText(vaErrorText(now, mech));
        m_stageRtBadge->setStyleSheet(QStringLiteral("color:%1; font-weight:600;")
            .arg(QLatin1String(kErr)));
    }

    // 各機構の ΔT_mid = T_mid(1 番目の状態) − T_mid(2 番目の状態)
    // (他の機構は表の状態のまま)
    for (int r = 0; r < mech.size() && r < m_vaTable->rowCount(); ++r) {
        QString cell = QString::fromUtf8("—");
        if (mech[r].enabled && mech[r].active) {
            cell = I18n::tr("rah_va_active_na");
        } else if (mech[r].enabled) {
            QVector<int> s0 = st, s1 = st;
            s0[r] = 0;
            s1[r] = 1;
            const roomac::VaCase c0 = roomac::variableAcousticsCase(a, mech, s0, f);
            const roomac::VaCase c1 = roomac::variableAcousticsCase(a, mech, s1, f);
            if (c0.ok && c1.ok) {
                const double d = c0.rtMid - c1.rtMid;
                cell = (d >= 0 ? QStringLiteral("+") : QString())
                       + QString::number(d, 'f', 2) + QStringLiteral(" s");
            }
        }
        if (QTableWidgetItem *it = m_vaTable->item(r, 4)) it->setText(cell);
    }

    // 一括解析が読む入力 (吸音バジェット・式・機構の表) が変わったときだけ
    // 結果を消す。Project::changed は他タブの編集でも飛ぶので、4 ケースを
    // 計算し直して表示中の値と食い違うかで判定する (4 ケースなので安い)
    if (m_vaHasResult && vaBatchKey() != m_vaResultKey) {
        m_vaHasResult = false;
        m_vaResult->setVisible(false);
        m_vaCsvBtn->setEnabled(false);
        m_vaResultNote->setText(I18n::tr("rah_va_stale"));
        m_vaResultNote->setVisible(true);
    }
}

QVector<double> RoomAcousticsTab::vaBatchKey() const
{
    const AcousticOpts &a = m_p->acoustic();
    const QVector<roomac::VaMechanism> mech = vaMechanismsFromTable();
    const int f = qBound(0, a.rtFormula, 2);
    QVector<double> key;
    key << f;
    for (int p = 0; p < 4; ++p) {
        const roomac::VaCase c =
            roomac::variableAcousticsCase(a, mech, roomac::vaPresetStates(p), f);
        key << (c.ok ? 1 : 0) << c.failedMech << (c.overSurface ? 1 : 0);
        for (double t : c.rt) key << t;
    }
    for (const roomac::VaMechanism &m : mech) key << (m.enabled ? 1 : 0);
    return key;
}

void RoomAcousticsTab::runVariableAcousticsBatch()
{
    const AcousticOpts &a = m_p->acoustic();
    const QVector<roomac::VaMechanism> mech = vaMechanismsFromTable();
    const int f = qBound(0, a.rtFormula, 2);
    static const char *const kCase[4] = {
        "rah_va_case_concert", "rah_va_case_opera",
        "rah_va_case_speech",  "rah_va_case_popular" };
    QStringList problems;
    for (int p = 0; p < 4; ++p) {
        const QVector<int> st = roomac::vaPresetStates(p);
        // 機構の状態の要約 (表で外した機構は出さない)
        QStringList sum;
        for (int r = 0; r < mech.size() && r < 4; ++r) {
            if (!mech[r].enabled) continue;
            sum << I18n::tr(mech[r].key) + QStringLiteral(": ")
                       + I18n::tr(kVaStates[r][qBound(0, st.value(r), 1)]);
        }
        m_vaResult->setItem(p, 0, new QTableWidgetItem(I18n::tr(kCase[p])));
        m_vaResult->setItem(p, 1, new QTableWidgetItem(sum.join(QStringLiteral(" / "))));
        const roomac::VaCase c = roomac::variableAcousticsCase(a, mech, st, f);
        for (int b = 0; b < 6; ++b)
            m_vaResult->setItem(p, 2 + b, numItem(c.ok
                ? QString::number(c.rt[b], 'f', 2) : QString::fromUtf8("—")));
        m_vaResult->setItem(p, 8, numItem(c.ok
            ? QString::number(c.rtMid, 'f', 2) : QString::fromUtf8("—")));
        if (!c.ok) {
            problems << I18n::tr(kCase[p]) + QStringLiteral(": ") + vaErrorText(c, mech);
        } else if (c.overSurface) {
            problems << I18n::tr(kCase[p]) + QStringLiteral(": ")
                + I18n::tr("rah_va_warn_surface")
                      .arg(QString::number(c.listedArea, 'f', 0),
                           QString::number(a.surface, 'f', 0));
        }
    }
    QString note = I18n::tr("rah_va_result_note").arg(vaFormulaName(f));
    if (!problems.isEmpty())
        note += QStringLiteral("\n") + problems.join(QStringLiteral("\n"));
    m_vaResultNote->setText(note);
    m_vaResultNote->setVisible(true);
    m_vaResult->setVisible(true);
    m_vaCsvBtn->setEnabled(true);
    m_vaHasResult = true;
    m_vaResultKey = vaBatchKey();
}

void RoomAcousticsTab::exportVariableAcousticsCsv()
{
    if (!m_vaHasResult) return;
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("rah_va_csv"), "variable_acoustics.csv", "CSV (*.csv)");
    if (path.isEmpty()) return;
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream out(&file);
    out.setEncoding(QStringConverter::Utf8);
    auto quote = [](QString v) {
        v.replace('"', QStringLiteral("\"\""));
        return '"' + v + '"';
    };
    QStringList head;
    for (int c = 0; c < m_vaResult->columnCount(); ++c)
        head << quote(m_vaResult->horizontalHeaderItem(c)->text());
    out << head.join(',') << '\n';
    for (int r = 0; r < m_vaResult->rowCount(); ++r) {
        QStringList row;
        for (int c = 0; c < m_vaResult->columnCount(); ++c) {
            const QTableWidgetItem *it = m_vaResult->item(r, c);
            const QString v = it ? it->text() : QString();
            row << (c < 2 ? quote(v) : v);
        }
        out << row.join(',') << '\n';
    }
}

// ── IR解析ページ ────────────────────────────────────────────────────────────
// 統計推定: 吸音バジェット → 帯域別 RT60 (roomac::rt60) → Barron の Schroeder
// 曲線 → ISO 3382-1 の回帰区間で EDT/T20/T30。C80/D50/Ts は Barron の閉形式。
// 実測WAV : RirAnalyzer (src/acoustics/core) の解析値。評価不能な帯域は「—」。
void RoomAcousticsTab::refreshIrPage()
{
    const AcousticOpts &a = m_p->acoustic();
    const QString dash = QString::fromUtf8("—");
    const bool wantMeas = (m_irSrcBox->currentIndex() == 1);
    const bool measOk = wantMeas && m_measIr.loaded;
    const int rcvIdx = qBound(0, m_rcvBox->currentIndex(), 3);

    // 実測ファイル欄はモデル (OperaAcousticSettings::rirPath) の View
    const QString path = m_p->operaAcoustic().rirPath;
    if (m_irFileEdit->text() != path) {
        const bool prev = m_updating;
        m_updating = true;
        m_irFileEdit->setText(path);
        m_updating = prev;
    }
    m_irRunBtn->setEnabled(!path.trimmed().isEmpty());
    m_irStatus->setText(m_measIr.status.isEmpty()
        ? I18n::tr("rah_ir_status_none") : m_measIr.status);

    double src[3], rcv[3];
    sourcePos(src);
    receiverPos(rcvIdx, rcv);
    const double r = dist3(src, rcv);

    // 統計推定 (検証表の「シミュ」列にも使うので常に計算する)
    DecayTimes st[6];
    SeatMetrics sm[6];
    for (int b = 0; b < 6; ++b) {
        const double T = rt60(a, b);
        st[b] = decayTimes(schroederCurve(r, T, a.volume,
                                          std::max(0.5, 1.6 * T), 400));
        sm[b] = seatMetrics(r, T, a.volume);
    }

    // ── 帯域別指標
    static const char *kIrRow[6] = { "EDT [s]", "T20 [s]", "T30 [s]",
                                     "C80 [dB]", "D50 [-]", "Ts [ms]" };
    // INR 行は実測解析のときだけ意味がある (統計推定にノイズフロアは無い)
    const bool showInr = m_inrCheck && m_inrCheck->isChecked() && measOk;
    m_irBandTable->setRowCount(showInr ? 7 : 6);
    for (int i = 0; i < 6; ++i)
        m_irBandTable->setItem(i, 0,
            new QTableWidgetItem(QString::fromUtf8(kIrRow[i])));
    if (showInr)
        m_irBandTable->setItem(6, 0,
            new QTableWidgetItem(I18n::tr("rah_inr_row")));
    auto mv = [&](const MeasuredValue &x, int dec) {
        return x.ok ? QString::number(x.v, 'f', dec) : dash;
    };
    auto sv = [&](double x, int dec) {
        return x > 0 ? QString::number(x, 'f', dec) : dash;
    };
    for (int b = 0; b < 6; ++b) {
        QString c[6];
        if (wantMeas && !measOk) {
            for (int i = 0; i < 6; ++i) c[i] = dash;
        } else if (measOk) {
            c[0] = mv(m_measIr.edt[b], 2); c[1] = mv(m_measIr.t20[b], 2);
            c[2] = mv(m_measIr.t30[b], 2); c[3] = mv(m_measIr.c80[b], 1);
            c[4] = mv(m_measIr.d50[b], 2); c[5] = mv(m_measIr.ts[b], 0);
        } else {
            c[0] = sv(st[b].EDT, 2); c[1] = sv(st[b].T20, 2);
            c[2] = sv(st[b].T30, 2);
            c[3] = QString::number(sm[b].C80, 'f', 1);
            c[4] = QString::number(sm[b].D50, 'f', 2);
            c[5] = QString::number(sm[b].Ts, 'f', 0);
        }
        for (int i = 0; i < 6; ++i)
            m_irBandTable->setItem(i, b + 1, numItem(c[i]));

        if (!showInr) continue;
        const MeasuredValue &inr = m_measIr.inr[b];
        QTableWidgetItem *it = numItem(inr.ok ? QString::number(inr.v, 'f', 1)
                                              : dash);
        if (inr.ok) {
            // ISO 3382-2 の要求 (T30 45 / T20 35 / EDT 20 dB) に照らして色付け。
            // 「足りない」ことと「何 dB 足りないか」を両方見せる。
            using acoustics::DecayMetricKind;
            using acoustics::inrSufficient;
            using acoustics::requiredInrDb;
            const bool okT30 = inrSufficient(inr.v, DecayMetricKind::T30);
            const bool okT20 = inrSufficient(inr.v, DecayMetricKind::T20);
            const bool okEdt = inrSufficient(inr.v, DecayMetricKind::EDT);
            it->setForeground(QColor(okT30 ? kOk : okT20 ? kWarn : kErr));
            it->setToolTip(I18n::tr("rah_inr_cell_tip")
                .arg(QString::number(inr.v, 'f', 1),
                     QString::number(requiredInrDb(DecayMetricKind::EDT), 'f', 0),
                     QString::number(requiredInrDb(DecayMetricKind::T20), 'f', 0),
                     QString::number(requiredInrDb(DecayMetricKind::T30), 'f', 0),
                     I18n::tr(okEdt ? "rah_inr_yes" : "rah_inr_no"),
                     I18n::tr(okT20 ? "rah_inr_yes" : "rah_inr_no"),
                     I18n::tr(okT30 ? "rah_inr_yes" : "rah_inr_no")));
        }
        m_irBandTable->setItem(6, b + 1, it);
    }

    // ── INR のまとめ (どの帯域が何に足りないか)
    if (m_inrNote) {
        if (!showInr) {
            m_inrNote->setText(m_inrCheck && m_inrCheck->isChecked()
                                   ? I18n::tr("rah_inr_measonly") : QString());
        } else {
            using acoustics::DecayMetricKind;
            using acoustics::inrSufficient;
            static const char *kBandLbl[6] = { "125", "250", "500", "1k",
                                               "2k", "4k" };
            QStringList shortT30, shortT20;
            double worst = 0.0;
            bool haveWorst = false;
            for (int b = 0; b < 6; ++b) {
                if (!m_measIr.inr[b].ok) continue;
                const double v = m_measIr.inr[b].v;
                if (!haveWorst || v < worst) { worst = v; haveWorst = true; }
                if (!inrSufficient(v, DecayMetricKind::T30))
                    shortT30 << QString::fromUtf8(kBandLbl[b]);
                if (!inrSufficient(v, DecayMetricKind::T20))
                    shortT20 << QString::fromUtf8(kBandLbl[b]);
            }
            if (!haveWorst) {
                m_inrNote->setText(I18n::tr("rah_inr_none"));
            } else if (shortT30.isEmpty()) {
                m_inrNote->setText(I18n::tr("rah_inr_all_ok")
                                       .arg(QString::number(worst, 'f', 1)));
            } else {
                m_inrNote->setText(I18n::tr("rah_inr_short")
                    .arg(shortT30.join(QStringLiteral(", ")),
                         shortT20.isEmpty() ? I18n::tr("rah_inr_none_band")
                                            : shortT20.join(QStringLiteral(", ")),
                         QString::number(worst, 'f', 1)));
            }
        }
    }

    // ── ESS 逆畳み込みの状態 (プロジェクト読込にも追従させる)
    if (m_sweepNote) {
        const OperaAcousticSettings &oa = m_p->operaAcoustic();
        if (m_essCheck && !m_updating) {
            const bool prev = m_updating;
            m_updating = true;
            m_essCheck->setChecked(oa.sweepDeconvolve);
            m_harmCheck->setChecked(oa.sweepHarmonics);
            m_harmCheck->setEnabled(oa.sweepDeconvolve);
            m_sweepF1->setText(QString::number(oa.sweepStartHz, 'g', 6));
            m_sweepF2->setText(QString::number(oa.sweepEndHz, 'g', 6));
            m_sweepT->setText(QString::number(oa.sweepSec, 'g', 6));
            m_sweepF1->setEnabled(oa.sweepDeconvolve);
            m_sweepF2->setEnabled(oa.sweepDeconvolve);
            m_sweepT->setEnabled(oa.sweepDeconvolve);
            m_updating = prev;
        }
        if (!m_sweepResult.isEmpty())      m_sweepNote->setText(m_sweepResult);
        else if (oa.sweepDeconvolve)       m_sweepNote->setText(I18n::tr("rah_sweep_pending"));
        else                               m_sweepNote->setText(I18n::tr("rah_sweep_off"));
    }

    // ── 算出方法の明示
    if (wantMeas && !measOk) {
        m_irMethodNote->setText(I18n::tr("rah_ir_notloaded"));
    } else if (measOk) {
        m_irMethodNote->setText(I18n::tr("rah_ir_method_meas"));
    } else {
        m_irMethodNote->setText(I18n::tr("rah_ir_method_stat")
            .arg(I18n::tr("rah_rcv_shared").arg(I18n::tr(kReceivers[rcvIdx].key)),
                 QString::number(a.volume, 'f', 0)));
    }

    // ── Schroeder 減衰曲線
    MiniSeries decay;
    decay.color = QColor(kAcc);
    if (measOk) {
        decay.pts = m_measDecay;
    } else if (!wantMeas) {
        const double T = rt60(a, 3);   // 1 kHz
        decay.pts = schroederCurve(r, T, a.volume,
                                   std::max(0.5, 1.6 * T), 400);
    }
    m_schroederPlot->setSeries({ decay });

    // ── T20/T30 乖離 (非線形減衰の検知)
    double t20 = 0, t30 = 0;
    if (measOk) {
        if (m_measIr.t20[3].ok) t20 = m_measIr.t20[3].v;
        if (m_measIr.t30[3].ok) t30 = m_measIr.t30[3].v;
    } else if (!wantMeas) {
        t20 = st[3].T20; t30 = st[3].T30;
    }
    if (t20 > 0 && t30 > 0) {
        const double dev = std::fabs(t20 - t30) / t30 * 100.0;
        m_irT2030Note->setText(I18n::tr(dev < 5.0 ? "rah_t2030_ok"
                                                 : "rah_t2030_warn")
                                   .arg(QString::number(dev, 'f', 1)));
    } else {
        m_irT2030Note->setText(I18n::tr("rah_t2030_na"));
    }

    // ── 実測 vs シミュレーション (@1 kHz)
    // 実測列: 実測IRの解析値 > ホールプリセットの公表実測値 の順で採用する。
    const HallView H = currentHallView(m_catOpera->isChecked(),
                                       m_hallBox->currentIndex(),
                                       m_operaBox->currentIndex());
    struct ValRow {
        const char *name;
        double meas; bool measOk;
        double sim;  bool simOk;
        double jnd; bool relative;   // relative=true → JND は %
        const char *unit;
        int dec;
    };
    const bool fromIr = m_measIr.loaded;
    ValRow rows[3] = {
        { "T30", fromIr ? m_measIr.t30[3].v : H.RT,
          fromIr ? m_measIr.t30[3].ok : H.RT > 0,
          st[3].T30, st[3].T30 > 0, 5.0, true, " s", 2 },
        { "EDT", fromIr ? m_measIr.edt[3].v : H.EDT,
          fromIr ? m_measIr.edt[3].ok : H.EDT > 0,
          st[3].EDT, st[3].EDT > 0, 5.0, true, " s", 2 },
        { "C80", fromIr ? m_measIr.c80[3].v : H.C80,
          fromIr ? m_measIr.c80[3].ok : true,
          sm[3].C80, true, 1.0, false, " dB", 1 },
    };
    for (int i = 0; i < 3; ++i) {
        const ValRow &v = rows[i];
        // 公表値が実測でなく推定のホール (OperaHall::rtMeasured=false) は * 印
        const QString measTxt = v.measOk
            ? QString::number(v.meas, 'f', v.dec) + v.unit
              + (!fromIr && !H.measured ? QStringLiteral(" *") : QString())
            : I18n::tr("rah_val_nomeas");
        const QString simTxt = v.simOk
            ? QString::number(v.sim, 'f', v.dec) + v.unit : dash;
        QString diffTxt = dash, jndTxt, verdict = dash;
        const char *color = kWarn;
        jndTxt = v.relative ? QString::number(v.jnd, 'f', 0) + "%"
                            : QString::number(v.jnd, 'f', 0) + " dB";
        if (v.measOk && v.simOk) {
            const double d = v.sim - v.meas;
            diffTxt = (d >= 0 ? QStringLiteral("+") : QString())
                    + QString::number(d, 'f', v.dec) + v.unit;
            const double lim = v.relative
                ? v.jnd / 100.0 * std::fabs(v.meas) : v.jnd;
            const bool ok = std::fabs(d) <= lim;
            verdict = I18n::tr(ok ? "rah_jnd_ok" : "ra_check");
            color = ok ? kOk : kWarn;
        }
        setRowCells(m_irValTable, i,
                    { QString::fromUtf8(v.name), measTxt, simTxt, diffTxt,
                      jndTxt });
        m_irValTable->setItem(i, 5, badgeItem(verdict, color));
    }
    m_irValNote->setText(I18n::tr(fromIr ? "rah_val_note_ir"
                                         : "rah_val_note_pub")
        + (!fromIr && !H.measured ? " " + I18n::tr("rah_val_est") : QString()));
}

// ── 空間印象ページ ──────────────────────────────────────────────────────────
// LF / LFC : 1次鏡像法のエコーグラム + ISO 3382-1 A.2.6 (幾何推定)
// G_late   : Barron 修正理論の 80 ms 以降エネルギー
// BQI      : ホールの公表実測値のみ (非公表なら未計算)
// IACC_late: 両耳IRが必要 → 未計算
void RoomAcousticsTab::refreshSpatialPage()
{
    const AcousticOpts &a = m_p->acoustic();
    const QString dash = QString::fromUtf8("—");
    const int rcvIdx = qBound(0, m_rcvBox->currentIndex(), 3);
    double src[3], rcv[3];
    sourcePos(src);
    receiverPos(rcvIdx, rcv);

    const LateralEnergy le = lateralEnergy(a, src, rcv);
    const double Tmid = (rt60(a, 2) + rt60(a, 3)) / 2.0;
    const SeatMetrics m = seatMetrics(dist3(src, rcv), Tmid, a.volume);
    const HallView H = currentHallView(m_catOpera->isChecked(),
                                       m_hallBox->currentIndex(),
                                       m_operaBox->currentIndex());
    const bool bqiPub = !H.bqiEstimated && H.BQI > 0;

    auto cell = [&](int row, const QString &value, const QString &range,
                    const char *meaning, const QString &verdict,
                    const char *color) {
        setRowCells(m_spatialTable, row,
                    { I18n::tr(row == 0 ? "rah_lf" : row == 1 ? "rah_lfc"
                             : row == 2 ? "rah_bqi_row"
                             : row == 3 ? "rah_iacc_l" : "rah_glate"),
                      value, range, I18n::tr(meaning) });
        if (auto *it = m_spatialTable->item(row, 1))
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_spatialTable->setItem(row, 4, badgeItem(verdict, color));
    };
    const bool lfOk = le.valid && le.LF >= 0.10 && le.LF <= 0.35;
    cell(0, le.valid ? QString::number(le.LF, 'f', 2) : dash,
         QString::fromUtf8("0.10–0.35"), "rah_mean_asw",
         le.valid ? I18n::tr(lfOk ? "rah_ok" : "ra_check")
                  : I18n::tr("rah_notcomputed"),
         le.valid ? (lfOk ? kOk : kWarn) : kWarn);
    cell(1, le.valid ? QString::number(le.LFC, 'f', 2) : dash, dash,
         "rah_mean_lfc",
         le.valid ? I18n::tr("rah_ok") : I18n::tr("rah_notcomputed"),
         le.valid ? kOk : kWarn);
    cell(2, bqiPub ? QString::number(H.BQI, 'f', 2) : dash,
         I18n::tr("rah_bqi_range"), "rah_mean_bqi",
         bqiPub ? I18n::tr(H.BQI >= 0.55 ? "ra_excellent" : "ra_fair")
                : I18n::tr("rah_notcomputed"),
         bqiPub ? (H.BQI >= 0.55 ? kOk : kWarn) : kWarn);
    cell(3, dash, QString::fromUtf8("≤0.28"), "rah_mean_lev",
         I18n::tr("rah_notcomputed"), kWarn);
    cell(4, QString::number(m.Glate, 'f', 1) + " dB",
         QString::fromUtf8("≥ 0 dB"), "rah_mean_late",
         I18n::tr(m.Glate >= 0 ? "rah_ok" : "ra_check"),
         m.Glate >= 0 ? kOk : kWarn);

    m_spatialNote->setText(I18n::tr("rah_spatial_method")
        .arg(I18n::tr("rah_rcv_shared").arg(I18n::tr(kReceivers[rcvIdx].key))
             + (bqiPub ? " · BQI: " + I18n::tr("rah_bqi_pub")
                       : " · " + I18n::tr("rah_bqi_none"))));
}

// ── 電気音響設計ページ ──────────────────────────────────────────────────────
// スピーカーは室寸法から自動配置し、ディレイは距離差から Δt = Δd/c で算出、
// STI は客席面グリッドで実計算、ハウリング余裕は PAG/NAG 標準式で算出する。
QVector<PaSpeaker> RoomAcousticsTab::speakerLayout() const
{
    const AcousticOpts &a = m_p->acoustic();
    const double L = a.roomL, W = a.roomW, H = a.roomH;
    QVector<PaSpeaker> sp;
    auto add = [&](const char *id, const char *kind,
                   double x, double y, double z, bool on) {
        PaSpeaker s;
        s.id = QString::fromUtf8(id);
        s.kindKey = QString::fromUtf8(kind);
        s.pos[0] = x; s.pos[1] = y; s.pos[2] = z;
        s.on = on;
        sp.push_back(s);
    };
    // プロセニアム両脇のメイン (L/R)、センタークラスタ (C)、
    // フロントフィル (F, 既定 OFF)、ディレイタワー (T, 奥行 25m 以上で ON)
    add("L", "rah_sp_line8", 0.04 * L, 0.22 * W, 0.55 * H, true);
    add("R", "rah_sp_line8", 0.04 * L, 0.78 * W, 0.55 * H, true);
    add("C", "rah_sp_point", 0.03 * L, 0.50 * W, 0.62 * H, true);
    add("F", "rah_sp_front", 0.08 * L, 0.50 * W, 0.12 * H, false);
    add("T", "rah_sp_tower", 0.60 * L, 0.50 * W, 0.35 * H, L >= 25.0);
    for (PaSpeaker &s : sp) {   // 設計受音点 = 最も近い解析受音点 P1..P4
        double best = 1e300;
        for (int i = 0; i < 4; ++i) {
            double p[3];
            receiverPos(i, p);
            const double d = dist3(s.pos, p);
            if (d < best) { best = d; s.designRcv = i; }
        }
    }
    return sp;
}

void RoomAcousticsTab::refreshReinforcePage()
{
    const QString dash = QString::fromUtf8("—");
    const QVector<PaSpeaker> sp = speakerLayout();

    // ── スピーカー表 (位置・エイミングは設計受音点への方向から算出)
    m_spTable->setRowCount(sp.size());
    for (int i = 0; i < sp.size(); ++i) {
        const PaSpeaker &s = sp[i];
        double p[3];
        receiverPos(s.designRcv, p);
        const double dx = p[0]-s.pos[0], dy = p[1]-s.pos[1], dz = p[2]-s.pos[2];
        const double az = std::atan2(dy, dx) * 180.0 / M_PI;   // +y 側が正
        const double el = std::atan2(dz, std::hypot(dx, dy)) * 180.0 / M_PI;
        m_spTable->setItem(i, 0, checkItem(s.on));
        m_spTable->setItem(i, 1, new QTableWidgetItem(s.id));
        m_spTable->setItem(i, 2, new QTableWidgetItem(I18n::tr(s.kindKey)));
        m_spTable->setItem(i, 3, numItem(QStringLiteral("%1, %2, %3")
            .arg(QString::number(s.pos[0], 'f', 1),
                 QString::number(s.pos[1], 'f', 1),
                 QString::number(s.pos[2], 'f', 1))));
        m_spTable->setItem(i, 4, numItem(QStringLiteral("%1° / %2°")
            .arg(QString::number(az, 'f', 0), QString::number(el, 'f', 0))));
        m_spTable->setItem(i, 5, numItem(
            QString::number(s.gainDb, 'f', 0) + " dB"));
    }

    // ── ディレイ (メイン L/R との距離差から Δt = Δd/c)
    const double haasMs = 10.0;   // 先行音効果のための上乗せ (慣用 10〜20 ms)
    QVector<int> delayRows;
    for (int i = 0; i < sp.size(); ++i)
        if (sp[i].on && sp[i].id != "L" && sp[i].id != "R")
            delayRows.push_back(i);
    m_delayTable->setRowCount(delayRows.size());
    for (int k = 0; k < delayRows.size(); ++k) {
        const PaSpeaker &s = sp[delayRows[k]];
        double p[3];
        receiverPos(s.designRcv, p);
        double dMain = 1e300;
        for (const PaSpeaker &m : sp)
            if (m.on && (m.id == "L" || m.id == "R"))
                dMain = std::min(dMain, dist3(m.pos, p));
        const double dSp = dist3(s.pos, p);
        const bool hasMain = dMain < 1e299;
        const double dt = hasMain
            ? alignmentDelayMs(dMain, dSp)
              + (m_haasCheck->isChecked() ? haasMs : 0.0) : 0.0;
        setRowCells(m_delayTable, k,
            { s.id, I18n::tr(kReceivers[s.designRcv].key),
              hasMain ? QString::number(dMain, 'f', 1) : dash,
              QString::number(dSp, 'f', 1),
              hasMain ? QString::number(dt, 'f', 1) : dash });
        for (int c = 2; c < 5; ++c)
            if (auto *it = m_delayTable->item(k, c))
                it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    }
    m_delayNote->setText(I18n::tr("rah_delay_method")
        .arg(QString::number(soundSpeed(20.0), 'f', 1),
             QString::number(m_haasCheck->isChecked() ? haasMs : 0.0, 'f', 0)));

    // ── STI マップ
    m_stiMap->setSpeakers(sp);
    if (m_stiMap->valid()) {
        m_stiBadge->setText(I18n::tr("rah_sti_avg_v")
            .arg(QString::number(m_stiMap->mean(), 'f', 2)));
        const bool uni = m_stiMap->stddev() < 0.05;
        m_stiUniBadge->setText(I18n::tr("rah_sti_sd_v")
            .arg(QString::number(m_stiMap->stddev(), 'f', 2),
                 I18n::tr(uni ? "ra_good" : "ra_check")));
    } else {
        m_stiBadge->setText(I18n::tr("rah_sti_avg_v").arg(dash));
        m_stiUniBadge->setText(I18n::tr("rah_notcomputed"));
    }

    // ── ハウリング余裕 (PAG/NAG)
    // 話者は音源位置、マイクは演台マイクの標準的な収音距離として話者の
    // 0.5 m 前方 (客席側) の高さ 1.2 m に置く。収音距離は室寸法に依存しない。
    double talker[3];
    sourcePos(talker);
    const double mic[3] = { talker[0] + 0.5, talker[1], 1.2 };
    m_micPos->setText(I18n::tr("rah_mic_auto")
        .arg(QString::number(mic[0], 'f', 1), QString::number(mic[1], 'f', 1),
             QString::number(mic[2], 'f', 1)));

    double far[3] = { 0, 0, 0 };
    double D0 = 0;
    for (int i = 0; i < 4; ++i) {            // 最遠聴取点 = 話者から最も遠い P
        double p[3];
        receiverPos(i, p);
        const double d = dist3(talker, p);
        if (d > D0) { D0 = d; far[0] = p[0]; far[1] = p[1]; far[2] = p[2]; }
    }
    double D2 = 1e300, Ds = 1e300;
    for (const PaSpeaker &s : sp) {
        if (!s.on) continue;
        D2 = std::min(D2, dist3(s.pos, far));   // 最遠聴取点を受け持つ SP
        Ds = std::min(Ds, dist3(s.pos, mic));   // 帰還は最も近い SP が支配
    }
    const double D1 = dist3(talker, mic);
    const int    NOM = 1;      // 開マイク数 (演台 1 本)
    const double EAD = 2.4;    // 等価音響距離 [m] (音声の設計既定値)
    const double FSM = 6.0;    // 安定余裕 [dB]
    const GainBeforeFeedback g = (D2 < 1e299 && Ds < 1e299)
        ? pagNag(D0, D1, D2, Ds, NOM, EAD, FSM) : GainBeforeFeedback();
    static const char *kGbfRow[8] = { "rah_gbf_d0", "rah_gbf_d1", "rah_gbf_d2",
                                      "rah_gbf_ds", "rah_gbf_ead",
                                      "rah_gbf_nag", "rah_gbf_pag",
                                      "rah_gbf_margin" };
    const double vals[8] = { g.D0, g.D1, g.D2, g.Ds, g.EAD,
                             g.NAG, g.PAG, g.margin };
    for (int i = 0; i < 8; ++i) {
        m_gbfTable->setItem(i, 0, new QTableWidgetItem(I18n::tr(kGbfRow[i])));
        m_gbfTable->setItem(i, 1, numItem(g.valid
            ? QString::number(vals[i], 'f', i < 5 ? 2 : 1)
              + QString::fromUtf8(i < 5 ? " m" : " dB")
            : dash));
    }
    if (g.valid) {
        m_gbfBadge->setText(I18n::tr("rah_gbf_value")
                                .arg(QString::number(g.margin, 'f', 1)));
        m_gbfBadge->setStyleSheet(QStringLiteral("color:%1; font-weight:600;")
            .arg(QLatin1String(g.margin >= 6.0 ? kOk : kWarn)));
    } else {
        m_gbfBadge->setText(I18n::tr("rah_gbf_na"));
    }
    m_gbfNote->setText(I18n::tr("rah_gbf_method")
        .arg(QString::number(NOM), QString::number(FSM, 'f', 0),
             QString::number(EAD, 'f', 1)));
}

// ── 実測 IR (WAV) の解析 ────────────────────────────────────────────────────
// 実測RIR分析タブと同じ OperaAcousticSettings を使って RirAnalyzer を回す。
// ボタン起動の単発処理 (自動実行はしない — GUI スレッドを長く占有しない)。
// ESS 設定 widgets → model (実行はボタン起動のまま — 自動で走らせない)
void RoomAcousticsTab::applySweepSettings()
{
    if (m_updating || !m_essCheck) return;
    OperaAcousticSettings &s = m_p->operaAcoustic();
    const OperaAcousticSettings d;
    auto num = [](QLineEdit *e, double fallback) {
        bool ok = false;
        const double v = e->text().trimmed().toDouble(&ok);
        return (ok && v > 0.0) ? v : fallback;
    };
    const bool was = s.sweepDeconvolve;
    s.sweepDeconvolve = m_essCheck->isChecked();
    s.sweepHarmonics  = m_harmCheck->isChecked();
    s.sweepStartHz    = num(m_sweepF1, d.sweepStartHz);
    s.sweepEndHz      = num(m_sweepF2, d.sweepEndHz);
    s.sweepSec        = num(m_sweepT, d.sweepSec);
    m_p->touch();
    // 設定が変われば前回の逆畳み込み結果は無効 (実行結果でないものを残さない)
    if (was != s.sweepDeconvolve || !s.sweepDeconvolve) m_sweepResult.clear();
    m_sweepF1->setEnabled(s.sweepDeconvolve);
    m_sweepF2->setEnabled(s.sweepDeconvolve);
    m_sweepT->setEnabled(s.sweepDeconvolve);
    m_harmCheck->setEnabled(s.sweepDeconvolve);
    refreshIrPage();
}

void RoomAcousticsTab::runMeasuredIr()
{
    m_measIr = MeasuredIrBands();
    m_measDecay.clear();
    m_sweepResult.clear();
    const OperaAcousticSettings &s = m_p->operaAcoustic();
    if (s.rirPath.trimmed().isEmpty()) {
        m_measIr.status = I18n::tr("rah_ir_status_none");
        refreshIrPage();
        return;
    }
    std::vector<double> samples;
    double fs = 0.0;
    acoustics::SweepDeconvolutionResult sweep;
    QString sweepErr;
    const acoustics::AcousticResult<acoustics::RirAnalysisResult> res =
        QtAcousticAdapter::analyzeFile(s, &samples, &fs, &sweep, &sweepErr);
    if (!res.success()) {
        m_measIr.status = I18n::tr("rah_ir_status_err")
            .arg(QString::fromStdString(res.message()));
        refreshIrPage();
        return;
    }
    const acoustics::RirAnalysisResult &r = res.value();
    // bandSet=Compat6 のとき bands は 125/250/500/1k/2k/4k の順
    const int n = std::min(6, int(r.bands.size()));
    auto put = [](MeasuredValue &dst, const acoustics::MetricValue &src,
                  double scale) {
        dst.ok = src.valid;
        dst.v = src.value * scale;
    };
    for (int b = 0; b < n; ++b) {
        const acoustics::AcousticMetricsSet &m = r.bands[std::size_t(b)].metrics;
        put(m_measIr.edt[b], m.edt, 1.0);
        put(m_measIr.t20[b], m.t20, 1.0);
        put(m_measIr.t30[b], m.t30, 1.0);
        put(m_measIr.c80[b], m.c80, 1.0);
        put(m_measIr.d50[b], m.d50, 1.0);
        put(m_measIr.ts[b],  m.ts, 1000.0);   // [s] → [ms]
        const acoustics::BandMetricsResult &bm = r.bands[std::size_t(b)];
        m_measIr.inr[b].ok = bm.noiseOk;
        m_measIr.inr[b].v  = bm.inrDb;
    }
    m_measIr.loaded = n > 0;
    m_measIr.status = I18n::tr("rah_ir_status_ok")
        .arg(QFileInfo(s.rirPath).fileName());

    // 逆畳み込みを行ったなら、その事実と帯域制限・歪みを必ず出す
    // (掃引録音を IR として扱ったのか、逆畳み込みしたのかが分からないと
    //  指標の意味が変わる)
    if (s.sweepDeconvolve && sweep.valid) {
        QStringList parts;
        parts << I18n::tr("rah_sweep_done")
                     .arg(QString::number(s.sweepStartHz, 'g', 4),
                          QString::number(s.sweepEndHz, 'g', 4),
                          QString::number(s.sweepSec, 'g', 4));
        if (s.sweepHarmonics) {
            if (sweep.thdValid) {
                QStringList lv;
                for (const acoustics::HarmonicComponent &h : sweep.harmonics) {
                    if (!h.separable) continue;
                    lv << QStringLiteral("%1次 %2 dBc")
                              .arg(h.order)
                              .arg(QString::number(h.levelDbc, 'f', 1));
                }
                parts << I18n::tr("rah_sweep_thd")
                             .arg(QString::number(sweep.thdPercent, 'f', 2),
                                  lv.join(QStringLiteral(" / ")));
            } else {
                parts << I18n::tr("rah_sweep_nothd");
            }
        }
        m_sweepResult = parts.join(QStringLiteral("\n"));
    }

    // 広帯域 Schroeder 減衰カーブ (プロット用, 秒スケール)
    const acoustics::SchroederResult decay =
        QtAcousticAdapter::decayCurve(samples, fs, s);
    if (decay.valid && !decay.decayDb.empty() && fs > 0) {
        const int nd = int(decay.decayDb.size());
        const int stride = std::max(1, nd / 1200);
        for (int i = 0; i < nd; i += stride)
            m_measDecay.push_back(QPointF(i / fs, decay.decayDb[std::size_t(i)]));
    }
    m_irSrcBox->setCurrentIndex(1);   // 実測を表示 (currentIndexChanged で再描画)
    refreshIrPage();
}

// A=αS@1k 派生列のみ再表示 (cellChanged の再入は m_updating で防ぐ)
void RoomAcousticsTab::refreshBudgetDerived()
{
    const AcousticOpts &a = m_p->acoustic();
    m_updating = true;
    for (int r = 0; r < m_budget->rowCount() && r < a.absorption.size(); ++r) {
        const AbsorptionRow &row = a.absorption[r];
        if (row.role == AbsorptionRow::Air) continue;   // airA は編集セル
        const double A1k = row.alpha[3] * row.area
            * (row.role == AbsorptionRow::Audience
                   ? occupancyFactor(a.occupancy) : 1.0);
        if (auto *it = m_budget->item(r, 7))
            it->setText(QString::number(A1k, 'f', 0));
    }
    m_updating = false;
    // 可変音響の ΔT は吸音バジェットから計算するので、編集の度に追随させる
    refreshVariableAcoustics();
}

void RoomAcousticsTab::applyBudgetTable()
{
    AcousticOpts &a = m_p->acoustic();
    for (int r = 0; r < m_budget->rowCount() && r < a.absorption.size(); ++r) {
        AbsorptionRow &row = a.absorption[r];
        if (auto *en = m_budget->item(r, 0))
            row.enabled = en->checkState() == Qt::Checked;
        if (auto *nm = m_budget->item(r, 1))
            row.name = nm->text();
        auto cell = [this, r](int c) {
            auto *it = m_budget->item(r, c);
            return it ? it->text() : QString();
        };
        if (row.role == AbsorptionRow::Air) {
            row.airA = cell(7).toDouble();
        } else {
            row.area = cell(2).toDouble();
            row.alpha[0] = cell(3).toDouble();
            row.alpha[2] = cell(4).toDouble();
            row.alpha[3] = cell(5).toDouble();
            row.alpha[5] = cell(6).toDouble();
            // 未表示帯域 (250Hz, 2kHz) は隣接帯域の平均で補間
            row.alpha[1] = (row.alpha[0] + row.alpha[2]) / 2.0;
            row.alpha[4] = (row.alpha[3] + row.alpha[5]) / 2.0;
        }
    }
}

// ── 派生値の再計算 ──────────────────────────────────────────────────────────
void RoomAcousticsTab::recomputeAll()
{
    const AcousticOpts &a = m_p->acoustic();

    // カバレッジ
    m_map->recompute();
    static const char *metricName[4] = { "G", "C80", "STI", "RT60" };
    const double sd = m_map->stddev();
    const bool uniform = (m_metricBox->currentIndex() == 2)
        ? sd < 0.08 : sd < 3.0;
    m_covStats->setText(QStringLiteral(
        "<b>%1</b><br>%2: %3<br>σ: ±%4<br>%5: %6<br><br>○ = %7 (4)")
        .arg(QString::fromUtf8(metricName[m_metricBox->currentIndex()]),
             I18n::tr("ra_mean"), QString::number(m_map->mean(), 'f', 2),
             QString::number(sd, 'f', 2),
             I18n::tr("ra_uniformity"),
             uniform ? I18n::tr("ra_good") : I18n::tr("ra_check"),
             I18n::tr("ra_receiver")));

    // 席別表
    double src[3];
    sourcePos(src);
    const int band = qMin(5, m_bandBox->currentIndex());
    const double T = rt60(a, band);
    for (int i = 0; i < 4; ++i) {
        double rcv[3];
        receiverPos(i, rcv);
        const double dx = rcv[0]-src[0], dy = rcv[1]-src[1], dz = rcv[2]-src[2];
        const double r = std::sqrt(dx*dx + dy*dy + dz*dz);
        const SeatMetrics m = seatMetrics(r, T, a.volume);
        m_seatTable->setItem(i, 0, new QTableWidgetItem(
            I18n::tr(kReceivers[i].key)));
        m_seatTable->setItem(i, 1, new QTableWidgetItem(QString::number(m.G, 'f', 1)));
        m_seatTable->setItem(i, 2, new QTableWidgetItem(QString::number(m.C80, 'f', 1)));
        m_seatTable->setItem(i, 3, new QTableWidgetItem(QString::number(m.D50, 'f', 2)));
        m_seatTable->setItem(i, 4, new QTableWidgetItem(QString::number(m.STI, 'f', 2)));
        m_seatTable->setItem(i, 5, new QTableWidgetItem(QString::number(m.RT, 'f', 2)));
        const QString verdict = m.STI >= 0.60 ? I18n::tr("ra_excellent")
                              : m.STI >= 0.45 ? I18n::tr("ra_good")
                                              : I18n::tr("ra_fair");
        m_seatTable->setItem(i, 6, new QTableWidgetItem(verdict));
    }

    // エコーグラム
    double rcv[3];
    receiverPos(m_rcvBox->currentIndex(), rcv);
    const QVector<Reflection> refl = echogram(a, src, rcv);
    MiniSeries direct, earlyS, lateS;
    direct.color = QColor("#DC2626");
    earlyS.color = QColor("#2563EB");
    lateS.color = QColor("#9CA3AF");
    direct.label = I18n::tr("ra_direct");
    earlyS.label = I18n::tr("ra_early");
    lateS.label = I18n::tr("ra_late");
    for (const Reflection &r : refl) {
        if (r.surface.isEmpty()) direct.pts.push_back({ r.timeMs, 0.0 });
        else if (r.early) earlyS.pts.push_back({ r.timeMs, r.levelDb });
        else lateS.pts.push_back({ r.timeMs, r.levelDb });
    }
    m_echoPlot->setYRange(-30, 2);
    m_echoPlot->setSeries({ lateS, earlyS, direct });
    m_itdgLabel->setText(QStringLiteral("ITDG = %1 ms  (%2)")
        .arg(QString::number(itdgMs(refl), 'f', 1),
             itdgMs(refl) < 25 ? I18n::tr("ra_itdg_good")
                               : I18n::tr("ra_itdg_far")));

    m_reflTable->setRowCount(refl.size());
    for (int i = 0; i < refl.size(); ++i) {
        const Reflection &r = refl[i];
        m_reflTable->setItem(i, 0, new QTableWidgetItem(
            r.surface.isEmpty() ? I18n::tr("ra_direct")
                                : QStringLiteral("R%1").arg(i)));
        m_reflTable->setItem(i, 1, new QTableWidgetItem(
            QString::number(r.timeMs, 'f', 1)));
        m_reflTable->setItem(i, 2, new QTableWidgetItem(
            QString::number(r.levelDb, 'f', 1)));
        m_reflTable->setItem(i, 3, new QTableWidgetItem(
            r.surface.isEmpty() ? QStringLiteral("—") : r.surface));
        QString verdict = QStringLiteral("—");
        if (!r.surface.isEmpty()) {
            if (r.timeMs > 50 && r.levelDb > -10)
                verdict = I18n::tr("ra_echo_risk");
            else if (r.timeMs <= 50)
                verdict = I18n::tr("ra_beneficial");
        }
        m_reflTable->setItem(i, 4, new QTableWidgetItem(verdict));
    }

    // RT60 帯域プロット
    MiniSeries rt;
    rt.color = QColor("#2E8B57");
    rt.markers = true;
    for (int b = 0; b < 6; ++b)
        rt.pts.push_back({ std::log10(kBandHz[b]), rt60(a, b) });
    m_rtPlot->setYRange(0, 2.6);
    m_rtPlot->setSeries({ rt });
    const double tMid = (rt60(a, 2) + rt60(a, 3)) / 2.0;
    m_rtBadge->setText(QStringLiteral("RT60(mid) = %1 s   (A@1k = %2 Sabin)")
        .arg(QString::number(tMid, 'f', 2))
        .arg(QString::number(totalAbsorption(a, 3), 'f', 0)));

    // NC
    const int nc = ncRating(a.noiseLevels);
    MiniSeries meas, ref;
    meas.color = QColor("#2E8B57");
    meas.markers = true;
    meas.label = I18n::tr("ra_measured");
    const int refNc = qBound(15, ((nc + 4) / 5) * 5, 70);
    ref.color = QColor("#DC2626");
    ref.dashed = true;
    ref.label = QStringLiteral("NC-%1").arg(refNc);
    const QVector<double> curve = ncCurve(refNc);
    static const double octHz[7] = { 63, 125, 250, 500, 1000, 2000, 4000 };
    for (int b = 0; b < 7; ++b) {
        meas.pts.push_back({ std::log10(octHz[b]), a.noiseLevels[b] });
        if (b < curve.size())
            ref.pts.push_back({ std::log10(octHz[b]), curve[b] });
    }
    m_ncPlot->setSeries({ ref, meas });
    m_ncBadge->setText(QStringLiteral("NC-%1   (%2)")
        .arg(nc)
        .arg(nc <= 25 ? I18n::tr("ra_nc_hall_ok") : I18n::tr("ra_nc_high")));

    // 障害検出
    const QVector<Defect> defects = detectDefects(a, src, rcv);
    m_defects->setRowCount(defects.size());
    static const char *sev[3] = { "低", "中", "高" };
    for (int i = 0; i < defects.size(); ++i) {
        m_defects->setItem(i, 0, new QTableWidgetItem(defects[i].name));
        m_defects->setItem(i, 1, new QTableWidgetItem(defects[i].place));
        m_defects->setItem(i, 2, new QTableWidgetItem(defects[i].cause));
        m_defects->setItem(i, 3, new QTableWidgetItem(
            QString::fromUtf8(sev[qBound(0, defects[i].severity, 2)])));
    }
    QString rec;
    bool flutter = false, echo = false;
    for (const Defect &d : defects) {
        if (d.name.contains(QString::fromUtf8("フラッター"))) flutter = true;
        else echo = true;
    }
    if (flutter) rec += "• " + I18n::tr("ra_rec_flutter") + "<br>";
    if (echo)    rec += "• " + I18n::tr("ra_rec_echo") + "<br>";
    if (rec.isEmpty()) rec = I18n::tr("ra_rec_none");
    rec += "<br><i>" + I18n::tr("ra_defect_note") + "</i>";
    m_recommend->setText(rec);

    // IR解析 / 空間印象 / 電気音響 (いずれもモデルからの実計算)
    refreshIrPage();
    refreshSpatialPage();
    refreshReinforcePage();
    refreshVariableAcoustics();
}

// ── レポート出力 ────────────────────────────────────────────────────────────
void RoomAcousticsTab::exportReport()
{
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("ra_export_report"), "room_acoustics_report.md",
        "Markdown (*.md);;Text (*.txt)");
    if (path.isEmpty()) return;

    const AcousticOpts &a = m_p->acoustic();
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return;
    QTextStream out(&f);
    out.setEncoding(QStringConverter::Utf8);

    out << "# " << I18n::tr("ra_report_title") << "\n\n";
    out << "## " << I18n::tr("ra_reverb_section") << "\n";
    out << QStringLiteral("- V = %1 m³, S = %2 m², %3\n")
        .arg(a.volume).arg(a.surface)
        .arg(vaFormulaName(qBound(0, a.rtFormula, 2)));
    out << "\n| f [Hz] | A [Sabin] | RT60 [s] |\n|---|---|---|\n";
    for (int b = 0; b < 6; ++b)
        out << QStringLiteral("| %1 | %2 | %3 |\n")
            .arg(kBandHz[b])
            .arg(totalAbsorption(a, b), 0, 'f', 0)
            .arg(rt60(a, b), 0, 'f', 2);

    double src[3], rcv[3];
    sourcePos(src);
    out << "\n## " << I18n::tr("ra_seat_section") << "\n";
    out << "| " << I18n::tr("ra_receiver")
        << " | G | C80 | D50 | STI | RT60 |\n|---|---|---|---|---|---|\n";
    const double T = rt60(a, 3);
    for (int i = 0; i < 4; ++i) {
        receiverPos(i, rcv);
        const double dx = rcv[0]-src[0], dy = rcv[1]-src[1], dz = rcv[2]-src[2];
        const SeatMetrics m = seatMetrics(std::sqrt(dx*dx+dy*dy+dz*dz), T, a.volume);
        out << QStringLiteral("| %1 | %2 | %3 | %4 | %5 | %6 |\n")
            .arg(I18n::tr(kReceivers[i].key))
            .arg(m.G, 0, 'f', 1).arg(m.C80, 0, 'f', 1)
            .arg(m.D50, 0, 'f', 2).arg(m.STI, 0, 'f', 2)
            .arg(m.RT, 0, 'f', 2);
    }

    out << "\n## NC\n- " << QStringLiteral("NC-%1\n").arg(ncRating(a.noiseLevels));

    receiverPos(m_rcvBox->currentIndex(), rcv);
    const QVector<Defect> defects = detectDefects(a, src, rcv);
    out << "\n## " << I18n::tr("ra_defect_section") << "\n";
    if (defects.isEmpty()) out << "- " << I18n::tr("ra_rec_none") << "\n";
    for (const Defect &d : defects)
        out << QStringLiteral("- %1 (%2): %3\n")
            .arg(d.name, d.place, d.cause);
    out << "\n> " << I18n::tr("ra_model_hint") << "\n";
}
