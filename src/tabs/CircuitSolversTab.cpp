// CircuitSolversTab.cpp
#include "CircuitSolversTab.h"
#include "../kernel/ScratchDir.h"
#include "TabHelpers.h"
#include "../core/LoadPlacement.h"
#include "../core/Project.h"
#include "../widgets/MiniPlot.h"
#include "../widgets/SectionBox.h"
#include "../em/LumpedRlc.h"
#include "../io/CircuitIO.h"
#include "../io/Touchstone.h"
#include "../kernel/Runner.h"
#include <QProcess>
#include <QPlainTextEdit>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QStandardPaths>
#include <QRegularExpression>
#include "../I18n.h"
#include "../Theme.h"

#include <QCheckBox>
#include <algorithm>
#include <array>

#include <QCollator>
#include <QComboBox>
#include <QFileDialog>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QDateTime>
#include <QLabel>
#include <QLocale>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QSaveFile>
#include <QListWidget>
#include <QFileInfo>
#include <QMap>
#include <QStackedWidget>
#include <QTabWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>

using namespace ofd;

// ── タブ専用語彙 (file-local 登録, 接頭辞 cir_) ─────────────────────────────
namespace {
const bool s_i18n = [] {
    using ofd::I18n;
    I18n::reg("cir_title", "回路系電磁解析 (PEEC / FEM)",
              "Circuit-oriented EM (PEEC / FEM)");
    I18n::reg("cir_hint",
              "FDTD (主ソルバ) を補完する回路抽出用ソルバ。PCB・パッケージ・バスバー等から"
              "寄生RLGC・Sパラメータを抽出し、SPICE/FDTDポートへ受け渡します。",
              "Companion solvers for circuit extraction alongside FDTD (the primary "
              "solver). Extract parasitic RLGC and S-parameters from PCBs, packages "
              "and bus bars, then hand them to SPICE / FDTD ports.");
    I18n::reg("cir_solver", "ソルバ", "Solver");
    I18n::reg("cir_solver_peec", "PEEC (部分要素等価回路)",
              "PEEC (partial element equivalent circuit)");
    I18n::reg("cir_solver_femq", "FEM 準静的 (RLGC抽出)",
              "FEM quasi-static (RLGC extraction)");
    I18n::reg("cir_solver_femw", "FEM 波動 (Sパラメータ)",
              "FEM full-wave (S-parameters)");
    I18n::reg("cir_desc_peec",
              "導体を部分インダクタンス/容量の等価回路に分解。ノイズ経路・バスバー・"
              "グラウンド系に最適。SPICEと直接結合。",
              "Decomposes conductors into a partial-inductance/capacitance equivalent "
              "circuit. Ideal for noise paths, bus bars and ground systems; couples "
              "directly to SPICE.");
    I18n::reg("cir_desc_femq",
              "準静的FEMでR/L/G/C行列を抽出。伝送線路・ケーブル断面・IC パッケージ向け "
              "(λ≫寸法)。",
              "Quasi-static FEM extracting the R/L/G/C matrices. For transmission "
              "lines, cable cross-sections and IC packages (λ ≫ dimensions).");
    I18n::reg("cir_desc_femw",
              "フル波FEM。共振・高周波コネクタ・ビア遷移のSパラメータ抽出 (HFSS相当)。"
              "高Q構造はFDTDより高速。",
              "Full-wave FEM extracting S-parameters of resonators, RF connectors and "
              "via transitions (HFSS-class). Faster than FDTD on high-Q structures.");
    I18n::reg("cir_split", "FDTDとの役割分担", "Division of roles with FDTD");
    I18n::reg("cir_split_fdtd", "FDTD=広帯域・放射・大規模",
              "FDTD = wideband, radiation, large scale");
    I18n::reg("cir_split_circuit", "PEEC/FEM=回路抽出・高Q・準静的",
              "PEEC/FEM = circuit extraction, high-Q, quasi-static");

    // サブタブ
    I18n::reg("cir_tab_model", "モデル/ポート", "Model / ports");
    I18n::reg("cir_tab_extract", "抽出設定", "Extraction");
    I18n::reg("cir_tab_spice", "SPICE連成", "SPICE co-sim");
    I18n::reg("cir_tab_results", "結果", "Results");

    // モデル/ポート
    I18n::reg("cir_structure", "解析対象", "Structure");
    I18n::reg("cir_import", "取込", "Import");
    I18n::reg("cir_import_board", "基板 (KiCad / Gerber)", "Board (KiCad / Gerber)");
    I18n::reg("cir_import_cad", "3D CAD (STEP)", "3D CAD (STEP)");
    I18n::reg("cir_import_geom", "本体ジオメトリ共有", "Share the main geometry");
    I18n::reg("cir_browse", "📁 参照…", "📁 Browse…");
    I18n::reg("cir_import_cad_at",
              "STEP などの CAD は「ジオメトリ」タブの「CAD / メッシュ取込」から"
              "読み込めます。PEEC / FEM へ渡せるのは直方体だけです。",
              "STEP and other CAD files are loaded from the CAD / mesh import on the "
              "Geometry tab. Only boxes can be passed to PEEC / FEM.");
    I18n::reg("cir_import_geom_at",
              "「ジオメトリ」タブの形状がそのまま解析対象になります。ここで行う"
              "ことはありません。",
              "The shapes on the Geometry tab are analysed as they are; there is "
              "nothing to do here.");
    I18n::reg("cir_board_ph",
              ".kicad_pcb を 1 つ、または Gerber とドリルをまとめて選ぶ",
              "One .kicad_pcb, or the Gerber and drill files together");
    I18n::reg("cir_board_filter",
              "基板 (*.kicad_pcb *.gbr *.ger *.gtl *.gbl *.g? *.gp? *.gko *.gm1 "
              "*.gml *.drl *.xln *.exc *.txt);;すべて (*)",
              "Board (*.kicad_pcb *.gbr *.ger *.gtl *.gbl *.g? *.gp? *.gko *.gm1 "
              "*.gml *.drl *.xln *.exc *.txt);;All (*)");
    I18n::reg("cir_board_thick", "基板の厚さ [mm]", "Board thickness [mm]");
    I18n::reg("cir_board_copper", "銅の厚さ [µm]", "Copper thickness [um]");
    I18n::reg("cir_board_epsr", "比誘電率", "Permittivity");
    I18n::reg("cir_board_tand", "tanδ", "tan(delta)");
    I18n::reg("cir_board_ok",
              "%1: 導体 %2 層、厚さ %3 mm、導体の図形 %4 個、ビア・スルーホール %5 個。",
              "%1: %2 copper layers, %3 mm thick, %4 copper shapes, %5 vias / holes.");
    I18n::reg("cir_board_size", " 外形 %1 × %2 mm。", " Outline %1 x %2 mm.");
    I18n::reg("cir_board_fail", "%1 を読めませんでした: %2", "Could not read %1: %2");
    I18n::reg("cir_board_mix",
              ".kicad_pcb は 1 つだけ選んでください",
              "Select a single .kicad_pcb");
    I18n::reg("cir_board_nonet", "(ネット名なし)", "(no net name)");
    I18n::reg("cir_board_diel", "誘電体 (基板) も作る", "Create the dielectric too");
    I18n::reg("cir_board_vias", "ビアをつなぐ", "Connect the vias");
    I18n::reg("cir_board_flat", "導体を厚さ 0 の面にする", "Copper as zero-thickness sheets");
    I18n::reg("cir_board_flat_tip",
              "銅の厚さまでメッシュを刻まずに済みます",
              "Saves the mesh from resolving the copper thickness");
    I18n::reg("cir_board_step", "斜めの刻み [mm]", "Step for slants [mm]");
    I18n::reg("cir_board_add", "選んだネットを形状に追加", "Add the checked nets as shapes");
    I18n::reg("cir_board_added",
              "形状を追加しました: 導体 %1 個、ビア %2 個、誘電体 %3 個。斜め・曲線の"
              "図形 %4 個は %5 mm の階段にしています。",
              "Shapes added: %1 copper, %2 via and %3 dielectric boxes. %4 slanted or "
              "curved shapes are stairs of %5 mm.");
    I18n::reg("cir_board_loss",
              " 基板の損失は %1 GHz で tanδ に合う導電率にしました (ほかの周波数では"
              "ずれます)。",
              " Board loss is a conductivity matching tan(delta) at %1 GHz (it is off "
              "at other frequencies).");
    I18n::reg("cir_board_none", "形状を作れませんでした: %1", "No shapes were made: %1");
    I18n::reg("cir_board_nocheck", "ネットを 1 つ以上選んでください",
              "Check at least one net");
    I18n::reg("cir_board_note",
              "導体は PEC、ビアは中まで詰まった角柱として置きます。部品・レジスト・"
              "シルクは読みません。ODB++ には対応していません。追加した形状は FDTD "
              "向けです — PEEC / FEM は直方体を 1 個ずつ別の導体として扱うので、"
              "分割された配線は 1 本につながりません。PEEC で解くときは上の"
              "「基板から直接 PEEC で抽出」を使ってください (KiCad の基板のみ)。",
              "Copper becomes PEC and vias become solid square posts. Components, "
              "solder mask and silkscreen are not read. ODB++ is not supported. The "
              "shapes are meant for FDTD: PEEC / FEM treat every box as a separate "
              "conductor, so a divided trace is not joined into one. For PEEC use the "
              "direct extraction above (KiCad boards only).");
    I18n::reg("cir_bp_title", "基板から直接 PEEC で抽出", "Extract directly from the board with PEEC");
    I18n::reg("cir_bp_hint",
              "パッドの間にポートを置くと、配線・ビア・ベタ面をつながった導体の網に"
              "して OpenPEEC で解きます。解くのは表の端子が乗っているネットだけで、"
              "ほかの銅は無いものとします。往復の回路にするには、先の端子どうしを"
              "短絡 (抵抗 0) でつないでください。分割幅・周波数・Cp・表皮効果は"
              "「抽出設定」の値を使います。分割が 1,000 を超えると 1 周波数に数秒〜"
              "数十秒かかります。",
              "Place a port between two pads: traces, vias and planes become one "
              "connected conductor network solved by OpenPEEC. Only the nets that carry "
              "a terminal in the table are solved; other copper is ignored. To close a "
              "loop, short the far terminals (resistor 0). Cell width, frequencies, Cp "
              "and skin effect come from the extraction settings. Above 1,000 cells one "
              "frequency takes seconds to tens of seconds.");
    I18n::reg("cir_bp_kind", "種類", "Kind");
    I18n::reg("cir_bp_port", "ポート", "Port");
    I18n::reg("cir_bp_res", "抵抗・短絡", "Resistor / short");
    I18n::reg("cir_bp_a", "端子 A", "Terminal A");
    I18n::reg("cir_bp_b", "端子 B", "Terminal B");
    I18n::reg("cir_bp_ohm", "Z0 / 抵抗 [Ω]", "Z0 / R [ohm]");
    I18n::reg("cir_bp_add", "行を追加", "Add a row");
    I18n::reg("cir_bp_del", "行を削除", "Remove the row");
    I18n::reg("cir_bp_run", "基板を PEEC で抽出", "Extract the board");
    I18n::reg("cir_bp_none", "抽出できません: %1", "Cannot extract: %1");
    I18n::reg("cir_board_gone",
              "%1\nプロジェクトに記録された基板です。端子の表は残してあるので、ファイルを"
              "元の場所へ戻して開き直すか、「参照」で選び直してください。",
              "%1\nThis board is recorded in the project. Its terminals are kept: put the "
              "file back and reopen the project, or pick the board again.");
    I18n::reg("cir_bp_missing", "この基板に無い端子が記録されています: %1",
              "Terminals recorded in the project are not on this board: %1");
    I18n::reg("cir_peec_spice", "SPICE 等価回路も作る (準静的・直流抵抗のみ)",
              "Also write a SPICE equivalent circuit (quasi-static, DC resistance)");
    I18n::reg("cir_ex_plot_r", "抵抗 R [Ω]", "Resistance R [ohm]");
    I18n::reg("cir_ex_plot_l", "インダクタンス X/ω [nH]", "Inductance X/ω [nH]");
    I18n::reg("cir_ex_snp", "S パラメータを保存…", "Save S-parameters...");
    I18n::reg("cir_ex_cir", "SPICE 等価回路を保存…", "Save the SPICE circuit...");
    I18n::reg("cir_ex_saved", "保存しました: %1", "Saved: %1");
    I18n::reg("cir_ex_nosave", "保存できませんでした: %1", "Could not save: %1");
    I18n::reg("cir_ex_busy", "抽出の実行中です", "An extraction is running");
    I18n::reg("cir_ex_stop", "中止", "Stop");
    I18n::reg("cir_ex_stopped", "中止しました", "Stopped");
    I18n::reg("cir_ex_nostart", "カーネルを起動できませんでした: %1",
              "The kernel could not be started: %1");
    I18n::reg("cir_ports", "ポート定義", "Ports");
    I18n::reg("cir_col_name", "名前", "Name");
    I18n::reg("cir_col_kind", "種類", "Type");
    I18n::reg("cir_col_net", "接続ネット", "Net");
    I18n::reg("cir_col_ref", "基準", "Reference");
    // 抽出ソルバ用の端子座標 (PEEC はポートを節点 2 点で与える)
    I18n::reg("cir_col_p1", "端子A x,y,z [m]", "Terminal A x,y,z [m]");
    I18n::reg("cir_col_p2", "端子B x,y,z [m]", "Terminal B x,y,z [m]");
    I18n::reg("cir_col_z0", "Z0 [Ω]", "Z0 [ohm]");
    I18n::reg("cir_kind_lumped", "集中ポート", "Lumped port");
    I18n::reg("cir_kind_probe", "内部観測", "Internal probe");
    I18n::reg("cir_port_add", "＋ ポートを追加", "+ Add a port");
    I18n::reg("cir_port_del", "− 選択行を削除", "− Delete selected row");
    I18n::reg("cir_port_hint",
              "ポートは編集でき、プロジェクト (.ofdx) に保存されます。"
              "チェックを外した行は無効なポートとして保存され、抽出には"
              "渡されません。有効な行は上の「抽出実行」で OpenPEEC の port / "
              "OpenFEM の端子として書き出されます。",
              "Ports are editable and saved with the project (.ofdx); unchecked "
              "rows are stored as disabled and are not passed to the extraction. "
              "Enabled rows are written as OpenPEEC ports / OpenFEM terminals by "
              "Run extraction above.");

    // SPICE ネットリストの取込
    I18n::reg("cir_net_section", "回路図ネットリストの取込 / Netlist import",
              "Netlist import");
    I18n::reg("cir_net_hint",
              "外部の回路図エディタ (KiCad / LTspice / ngspice など) が出した "
              "SPICE ネットリスト (.cir / .sp) を読み、R / L / C を「.ofd の "
              "load 行」としてプロジェクトへ追加します。load は本家 OpenFDTD の"
              "入力キーなので、追加した素子はカーネルまで届きます。",
              "Reads a SPICE netlist (.cir / .sp) exported by an external "
              "schematic editor (KiCad, LTspice, ngspice …) and adds its R / L / C "
              "elements to the project as .ofd `load` lines. `load` is an "
              "OpenFDTD input key, so the imported elements reach the kernel.");
    I18n::reg("cir_net_col_name", "素子", "Element");
    I18n::reg("cir_net_col_kind", "種別", "Type");
    I18n::reg("cir_net_col_nodes", "ノード", "Nodes");
    I18n::reg("cir_net_col_value", "値", "Value");
    I18n::reg("cir_net_col_dir", "方向", "Axis");
    I18n::reg("cir_net_add", "✚ 選択行を load 行として追加",
              "✚ Add the checked rows as load lines");
    I18n::reg("cir_net_none",
              "▸ ネットリストが未指定です。「📁 参照…」で .cir / .sp を選ぶと"
              "素子の一覧が出ます。",
              "▸ No netlist selected. Pick a .cir / .sp with “📁 Browse…” to list "
              "its elements.");
    I18n::reg("cir_net_fail", "%1 を読めませんでした: %2",
              "Could not read %1: %2");
    I18n::reg("cir_net_ok",
              "▸ %1 — 素子 %2 個 (R=%3 / L=%4 / C=%5)。"
              "方向と座標を入れた行だけが load 行になります。",
              "▸ %1 — %2 elements (R=%3 / L=%4 / C=%5). Only rows that carry an "
              "axis and coordinates become load lines.");
    I18n::reg("cir_net_added",
              "▸ load 行を %1 個追加しました (配置が未入力の %2 行は追加して"
              "いません)。保存すると .ofd に書き出されます。",
              "▸ Added %1 load line(s); %2 row(s) without a placement were not "
              "added. They are written to the .ofd when you save.");
    I18n::reg("cir_net_added_none",
              "▸ 追加できる行がありませんでした — 方向 (X/Y/Z) と座標 x,y,z を"
              "入れてください (%1 行が未入力)。",
              "▸ Nothing was added — fill in the axis (X/Y/Z) and the x,y,z "
              "coordinates (%1 row(s) are incomplete).");
    I18n::reg("cir_net_caveat",
              "▸ ネットリストは位置を持たないので、素子をどのセル辺に置くかは"
              "利用者が決めます (GUI は座標を推測しません)。FDTD へは .subckt の展開、"
              "電源・半導体の取込は未対応です。下の SPICE の実行ではそのまま使えます "
              "(読み飛ばした分は上に列挙します)。",
              "▸ A netlist has no geometry, so you decide which cell edge each "
              "element sits on (the GUI does not guess coordinates). Expanding "
              ".subckt and importing sources/semiconductors into FDTD are not "
              "supported (skipped items are listed above); the SPICE run below uses "
              "them as they are.");

    // 抽出設定
    I18n::reg("cir_extract", "抽出設定", "Extraction");
    // 抽出実行 (OpenPEEC / OpenFEM)
    I18n::reg("cir_ex_idle",
              "「抽出実行」で OpenPEEC / OpenFEM を起動します。導体はジオメトリ"
              "タブの直方体 (材料が PEC か 1 S/m 以上)、ポートは下のポート表の端子座標"
              "から作ります。",
              "Run extraction launches OpenPEEC / OpenFEM. Conductors come from "
              "the boxes on the Geometry tab (PEC or a material of 1 S/m or more), ports "
              "from the terminal coordinates in the port table below.");
    I18n::reg("cir_ex_noinput", "入力を作れませんでした: %1",
              "Could not build the input: %1");
    I18n::reg("cir_ex_nokernel",
              "カーネル %1 が見つかりません。環境変数 %2 かカーネルパス設定で"
              "場所を指定してください。",
              "The kernel %1 was not found. Set %2 or configure the kernel path.");
    I18n::reg("cir_ex_nowrite", "入力ファイルを書けませんでした: %1",
              "Could not write the input file: %1");
    I18n::reg("cir_ex_running", "実行中: %1 (導体 %2 本、ポート %3 個)",
              "Running: %1 (%2 conductors, %3 ports)");
    I18n::reg("cir_ex_failed", "抽出に失敗しました (終了コード %1)",
              "Extraction failed (exit code %1)");
    I18n::reg("cir_ex_nocsv",
              "zin.csv が読めませんでした (ログを確認してください)",
              "zin.csv could not be read (check the log)");
    I18n::reg("cir_ex_done", "完了: %1 行の入力インピーダンス (%2)",
              "Done: %1 input-impedance rows (%2)");
    I18n::reg("cir_ex_nolog",
              "ofe.log が読めませんでした (ログを確認してください)",
              "ofe.log could not be read (check the log)");
    I18n::reg("cir_ex_value", "値", "Value");
    I18n::reg("cir_ex_port", "ポート", "Port");
    I18n::reg("cir_ex_freq", "周波数", "Frequency");
    I18n::reg("cir_ex_r", "Rin [Ω]", "Rin [ohm]");
    I18n::reg("cir_ex_x", "Xin [Ω]", "Xin [ohm]");
    I18n::reg("cir_peec_mesh", "メッシュ分割", "Mesh division");
    I18n::reg("cir_peec_mesh_unit", "mm (導体分割幅)", "mm (conductor cell width)");
    I18n::reg("cir_peec_lp", "部分インダクタンス Lp", "Partial inductance Lp");
    I18n::reg("cir_peec_cp", "部分容量 Cp", "Partial capacitance Cp");
    I18n::reg("cir_peec_r", "抵抗 (表皮効果)", "Resistance (skin effect)");
    I18n::reg("cir_peec_rpeec", "遅延PEEC (rPEEC — 放射考慮)",
              "Retarded PEEC (rPEEC — radiation included)");
    I18n::reg("cir_peec_quasi", "準静的PEEC (高速)", "Quasi-static PEEC (fast)");
    I18n::reg("cir_freq_range", "周波数範囲", "Frequency range");
    I18n::reg("cir_peec_freq_unit", "MHz (対数 40点)", "MHz (40 log points)");
    I18n::reg("cir_peec_freq_mhz", "MHz ·", "MHz ·");
    I18n::reg("cir_peec_freq_div", "点 (対数掃引)", "points (log sweep)");
    I18n::reg("cir_femw_single_note",
              "▸ .ofe は周波数掃引を持たないため、範囲の下端を動作周波数として "
              "1 点だけ解きます (渦電流解析は frequency キーが必須です)。",
              "▸ The .ofe format has no frequency sweep, so the lower end of "
              "the range is solved as the single operating frequency (the eddy "
              "current analysis requires the frequency key).");
    I18n::reg("cir_peec_lp_tip",
              "部分インダクタンス Lp は PEEC の手法そのものなので常に計算されます "
              "(切れません)",
              "The partial inductance Lp is what PEEC is - it is always computed "
              "and cannot be switched off");
    I18n::reg("cir_femq_mesh", "断面メッシュ", "Cross-section mesh");
    I18n::reg("cir_mesh_auto", "自動 (適応)", "Automatic (adaptive)");
    I18n::reg("cir_mesh_manual", "手動", "Manual");
    I18n::reg("cir_femq_rlgc", "RLGC 周波数依存 (表皮/近接効果)",
              "Frequency-dependent RLGC (skin / proximity effect)");
    I18n::reg("cir_femq_tand", "誘電損 tanδ", "Dielectric loss tanδ");
    I18n::reg("cir_femq_points", "周波数点", "Frequency points");
    I18n::reg("cir_femq_points_unit", "点 (対数)", "points (log)");
    I18n::reg("cir_femw_adapt", "適応メッシュ", "Adaptive mesh");
    I18n::reg("cir_femw_adapt_ck", "ΔS 収束 0.02 まで自動細分化",
              "Refine automatically until ΔS converges to 0.02");
    I18n::reg("cir_femw_sweep", "周波数掃引", "Frequency sweep");
    I18n::reg("cir_sweep_discrete", "離散", "Discrete");
    I18n::reg("cir_sweep_interp", "補間掃引 (高速)", "Interpolating sweep (fast)");
    I18n::reg("cir_sweep_eigen", "固有モード", "Eigenmode");
    I18n::reg("cir_range", "範囲", "Range");
    I18n::reg("cir_run_extract", "▶ 抽出実行", "▶ Run extraction");
    I18n::reg("cir_estimate", "推定 (目安の例 — 実測ではありません): %1",
              "Estimate (illustrative example, not measured): %1");
    I18n::reg("cir_est_peec", "~2分 (14k要素)", "~2 min (14k elements)");
    I18n::reg("cir_est_femq", "~30秒", "~30 s");
    I18n::reg("cir_est_femw", "~15分 (適応6パス)", "~15 min (6 adaptive passes)");
    I18n::reg("cir_handoff", "FDTD連成", "Hand-off to FDTD");
    I18n::reg("cir_handoff_sp",
              "抽出Sパラメータを FDTD ポートの周波数依存負荷として使用 (連携は未実装)",
              "Use the extracted S-parameters as a frequency-dependent load on the "
              "FDTD ports (hand-off not implemented)");
    I18n::reg("cir_handoff_hint",
              "▸ 抽出したインピーダンスを直列の R・L・C に当てはめ、FDTD の負荷 (load) として"
              "置きます。負荷は 1 つ 1 セルで、置いた場所の導体を置き換えます。導体の線の途中を"
              "指定してください。素子は + 向きに並ぶ連続したセルに置かれます。ポートどうしの結合は"
              "渡しません。抽出した導体を FDTD の形状にも残すと、二重に数えます。",
              "▸ Fits the extracted impedance with a series R, L, C and places them as FDTD "
              "loads. Each load takes one cell and replaces the conductor there, so point at the "
              "middle of a wire; the elements go into consecutive cells in the + direction. "
              "Coupling between ports is not transferred. Do not keep the extracted conductor in "
              "the FDTD geometry as well, or it is counted twice.");
    I18n::reg("cir_ld_port", "抽出したポート", "Extracted port");
    I18n::reg("cir_ld_values", "直列の値 (空 = 無し)", "Series values (empty = none)");
    I18n::reg("cir_ld_at", "置く場所 [mm]", "Position [mm]");
    I18n::reg("cir_ld_place", "FDTD の負荷として追加", "Add as FDTD loads");
    I18n::reg("cir_ld_nofit", "抽出を実行すると、結果から値を入れます。",
              "Run an extraction to fill in the values.");
    I18n::reg("cir_ld_fit", "%1 点に当てはめました。|Z| に対する誤差は最大 %2 %",
              "Fitted to %1 points; largest error relative to |Z|: %2 %");
    I18n::reg("cir_ld_poor",
              "⚠ 直列の R・L・C では表しきれません。共振を含まない範囲や、FDTD で使う帯域に"
              "絞って抽出し直してください。",
              "⚠ A series R, L, C does not describe this well. Extract again over the band used "
              "in FDTD, away from resonances.");
    I18n::reg("cir_ld_model", "結果ページの集中定数モデルの値です。",
              "Values of the lumped model on the results page.");
    I18n::reg("cir_ld_parallel",
              "並列モデルは渡せません (同じセルに重ねた負荷は合成されないため)。",
              "A parallel model cannot be passed on (loads in one cell do not combine).");
    I18n::reg("cir_ld_badnum", "数値を読めません: %1", "Not a number: %1");
    I18n::reg("cir_ld_done", "負荷を %1 個追加しました: %2", "Added %1 load(s): %2");

    // SPICE
    I18n::reg("cir_spice", "SPICE で回路を解く", "Solve the circuit with SPICE");
    I18n::reg("cir_netlist", "ネットリスト", "Netlist");
    I18n::reg("cir_engine", "エンジン", "Engine");
    I18n::reg("cir_engine_ng", "ngspice (別途インストール)", "ngspice (installed separately)");
    I18n::reg("cir_engine_xyce", "Xyce (並列)", "Xyce (parallel)");
    I18n::reg("cir_spice_insert", "抽出した等価回路を挿す", "Insert the extracted circuit");
    I18n::reg("cir_analysis", "解析", "Analysis");
    I18n::reg("cir_ana_tran", "過渡", "Transient");
    I18n::reg("cir_ana_ac", "AC (周波数特性)", "AC (frequency response)");
    I18n::reg("cir_run_spice", "▶ SPICE を実行", "▶ Run SPICE");

    I18n::reg("cir_sp_hint",
              "▸ 上のネットリストに、抽出した等価回路 (peec.cir) を挿して ngspice で解きます。"
              "寄生を入れたい配線は、回路図の側で 2 つの節点に分けておき、下の表でポートの両端を"
              "つないでください。電源・半導体・.subckt も使えます。解析の指定 (.tran / .ac) は"
              "画面の値に置き換えます。電流や放射を FDTD へ戻す連成はしません。",
              "▸ Inserts the extracted circuit (peec.cir) into the netlist above and solves it "
              "with ngspice. Split the trace into two nodes in your schematic, then connect the "
              "port to them below. Sources, semiconductors and .subckt all work. The .tran / .ac "
              "cards are replaced by the values here. Nothing is fed back into FDTD.");
    I18n::reg("cir_sp_xyce_why", "Xyce の起動は未対応です。", "Running Xyce is not supported.");
    I18n::reg("cir_sp_compare", "寄生の無い場合 (短絡) も解いて比べる",
              "Also solve without the parasitics (short) and compare");
    I18n::reg("cir_sp_step", "刻み [s]", "Step [s]");
    I18n::reg("cir_sp_stop", "終了 [s]", "Stop [s]");
    I18n::reg("cir_sp_pts", "点/桁", "Points/decade");
    I18n::reg("cir_sp_probe", "電圧を見る節点", "Nodes to plot");
    I18n::reg("cir_sp_nopeec",
              "等価回路がまだありません。抽出設定で「SPICE 等価回路も作る」をオンにして PEEC の"
              "抽出を実行してください。",
              "No extracted circuit yet. Turn on \"Also write a SPICE equivalent circuit\" and run "
              "a PEEC extraction.");
    I18n::reg("cir_sp_peec", "等価回路: %1 に抽出、ポート %2 個",
              "Extracted circuit: from %1, %2 port(s)");
    I18n::reg("cir_sp_port", "ポート", "Port");
    I18n::reg("cir_sp_plus", "＋側をつなぐ節点", "Node at the + side");
    I18n::reg("cir_sp_minus", "−側をつなぐ節点", "Node at the - side");
    I18n::reg("cir_sp_write", "入力ファイルを書き出す…", "Export the input file...");
    I18n::reg("cir_sp_nonet", "上の「ネットリスト」でファイルを選んでください。",
              "Pick a file under Netlist above.");
    I18n::reg("cir_sp_nobin",
              "ngspice が見つかりません。インストールして PATH を通すか、環境変数 NGSPICE_HOME に"
              "フォルダを設定してください。",
              "ngspice was not found. Install it and put it on PATH, or set NGSPICE_HOME to its "
              "folder.");
    I18n::reg("cir_sp_running", "ngspice で計算中…", "Running ngspice...");
    I18n::reg("cir_sp_done", "完了しました (%1)", "Finished (%1)");
    I18n::reg("cir_sp_failed", "ngspice が結果を出しませんでした:\n%1",
              "ngspice produced no result:\n%1");
    I18n::reg("cir_sp_stopped", "中止しました", "Stopped");
    I18n::reg("cir_sp_with", "寄生あり", "with parasitics");
    I18n::reg("cir_sp_without", "寄生なし", "without");
    I18n::reg("cir_sp_c_node", "節点", "Node");
    I18n::reg("cir_sp_c_case", "条件", "Case");
    I18n::reg("cir_sp_c_max", "最大 [V]", "Max [V]");
    I18n::reg("cir_sp_c_min", "最小 [V]", "Min [V]");
    I18n::reg("cir_sp_c_ac", "AC の最大 [dBV]", "AC max [dBV]");
    I18n::reg("cir_sp_c_acf", "その周波数 [Hz]", "at [Hz]");
    // 結果
    I18n::reg("cir_results", "結果 / 集中定数モデルの |Z|",
              "Results / |Z| of the lumped model");
    I18n::reg("cir_col_item", "項目", "Item");
    I18n::reg("cir_res_note",
              "▸ ここに出るのは下で入力した集中定数 RLC の解析式 "
              "Z = R + jωL + 1/(jωC) (直列) / Y = 1/R + 1/(jωL) + jωC (並列) "
              "による値で、抽出結果ではありません。実際の寄生値は上の"
              "「抽出実行」で OpenPEEC / OpenFEM を走らせると、"
              "その上の表 (Zin / RLGC) に出ます。",
              "▸ What follows is evaluated from the lumped RLC entered below via "
              "Z = R + jωL + 1/(jωC) (series) / Y = 1/R + 1/(jωL) + jωC "
              "(parallel); it is not an extraction result. Run extraction above "
              "to launch OpenPEEC / OpenFEM — the extracted values appear in the "
              "Zin / RLGC table there.");
    I18n::reg("cir_model", "集中定数モデル (入力)", "Lumped model (input)");
    I18n::reg("cir_topology", "構成", "Topology");
    I18n::reg("cir_topo_series", "直列 RLC", "Series RLC");
    I18n::reg("cir_topo_parallel", "並列 RLC", "Parallel RLC");
    I18n::reg("cir_row_r", "R [Ω]", "R [Ω]");
    I18n::reg("cir_row_xl", "ωL [Ω]", "ωL [Ω]");
    I18n::reg("cir_row_xc", "1/ωC [Ω]", "1/ωC [Ω]");
    I18n::reg("cir_row_z", "|Z| [Ω]", "|Z| [Ω]");
    I18n::reg("cir_res_f0", "LC 共振 f0 = %1", "LC resonance f0 = %1");
    I18n::reg("cir_res_f0_none", "LC 共振 f0: — (L と C の両方が必要)",
              "LC resonance f0: — (needs both L and C)");
    I18n::reg("cir_res_loads",
              "プロジェクトの load 行 (集中定数) から初期化しました: R=%1 個, "
              "L=%2 個, C=%3 個",
              "Initialized from the project's load lines (lumped elements): "
              "R=%1, L=%2, C=%3");
    I18n::reg("cir_res_noloads",
              "プロジェクトに load 行が無いため既定値を表示しています "
              "(値は自由に編集できます)。",
              "The project has no load lines, so default values are shown "
              "(they can be edited freely).");
    // モックの文言は .s3p だったが、集中定数 RLC は 2 端子 = 1 ポートで
    // 3 ポートの S 行列は存在しない。出せるもの (.s1p) に文言を合わせる
    I18n::reg("cir_exp_snp", "📁 Touchstone .s1p 書出", "📁 Export Touchstone .s1p");
    I18n::reg("cir_exp_snp_tip",
              "集中定数モデルの Z(f) から S11 = (Z−Z0)/(Z+Z0) を求めて "
              "Touchstone 1.1 (.s1p) で書き出します。基準は Z0 = 50 Ω。",
              "Writes S11 = (Z−Z0)/(Z+Z0) from the lumped model's Z(f) as "
              "Touchstone 1.1 (.s1p), referenced to Z0 = 50 Ω.");
    I18n::reg("cir_exp_snp_bad",
              "R・L・C がすべて空です。集中定数モデルを入れてください。",
              "R, L and C are all empty. Enter a lumped model first.");
    I18n::reg("cir_exp_snp_ok",
              "書き出しました: %1\n%2 点 (%3 〜 %4 MHz)、基準 Z0 = %5 Ω。\n"
              "これは抽出結果ではなく、上で入力した集中定数モデル (%6) の "
              "S11 です。|S11| の最大は %7。",
              "Written: %1\n%2 points (%3 to %4 MHz), reference Z0 = %5 Ω.\n"
              "This is S11 of the lumped model you entered (%6), not an "
              "extraction result. Maximum |S11| is %7.");
    I18n::reg("cir_exp_snp_skip",
              "\n共振点 %1 点は無損失並列 LC の開放 (|Z| = ∞) なので書いて"
              "いません。", "\n%1 point(s) at the lossless parallel-LC "
              "resonance are open circuits (|Z| = ∞) and were not written.");
    I18n::reg("cir_exp_spice", "📁 SPICE サブサーキット書出", "📁 Export SPICE subcircuit");
    I18n::reg("cir_exp_spice_tip",
              "上の集中定数モデル (直列 / 並列と R・L・C) を 2 端子の "
              ".subckt として書き出します。値は指数表記で書くので、"
              "SPICE の接尾辞 (M がミリかメガか) で取り違える心配がありません。",
              "Writes the lumped model above (series / parallel with R, L and "
              "C) as a two-terminal .subckt. Values are written in exponential "
              "form, so there is no confusion over SPICE suffixes (whether M "
              "means milli or mega).");
    I18n::reg("cir_exp_spice_bad",
              "R / L / C がすべて 0 以下なので書き出せません。",
              "Nothing to write - R, L and C are all zero or negative.");
    I18n::reg("cir_exp_spice_ok",
              "書き出しました: %1 (%2)",
              "Written: %1 (%2)");
    I18n::reg("cir_exp_spice_series", "直列", "series");
    I18n::reg("cir_exp_spice_parallel", "並列", "parallel");
    I18n::reg("cir_exp_h5", "💾 HDF5 保存", "💾 Save HDF5");
    I18n::reg("cir_exp_fdtd", "→ FDTDポートへ適用", "→ Apply to FDTD ports");
    I18n::reg("cir_uw_extract",
              "メッシュ方式 (自動/手動)・tanδ・周波数点数・適応メッシュ・掃引方式",
              "the mesh mode (auto/manual), tan-delta, point count, adaptive "
              "mesh and sweep method");
    I18n::reg("cir_uw_extract_ok",
              "ソルバ選択 (解析種別)・PEEC のメッシュ分割/Cp/表皮効果/遅延/"
              "周波数範囲と分割数・FEM の RLGC と周波数範囲 "
              "(.peec / .ofe へ書かれます)。"
              "「抽出実行」そのものも動きます — 導体はジオメトリタブの直方体から、"
              "ポートは下のポート表から作られます",
              "the solver choice (analysis type), the PEEC mesh division, Cp, "
              "skin effect, retardation and frequency range/points, and the "
              "FEM RLGC choice and frequency range (written into the .peec / "
              ".ofe). Run extraction itself also works - conductors come from "
              "the boxes on the Geometry tab and ports from the port table "
              "below");
    return true;
}();

// ソルバごとの説明文 / 推定時間 (モックの三項演算子をそのまま転記)
const char *kDescKeys[3] = { "cir_desc_peec", "cir_desc_femq", "cir_desc_femw" };
const char *kEstKeys[3]  = { "cir_est_peec", "cir_est_femq", "cir_est_femw" };

// 結果表を評価する周波数 (列見出し @1MHz / @10MHz / @100MHz と対応)
const double kEvalFreqHz[3] = { 1.0e6, 1.0e7, 1.0e8 };

// |Z(f)| 曲線の描画範囲 (log10 f[MHz] = -2 … 2 → 0.01 MHz 〜 100 MHz)
const double kZPlotLogMin = -2.0, kZPlotLogMax = 2.0;
const double kSnpZ0 = 50.0;          // Touchstone の基準インピーダンス [Ω]
const int    kZPlotPoints = 121;

QLabel *hintLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    return l;
}

QLineEdit *numEdit(const char *value, int width, QWidget *parent)
{
    auto *e = new QLineEdit(QString::fromUtf8(value), parent);
    if (width > 0) e->setMaximumWidth(width);
    return e;
}

QCheckBox *check(const QString &text, bool on, QWidget *parent)
{
    auto *ck = new QCheckBox(text, parent);
    ck->setChecked(on);
    return ck;
}

QLabel *makeBadge(const QString &text, bool accent, QWidget *parent)
{
    auto *b = new QLabel(text, parent);
    QString css = "border-radius:3px; padding:1px 6px; font-size:11px;";
    css += accent ? "background:#DEECF9; color:#0078D4;"
                  : "background:palette(midlight);";
    b->setStyleSheet(css);
    return b;
}
} // namespace

// ── CircuitSolversTab ───────────────────────────────────────────────────────
CircuitSolversTab::CircuitSolversTab(Project *project, QWidget *parent)
    : QScrollArea(parent), m_p(project)
{
    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);

    // ── 回路系電磁解析 (ソルバ選択) ────────────────────────────────────────
    auto *sTop = new SectionBox(I18n::tr("cir_title"), body);
    sTop->vbox()->addWidget(hintLabel(I18n::tr("cir_hint"), sTop));

    m_solver = new QComboBox(sTop);
    m_solver->addItem(I18n::tr("cir_solver_peec"));
    m_solver->addItem(I18n::tr("cir_solver_femq"));
    m_solver->addItem(I18n::tr("cir_solver_femw"));
    sTop->form()->addRow(I18n::tr("cir_solver"), m_solver);

    m_solverDesc = hintLabel(QString(), sTop);
    sTop->form()->addRow(m_solverDesc);

    auto *splitRow = new QHBoxLayout();
    splitRow->addWidget(makeBadge(I18n::tr("cir_split_fdtd"), true, sTop));
    splitRow->addWidget(makeBadge(I18n::tr("cir_split_circuit"), false, sTop));
    splitRow->addStretch(1);
    sTop->form()->addRow(I18n::tr("cir_split"), splitRow);
    v->addWidget(sTop);

    // ── サブタブ ──────────────────────────────────────────────────────────
    m_tabs = new QTabWidget(body);
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(buildModelPage(),   I18n::tr("cir_tab_model"));
    m_tabs->addTab(buildExtractPage(), I18n::tr("cir_tab_extract"));
    m_tabs->addTab(buildSpicePage(),   I18n::tr("cir_tab_spice"));
    m_tabs->addTab(buildResultsPage(), I18n::tr("cir_tab_results"));
    v->addWidget(m_tabs);

    v->addStretch(1);
    setWidget(body);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);

    connect(m_solver, &QComboBox::currentIndexChanged,
            this, [this] { applyExtract(); });
    connect(m_solver, &QComboBox::currentIndexChanged,
            this, &CircuitSolversTab::solverChanged);
    solverChanged(0);                    // 既定 "peec"
    connect(project, &Project::loaded, this, &CircuitSolversTab::refresh);
    refresh();
}

void CircuitSolversTab::solverChanged(int index)
{
    index = qBound(0, index, 2);
    m_solverDesc->setText(I18n::tr(kDescKeys[index]));
    m_extractStack->setCurrentIndex(index);
    m_estimate->setText(I18n::tr("cir_estimate").arg(I18n::tr(kEstKeys[index])));
}

// ── モデル/ポート ───────────────────────────────────────────────────────────
QWidget *CircuitSolversTab::buildModelPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    // 解析対象 / Structure — 基板ファイル (KiCad / Gerber + ドリル) → 形状
    auto *sStr = new SectionBox(I18n::tr("cir_structure"), page);
    auto *imp = new QComboBox(sStr);
    imp->addItem(I18n::tr("cir_import_board"));
    imp->addItem(I18n::tr("cir_import_cad"));
    imp->addItem(I18n::tr("cir_import_geom"));
    sStr->form()->addRow(I18n::tr("cir_import"), imp);
    auto *elsewhere = hintLabel(QString(), sStr);
    elsewhere->setVisible(false);
    sStr->vbox()->addWidget(elsewhere);

    auto *board = new QWidget(sStr);
    auto *bv = new QVBoxLayout(board);
    bv->setContentsMargins(0, 0, 0, 0);
    auto *fileRow = new QHBoxLayout();
    m_boardFile = new QLineEdit(board);
    m_boardFile->setReadOnly(true);
    m_boardFile->setPlaceholderText(I18n::tr("cir_board_ph"));
    fileRow->addWidget(m_boardFile, 1);
    auto *browseBtn = new QPushButton(I18n::tr("cir_browse"), board);
    connect(browseBtn, &QPushButton::clicked, this, [this] {
        const QStringList paths = QFileDialog::getOpenFileNames(
            this, I18n::tr("cir_import_board"), QString(),
            I18n::tr("cir_board_filter"));
        if (!paths.isEmpty()) loadBoard(paths);
    });
    fileRow->addWidget(browseBtn);
    bv->addLayout(fileRow);

    // Gerber は厚さと誘電率を持たないので、ここで与える
    auto value = [board](const char *text) {
        auto *e = new QLineEdit(QString::fromLatin1(text), board);
        e->setMaximumWidth(64);
        return e;
    };
    m_boardStack = new QWidget(board);
    auto *stackRow = new QHBoxLayout(m_boardStack);
    stackRow->setContentsMargins(0, 0, 0, 0);
    m_boardThick = value("1.6");
    m_boardCopper = value("35");
    m_boardEpsr = value("4.5");
    m_boardTand = value("0.02");
    const QPair<const char *, QLineEdit *> stack[] = {
        { "cir_board_thick", m_boardThick }, { "cir_board_copper", m_boardCopper },
        { "cir_board_epsr", m_boardEpsr },   { "cir_board_tand", m_boardTand } };
    for (const auto &f : stack) {
        stackRow->addWidget(new QLabel(I18n::tr(f.first), m_boardStack));
        stackRow->addWidget(f.second);
        connect(f.second, &QLineEdit::editingFinished, this, [this] {
            if (m_boardPaths.isEmpty() || !readBoard(m_boardPaths)) return;
            CircuitBoard &b = m_p->circuitBoard();
            b.thick_mm = m_boardThick->text().toDouble();
            b.copper_um = m_boardCopper->text().toDouble();
            b.epsr = m_boardEpsr->text().toDouble();
            b.tand = m_boardTand->text().toDouble();
            m_p->touch();
        });
    }
    stackRow->addStretch(1);
    m_boardStack->setVisible(false);
    bv->addWidget(m_boardStack);

    m_boardStatus = hintLabel(QString(), board);
    m_boardStatus->setVisible(false);
    bv->addWidget(m_boardStatus);
    m_boardNets = new QListWidget(board);
    m_boardNets->setMaximumHeight(130);
    m_boardNets->setVisible(false);
    bv->addWidget(m_boardNets);

    auto *optRow = new QHBoxLayout();
    m_boardDiel = check(I18n::tr("cir_board_diel"), true, board);
    m_boardVias = check(I18n::tr("cir_board_vias"), true, board);
    m_boardFlat = check(I18n::tr("cir_board_flat"), false, board);
    m_boardFlat->setToolTip(I18n::tr("cir_board_flat_tip"));
    m_boardStep = value("0.1");
    optRow->addWidget(m_boardDiel);
    optRow->addWidget(m_boardVias);
    optRow->addWidget(m_boardFlat);
    optRow->addWidget(new QLabel(I18n::tr("cir_board_step"), board));
    optRow->addWidget(m_boardStep);
    optRow->addStretch(1);
    bv->addLayout(optRow);

    auto *addRow = new QHBoxLayout();
    m_boardAdd = new QPushButton(I18n::tr("cir_board_add"), board);
    m_boardAdd->setEnabled(false);
    connect(m_boardAdd, &QPushButton::clicked, this,
            &CircuitSolversTab::addBoardGeometry);
    addRow->addWidget(m_boardAdd);
    addRow->addStretch(1);
    bv->addLayout(addRow);
    m_boardResult = hintLabel(QString(), board);
    m_boardResult->setVisible(false);
    bv->addWidget(m_boardResult);

    // 端子 (パッド) を選んで PEEC で直接解く
    m_boardPeec = new QWidget(board);
    auto *pv = new QVBoxLayout(m_boardPeec);
    pv->setContentsMargins(0, 6, 0, 0);
    auto *pTitle = new QLabel(I18n::tr("cir_bp_title"), m_boardPeec);
    QFont bold = pTitle->font();
    bold.setBold(true);
    pTitle->setFont(bold);
    pv->addWidget(pTitle);
    pv->addWidget(hintLabel(I18n::tr("cir_bp_hint"), m_boardPeec));
    m_boardPairs = new QTableWidget(0, 4, m_boardPeec);
    m_boardPairs->setHorizontalHeaderLabels(
        { I18n::tr("cir_bp_kind"), I18n::tr("cir_bp_a"), I18n::tr("cir_bp_b"),
          I18n::tr("cir_bp_ohm") });
    m_boardPairs->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_boardPairs->verticalHeader()->setVisible(false);
    m_boardPairs->setMinimumHeight(130);
    pv->addWidget(m_boardPairs);
    auto *pRow = new QHBoxLayout();
    auto *pAdd = new QPushButton(I18n::tr("cir_bp_add"), m_boardPeec);
    connect(pAdd, &QPushButton::clicked, this, [this] {
        addBoardTerminal();
        storeTerminals();
    });
    connect(m_boardPairs, &QTableWidget::itemChanged, this,
            &CircuitSolversTab::storeTerminals);
    auto *pDel = new QPushButton(I18n::tr("cir_bp_del"), m_boardPeec);
    connect(pDel, &QPushButton::clicked, this, [this] {
        const int r = m_boardPairs->currentRow();
        m_boardPairs->removeRow(r >= 0 ? r : m_boardPairs->rowCount() - 1);
        storeTerminals();
    });
    auto *pRun = new QPushButton(I18n::tr("cir_bp_run"), m_boardPeec);
    connect(pRun, &QPushButton::clicked, this, &CircuitSolversTab::runBoardExtraction);
    pRow->addWidget(pAdd);
    pRow->addWidget(pDel);
    pRow->addWidget(pRun);
    pRow->addStretch(1);
    pv->addLayout(pRow);
    m_boardPeecStatus = hintLabel(QString(), m_boardPeec);
    m_boardPeecStatus->setVisible(false);
    pv->addWidget(m_boardPeecStatus);
    m_boardPeec->setVisible(false);
    bv->addWidget(m_boardPeec);
    bv->addWidget(hintLabel(I18n::tr("cir_board_note"), board));
    sStr->vbox()->addWidget(board);
    connect(imp, qOverload<int>(&QComboBox::currentIndexChanged), this,
            [board, elsewhere](int k) {
        board->setVisible(k == 0);
        elsewhere->setVisible(k != 0);
        elsewhere->setText(I18n::tr(k == 1 ? "cir_import_cad_at"
                                           : "cir_import_geom_at"));
    });
    v->addWidget(sStr);

    // ポート定義 / Ports — Project::circuitPorts() のビュー。
    // 編集は即座にモデルへ書き戻し .ofdx ("circuit.ports") へ保存される。
    auto *sPort = new SectionBox(I18n::tr("cir_ports"), page);
    m_portTable = new QTableWidget(0, 9, sPort);
    m_portTable->setHorizontalHeaderLabels({ QString(), "#", I18n::tr("cir_col_name"),
                                             I18n::tr("cir_col_kind"),
                                             I18n::tr("cir_col_net"),
                                             I18n::tr("cir_col_ref"),
                                             I18n::tr("cir_col_p1"),
                                             I18n::tr("cir_col_p2"),
                                             I18n::tr("cir_col_z0") });
    m_portTable->verticalHeader()->setVisible(false);
    m_portTable->verticalHeader()->setDefaultSectionSize(24);
    m_portTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_portTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_portTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_portTable->setMaximumHeight(160);

    m_mono.setStyleHint(QFont::Monospace);
    // 実在するファミリのみ指定 (Theme が環境ごとに解決済み)
    if (const QString mf = Theme::monoFontFamily(); !mf.isEmpty())
        m_mono.setFamily(mf);

    sPort->vbox()->addWidget(m_portTable);
    sPort->vbox()->addWidget(hintLabel(I18n::tr("cir_port_hint"), sPort));

    auto *portBtns = new QHBoxLayout();
    auto *addBtn = new QPushButton(I18n::tr("cir_port_add"), sPort);
    auto *delBtn = new QPushButton(I18n::tr("cir_port_del"), sPort);
    portBtns->addWidget(addBtn);
    portBtns->addWidget(delBtn);
    portBtns->addStretch(1);
    sPort->vbox()->addLayout(portBtns);
    v->addWidget(sPort);

    connect(addBtn, &QPushButton::clicked, this, [this] {
        QVector<CircuitPortRow> &ports = m_p->circuitPorts();
        CircuitPortRow r;
        r.name = QStringLiteral("PORT%1").arg(ports.size() + 1);
        r.ref = QStringLiteral("GND");
        ports.push_back(r);
        m_p->touch();
        refreshPorts();
        m_portTable->setCurrentCell(m_portTable->rowCount() - 1, 2);
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        const int row = m_portTable->currentRow();
        QVector<CircuitPortRow> &ports = m_p->circuitPorts();
        if (row < 0 || row >= ports.size()) return;
        ports.remove(row);
        m_p->touch();
        refreshPorts();
    });
    connect(m_portTable, &QTableWidget::itemChanged,
            this, &CircuitSolversTab::onPortItemChanged);

    v->addStretch(1);
    return page;
}

// モデル → ポート表 (行数が変わるので毎回作り直す)
// PEEC ページ → Project::circuit()。CircuitIO はここを読んで .peec を書く。
void CircuitSolversTab::applyExtract()
{
    if (m_updating || !m_peecMesh) return;
    CircuitOpts &c = m_p->circuit();
    bool ok = false;
    const double mesh = m_peecMesh->text().trimmed().toDouble(&ok);
    if (ok && mesh > 0.0) c.peecMesh_mm = mesh;
    const double f0 = m_peecFmin->text().trimmed().toDouble(&ok);
    if (ok && f0 > 0.0) c.fmin_Hz = f0 * 1e6;      // 画面は MHz
    const double f1 = m_peecFmax->text().trimmed().toDouble(&ok);
    if (ok && f1 > 0.0) c.fmax_Hz = f1 * 1e6;
    const int div = m_peecFdiv->text().trimmed().toInt(&ok);
    if (ok && div >= 0) c.fdiv = div;
    c.peecCapacitance = m_peecCp->isChecked();
    c.peecSkinEffect  = m_peecR->isChecked();
    c.peecRetardation = m_peecRpeec->isChecked();
    c.peecSpice = m_peecSpice->isChecked();

    // ── ソルバ選択 → 解析種別 ────────────────────────────────────────────
    // ここが無いと、渦電流 FEM を選んでも .ofe には analysis = C L が書かれ、
    // 渦電流解析は 1 度も走らない (選択が黙って捨てられていた)。
    const int kind = m_solver ? m_solver->currentIndex() : 0;
    c.solver = kind;
    if (kind == 1) {                          // 準静的 FEM
        c.femAnalysis = (m_femqRlgc && m_femqRlgc->isChecked())
                            ? QStringLiteral("C L R")
                            : QStringLiteral("C L");
    } else if (kind == 2) {                   // 渦電流 FEM
        c.femAnalysis = QStringLiteral("F");
        // .ofe は単一周波数。範囲の下端 [GHz] を動作周波数に使う
        const double g0 = m_femwFmin ? m_femwFmin->text().trimmed().toDouble(&ok)
                                     : 0.0;
        if (ok && g0 > 0.0) c.fmin_Hz = g0 * 1e9;
        const double g1 = m_femwFmax ? m_femwFmax->text().trimmed().toDouble(&ok)
                                     : 0.0;
        if (ok && g1 > 0.0) c.fmax_Hz = g1 * 1e9;
    }
    m_p->touch();
}

void CircuitSolversTab::refreshExtract()
{
    if (!m_peecMesh) return;
    const CircuitOpts &c = m_p->circuit();
    const bool prev = m_updating;
    m_updating = true;
    m_peecMesh->setText(QString::number(c.peecMesh_mm, 'g', 6));
    m_peecFmin->setText(QString::number(c.fmin_Hz * 1e-6, 'g', 6));
    m_peecFmax->setText(QString::number(c.fmax_Hz * 1e-6, 'g', 6));
    m_peecFdiv->setText(QString::number(c.fdiv));
    m_peecCp->setChecked(c.peecCapacitance);
    m_peecR->setChecked(c.peecSkinEffect);
    m_peecRpeec->setChecked(c.peecRetardation);
    m_peecQuasi->setChecked(!c.peecRetardation);
    m_peecSpice->setChecked(c.peecSpice);
    m_solver->setCurrentIndex(qBound(0, c.solver, 2));   // 保存した選択を戻す
    if (m_femqRlgc)
        m_femqRlgc->setChecked(c.femAnalysis.toUpper().contains(QLatin1Char('R')));
    if (m_femwFmin) m_femwFmin->setText(QString::number(c.fmin_Hz * 1e-9, 'g', 6));
    if (m_femwFmax) m_femwFmax->setText(QString::number(c.fmax_Hz * 1e-9, 'g', 6));
    m_updating = prev;
}

void CircuitSolversTab::refreshPorts()
{
    m_updating = true;
    const QVector<CircuitPortRow> &ports = m_p->circuitPorts();
    m_portTable->setRowCount(ports.size());
    for (int r = 0; r < ports.size(); ++r) {
        const CircuitPortRow &p = ports[r];

        auto *sel = new QTableWidgetItem();
        sel->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
        sel->setCheckState(p.enabled ? Qt::Checked : Qt::Unchecked);
        m_portTable->setItem(r, 0, sel);

        auto *num = new QTableWidgetItem(QString::number(r + 1));
        num->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
        num->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
        m_portTable->setItem(r, 1, num);

        m_portTable->setItem(r, 2, new QTableWidgetItem(p.name));
        // 端子座標は "x, y, z" のテキストで編集する (3 列に割らない —
        // 表が横に伸びすぎるため)。未設定 (両端が同じ) は空欄で出す。
        auto xyz = [](double x, double y, double z) {
            return QStringLiteral("%1, %2, %3")
                .arg(x, 0, 'g', 8).arg(y, 0, 'g', 8).arg(z, 0, 'g', 8);
        };
        const bool set = p.hasEndpoints();
        m_portTable->setItem(r, 6, new QTableWidgetItem(
            set ? xyz(p.x1_m, p.y1_m, p.z1_m) : QString()));
        m_portTable->setItem(r, 7, new QTableWidgetItem(
            set ? xyz(p.x2_m, p.y2_m, p.z2_m) : QString()));
        m_portTable->setItem(r, 8, new QTableWidgetItem(
            QString::number(p.z0_ohm, 'g', 6)));

        // 種類は 2 択なのでセル内コンボ (行を作り直すたびに張り替える)
        auto *kind = new QComboBox(m_portTable);
        kind->addItem(I18n::tr("cir_kind_lumped"));
        kind->addItem(I18n::tr("cir_kind_probe"));
        kind->setCurrentIndex(qBound(0, p.kind, 1));
        connect(kind, &QComboBox::currentIndexChanged, this, [this, r](int idx) {
            if (m_updating) return;
            QVector<CircuitPortRow> &v = m_p->circuitPorts();
            if (r < 0 || r >= v.size()) return;
            v[r].kind = idx;
            m_p->touch();
        });
        m_portTable->setCellWidget(r, 3, kind);

        auto *net = new QTableWidgetItem(p.net);
        net->setFont(m_mono);
        m_portTable->setItem(r, 4, net);
        auto *ref = new QTableWidgetItem(p.ref);
        ref->setFont(m_mono);
        m_portTable->setItem(r, 5, ref);
    }
    m_updating = false;
}

// ポート表 → モデル (1 セル分)
void CircuitSolversTab::onPortItemChanged(QTableWidgetItem *item)
{
    if (m_updating || !item) return;
    QVector<CircuitPortRow> &ports = m_p->circuitPorts();
    const int row = item->row();
    if (row < 0 || row >= ports.size()) return;
    switch (item->column()) {
    case 0: ports[row].enabled = (item->checkState() == Qt::Checked); break;
    case 2: ports[row].name = item->text(); break;
    case 4: ports[row].net = item->text(); break;
    case 5: ports[row].ref = item->text(); break;
    case 6: case 7: {
        // "x, y, z" を読む。3 個そろわない入力は **モデルへ書かず**
        // 表示を元へ戻す (UI と保存内容が食い違わないように — gui.md)
        static const QRegularExpression sep(QStringLiteral("[,\\s]+"));
        const QStringList t =
            item->text().trimmed().split(sep, Qt::SkipEmptyParts);
        double v[3] = {};
        bool ok = (t.size() == 3);
        for (int i = 0; ok && i < 3; ++i) {
            bool good = false;
            v[i] = t[i].toDouble(&good);
            ok = ok && good;
        }
        if (!ok) { refreshPorts(); return; }
        if (item->column() == 6) {
            ports[row].x1_m = v[0]; ports[row].y1_m = v[1]; ports[row].z1_m = v[2];
        } else {
            ports[row].x2_m = v[0]; ports[row].y2_m = v[1]; ports[row].z2_m = v[2];
        }
        break;
    }
    case 8: {
        bool ok = false;
        const double z0 = item->text().toDouble(&ok);
        if (!ok || z0 <= 0.0) { refreshPorts(); return; }
        ports[row].z0_ohm = z0;
        break;
    }
    default: return;
    }
    m_p->touch();
}

// ── 抽出設定 (ソルバ別) + FDTD連成 ─────────────────────────────────────────
QWidget *CircuitSolversTab::buildPeecPage()
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(0, 0, 0, 0);

    m_peecMesh = numEdit("0.5", 70, page);
    auto *meshRow = new QHBoxLayout();
    meshRow->addWidget(m_peecMesh);
    meshRow->addWidget(new QLabel(I18n::tr("cir_peec_mesh_unit"), page));
    meshRow->addStretch(1);
    form->addRow(I18n::tr("cir_peec_mesh"), meshRow);

    // 部分インダクタンス Lp は PEEC の手法そのもの (常に計算される) ので、
    // 切れる設定として見せない。押せるが効かないチェックにはしない
    auto *lp = check(I18n::tr("cir_peec_lp"), true, page);
    lp->setEnabled(false);
    lp->setToolTip(I18n::tr("cir_peec_lp_tip"));
    m_peecCp = check(I18n::tr("cir_peec_cp"), true, page);
    m_peecR  = check(I18n::tr("cir_peec_r"), true, page);
    auto *row1 = new QHBoxLayout();
    row1->addWidget(lp);
    row1->addWidget(m_peecCp);
    row1->addWidget(m_peecR);
    row1->addStretch(1);
    form->addRow(row1);

    // 遅延 PEEC と準静的 PEEC は同じ 1 個の設定 (peecRetardation) の裏表
    m_peecRpeec = check(I18n::tr("cir_peec_rpeec"), false, page);
    m_peecQuasi = check(I18n::tr("cir_peec_quasi"), true, page);
    auto *row2 = new QHBoxLayout();
    row2->addWidget(m_peecRpeec);
    row2->addWidget(m_peecQuasi);
    row2->addStretch(1);
    form->addRow(row2);

    m_peecSpice = check(I18n::tr("cir_peec_spice"), false, page);
    form->addRow(m_peecSpice);

    m_peecFmin = numEdit("0.01", 70, page);
    m_peecFmax = numEdit("100", 70, page);
    m_peecFdiv = numEdit("40", 50, page);
    auto *freqRow = new QHBoxLayout();
    freqRow->addWidget(m_peecFmin);
    freqRow->addWidget(new QLabel("〜", page));
    freqRow->addWidget(m_peecFmax);
    freqRow->addWidget(new QLabel(I18n::tr("cir_peec_freq_mhz"), page));
    freqRow->addWidget(m_peecFdiv);
    freqRow->addWidget(new QLabel(I18n::tr("cir_peec_freq_div"), page));
    freqRow->addStretch(1);
    form->addRow(I18n::tr("cir_freq_range"), freqRow);

    // 遅延 / 準静的 は排他 (どちらかが必ず入る)
    connect(m_peecRpeec, &QCheckBox::toggled, this, [this](bool on) {
        if (m_updating) return;
        m_updating = true;
        m_peecQuasi->setChecked(!on);
        m_updating = false;
        applyExtract();
    });
    connect(m_peecQuasi, &QCheckBox::toggled, this, [this](bool on) {
        if (m_updating) return;
        m_updating = true;
        m_peecRpeec->setChecked(!on);
        m_updating = false;
        applyExtract();
    });
    for (QCheckBox *c : { m_peecCp, m_peecR, m_peecSpice })
        connect(c, &QCheckBox::toggled, this,
                &CircuitSolversTab::applyExtract);
    for (QLineEdit *e : { m_peecMesh, m_peecFmin, m_peecFmax, m_peecFdiv })
        connect(e, &QLineEdit::editingFinished, this,
                &CircuitSolversTab::applyExtract);
    return page;
}

QWidget *CircuitSolversTab::buildFemqPage()
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(0, 0, 0, 0);

    auto *mesh = new QComboBox(page);
    mesh->addItem(I18n::tr("cir_mesh_auto"));
    mesh->addItem(I18n::tr("cir_mesh_manual"));
    form->addRow(I18n::tr("cir_femq_mesh"), mesh);

    m_femqRlgc = check(I18n::tr("cir_femq_rlgc"), true, page);
    auto *row = new QHBoxLayout();
    row->addWidget(m_femqRlgc);
    row->addWidget(check(I18n::tr("cir_femq_tand"), true, page));
    row->addStretch(1);
    form->addRow(row);
    connect(m_femqRlgc, &QCheckBox::toggled, this,
            &CircuitSolversTab::applyExtract);

    auto *ptRow = new QHBoxLayout();
    ptRow->addWidget(numEdit("20", 70, page));
    ptRow->addWidget(new QLabel(I18n::tr("cir_femq_points_unit"), page));
    ptRow->addStretch(1);
    form->addRow(I18n::tr("cir_femq_points"), ptRow);
    return page;
}

QWidget *CircuitSolversTab::buildFemwPage()
{
    auto *page = new QWidget;
    auto *form = new QFormLayout(page);
    form->setContentsMargins(0, 0, 0, 0);

    form->addRow(I18n::tr("cir_femw_adapt"),
                 check(I18n::tr("cir_femw_adapt_ck"), true, page));

    auto *sweep = new QComboBox(page);
    sweep->addItem(I18n::tr("cir_sweep_discrete"));
    sweep->addItem(I18n::tr("cir_sweep_interp"));
    sweep->addItem(I18n::tr("cir_sweep_eigen"));
    sweep->setCurrentIndex(1);                   // 既定 "interp"
    form->addRow(I18n::tr("cir_femw_sweep"), sweep);

    m_femwFmin = numEdit("0.1", 70, page);
    m_femwFmax = numEdit("20", 70, page);
    auto *rangeRow = new QHBoxLayout();
    rangeRow->addWidget(m_femwFmin);
    rangeRow->addWidget(new QLabel("〜", page));
    rangeRow->addWidget(m_femwFmax);
    rangeRow->addWidget(new QLabel("GHz", page));
    rangeRow->addStretch(1);
    form->addRow(I18n::tr("cir_range"), rangeRow);
    // .ofe は掃引を持たない — 下端を動作周波数として使うことを明示する
    auto *fnote = new QLabel(I18n::tr("cir_femw_single_note"), page);
    fnote->setWordWrap(true);
    fnote->setStyleSheet("font-size:11px; color:palette(mid);");
    form->addRow(fnote);
    for (QLineEdit *e : { m_femwFmin, m_femwFmax })
        connect(e, &QLineEdit::editingFinished, this,
                &CircuitSolversTab::applyExtract);
    return page;
}

QWidget *CircuitSolversTab::buildExtractPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *sExt = new SectionBox(I18n::tr("cir_extract"), page);
    m_extractStack = new QStackedWidget(sExt);
    m_extractStack->addWidget(buildPeecPage());   // [0] peec
    m_extractStack->addWidget(buildFemqPage());   // [1] femq
    m_extractStack->addWidget(buildFemwPage());   // [2] femw
    sExt->vbox()->addWidget(m_extractStack);
    // 抽出設定フォームはどこにも読まれていない (未実装)
    sExt->vbox()->addWidget(tabhelp::unwiredNote(sExt, I18n::tr("cir_uw_extract"), I18n::tr("cir_uw_extract_ok")));

    auto *runRow = new QHBoxLayout();
    m_runExtract = new QPushButton(I18n::tr("cir_run_extract"), sExt);
    connect(m_runExtract, &QPushButton::clicked,
            this, &CircuitSolversTab::runExtraction);
    runRow->addWidget(m_runExtract);
    m_stopExtract = new QPushButton(I18n::tr("cir_ex_stop"), sExt);
    m_stopExtract->setVisible(false);
    connect(m_stopExtract, &QPushButton::clicked, this, [this] {
        m_stopped = true;
        if (m_proc) m_proc->kill();
    });
    runRow->addWidget(m_stopExtract);
    m_estimate = new QLabel(sExt);
    runRow->addWidget(m_estimate);
    runRow->addStretch(1);
    sExt->vbox()->addLayout(runRow);
    m_extractStatus = new QLabel(I18n::tr("cir_ex_idle"), sExt);
    m_extractStatus->setWordWrap(true);
    sExt->vbox()->addWidget(m_extractStatus);
    m_zinTable = new QTableWidget(0, 4, sExt);
    m_zinTable->setHorizontalHeaderLabels(
        { I18n::tr("cir_ex_port"), I18n::tr("cir_ex_freq"),
          I18n::tr("cir_ex_r"), I18n::tr("cir_ex_x") });
    m_zinTable->horizontalHeader()->setStretchLastSection(true);
    m_zinTable->verticalHeader()->setVisible(false);
    m_zinTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_zinTable->setMinimumHeight(150);
    m_zinTable->setVisible(false);
    sExt->vbox()->addWidget(m_zinTable);
    m_zinExtra = new QWidget(sExt);
    auto *xv = new QVBoxLayout(m_zinExtra);
    xv->setContentsMargins(0, 0, 0, 0);
    auto *plots = new QHBoxLayout();
    m_rPlot = new MiniPlot(m_zinExtra);
    m_rPlot->setLabels("f [MHz]", I18n::tr("cir_ex_plot_r"));
    m_lPlot = new MiniPlot(m_zinExtra);
    m_lPlot->setLabels("f [MHz]", I18n::tr("cir_ex_plot_l"));
    for (MiniPlot *p : { m_rPlot, m_lPlot }) {
        p->setXTickPow10(true);
        p->setMinimumSize(280, 170);
        plots->addWidget(p);
    }
    xv->addLayout(plots);
    auto *saveRow = new QHBoxLayout();
    m_saveSnp = new QPushButton(I18n::tr("cir_ex_snp"), m_zinExtra);
    connect(m_saveSnp, &QPushButton::clicked, this, [this] {
        const QString ext = QFileInfo(m_snpFile).suffix();
        saveResultFile(m_snpFile, QStringLiteral("Touchstone (*.%1)").arg(ext));
    });
    m_saveCir = new QPushButton(I18n::tr("cir_ex_cir"), m_zinExtra);
    connect(m_saveCir, &QPushButton::clicked, this, [this] {
        saveResultFile(m_runDir + QStringLiteral("/peec.cir"),
                       QStringLiteral("SPICE (*.cir)"));
    });
    saveRow->addWidget(m_saveSnp);
    saveRow->addWidget(m_saveCir);
    saveRow->addStretch(1);
    xv->addLayout(saveRow);
    m_zinExtra->setVisible(false);
    sExt->vbox()->addWidget(m_zinExtra);
    m_extractLog = new QPlainTextEdit(sExt);
    m_extractLog->setReadOnly(true);
    m_extractLog->setMaximumHeight(120);
    m_extractLog->setVisible(false);
    sExt->vbox()->addWidget(m_extractLog);
    v->addWidget(sExt);

    // FDTD連成 / Hand-off to FDTD
    auto *sHand = new SectionBox(I18n::tr("cir_handoff"), page);
    auto *hf = new QFormLayout();
    m_loadPort = new QComboBox(sHand);
    m_loadPort->setEnabled(false);
    connect(m_loadPort, &QComboBox::activated, this, &CircuitSolversTab::fitExtracted);
    hf->addRow(I18n::tr("cir_ld_port"), m_loadPort);
    auto *vals = new QHBoxLayout();
    const char *units[3] = { "R [Ω]", "L [nH]", "C [pF]" };
    for (int i = 0; i < 3; ++i) {
        vals->addWidget(new QLabel(units[i], sHand));
        vals->addWidget(m_loadRlc[i] = numEdit("", 80, sHand));
    }
    vals->addStretch(1);
    hf->addRow(I18n::tr("cir_ld_values"), vals);
    auto *pos = new QHBoxLayout();
    m_loadDir = new QComboBox(sHand);
    m_loadDir->addItems({ "X", "Y", "Z" });
    m_loadDir->setCurrentIndex(2);
    pos->addWidget(m_loadDir);
    for (int i = 0; i < 3; ++i) {
        pos->addWidget(new QLabel(QString(QChar('x' + i)), sHand));
        pos->addWidget(m_loadPos[i] = numEdit("0", 80, sHand));
    }
    auto *place = new QPushButton(I18n::tr("cir_ld_place"), sHand);
    connect(place, &QPushButton::clicked, this, &CircuitSolversTab::placeFdtdLoads);
    pos->addWidget(place);
    pos->addStretch(1);
    hf->addRow(I18n::tr("cir_ld_at"), pos);
    sHand->vbox()->addLayout(hf);
    m_loadFit = hintLabel(I18n::tr("cir_ld_nofit"), sHand);
    sHand->vbox()->addWidget(m_loadFit);
    m_loadStatus = new QLabel(sHand);
    m_loadStatus->setWordWrap(true);
    m_loadStatus->setVisible(false);
    sHand->vbox()->addWidget(m_loadStatus);
    sHand->vbox()->addWidget(hintLabel(I18n::tr("cir_handoff_hint"), sHand));
    sHand->vbox()->addWidget(check(I18n::tr("cir_handoff_sp"), false, sHand));
    v->addWidget(sHand);

    v->addStretch(1);
    return page;
}

// ── SPICE の実行 ───────────────────────────────────────────────────────────
QWidget *CircuitSolversTab::buildSpiceRun()
{
    auto *s = new SectionBox(I18n::tr("cir_spice"), this);
    s->vbox()->addWidget(hintLabel(I18n::tr("cir_sp_hint"), s));

    auto *engine = new QComboBox(s);
    engine->addItem(I18n::tr("cir_engine_ng"));
    engine->addItem(I18n::tr("cir_engine_xyce"));
    tabhelp::disableComboItems(engine, { 1 }, I18n::tr("cir_sp_xyce_why"));
    s->form()->addRow(I18n::tr("cir_engine"), engine);

    m_spInsert = check(I18n::tr("cir_spice_insert"), true, s);
    m_spCompare = check(I18n::tr("cir_sp_compare"), true, s);
    auto *optRow = new QHBoxLayout();
    optRow->addWidget(m_spInsert);
    optRow->addWidget(m_spCompare);
    optRow->addStretch(1);
    s->form()->addRow(optRow);
    m_spPeec = hintLabel(QString(), s);
    s->form()->addRow(m_spPeec);
    m_spPorts = new QTableWidget(0, 3, s);
    m_spPorts->setHorizontalHeaderLabels({ I18n::tr("cir_sp_port"), I18n::tr("cir_sp_plus"),
                                           I18n::tr("cir_sp_minus") });
    m_spPorts->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_spPorts->verticalHeader()->setVisible(false);
    m_spPorts->setMaximumHeight(130);
    s->form()->addRow(m_spPorts);

    auto edit = [&](QHBoxLayout *row, int i, const char *label, int width) {
        if (label) row->addWidget(new QLabel(I18n::tr(label), s));
        m_spEdit[i] = new QLineEdit(s);
        m_spEdit[i]->setMinimumWidth(width);
        row->addWidget(m_spEdit[i], i == 5 ? 1 : 0);
        connect(m_spEdit[i], &QLineEdit::editingFinished, this, &CircuitSolversTab::applySpice);
    };
    m_spTran = check(I18n::tr("cir_ana_tran"), true, s);
    auto *t = new QHBoxLayout();
    t->addWidget(m_spTran);
    edit(t, 0, "cir_sp_step", 60);
    edit(t, 1, "cir_sp_stop", 60);
    t->addStretch(1);
    s->form()->addRow(I18n::tr("cir_analysis"), t);
    m_spAc = check(I18n::tr("cir_ana_ac"), true, s);
    auto *a = new QHBoxLayout();
    a->addWidget(m_spAc);
    edit(a, 2, "cir_sp_pts", 40);
    edit(a, 3, nullptr, 60);
    a->addWidget(new QLabel(QStringLiteral("〜"), s));
    edit(a, 4, nullptr, 60);
    a->addWidget(new QLabel(QStringLiteral("Hz"), s));
    a->addStretch(1);
    s->form()->addRow(QString(), a);
    auto *p = new QHBoxLayout();
    edit(p, 5, nullptr, 200);
    s->form()->addRow(I18n::tr("cir_sp_probe"), p);
    for (QCheckBox *c : { m_spInsert, m_spCompare, m_spTran, m_spAc })
        connect(c, &QCheckBox::toggled, this, &CircuitSolversTab::applySpice);

    auto *runRow = new QHBoxLayout();
    m_spRun = new QPushButton(I18n::tr("cir_run_spice"), s);
    connect(m_spRun, &QPushButton::clicked, this, &CircuitSolversTab::runSpice);
    m_spStop = new QPushButton(I18n::tr("cir_ex_stop"), s);
    m_spStop->setVisible(false);
    connect(m_spStop, &QPushButton::clicked, this, [this] {
        m_spQueue.clear();
        m_spDone.clear();
        if (m_spProc) m_spProc->kill();
    });
    auto *write = new QPushButton(I18n::tr("cir_sp_write"), s);
    connect(write, &QPushButton::clicked, this, [this] {
        const SpiceDeck d = spiceDeck(m_spInsert->isChecked() ? PeecInsert::Extracted
                                                              : PeecInsert::None,
                                      QStringLiteral("spice"));
        m_spStatus->setVisible(true);
        if (d.text.isEmpty()) { m_spStatus->setText(QStringLiteral("⚠ ") + d.reason); return; }
        const QString to = QFileDialog::getSaveFileName(
            this, QString(), QFileInfo(m_p->circuitSpice().netlist).absolutePath()
                                 + QStringLiteral("/with_parasitics.cir"),
            QStringLiteral("SPICE (*.cir)"));
        if (to.isEmpty()) return;
        QSaveFile f(to);
        const bool ok = f.open(QIODevice::WriteOnly) && f.write(d.text.toUtf8()) >= 0 && f.commit();
        m_spStatus->setText(ok ? I18n::tr("cir_ex_saved").arg(QDir::toNativeSeparators(to))
                               : I18n::tr("cir_ex_nosave").arg(f.errorString()));
    });
    runRow->addWidget(m_spRun);
    runRow->addWidget(m_spStop);
    runRow->addWidget(write);
    runRow->addStretch(1);
    s->vbox()->addLayout(runRow);
    m_spStatus = new QLabel(s);
    m_spStatus->setWordWrap(true);
    m_spStatus->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_spStatus->setVisible(false);
    s->vbox()->addWidget(m_spStatus);

    m_spTable = new QTableWidget(0, 6, s);
    m_spTable->setHorizontalHeaderLabels({ I18n::tr("cir_sp_c_node"), I18n::tr("cir_sp_c_case"),
        I18n::tr("cir_sp_c_max"), I18n::tr("cir_sp_c_min"), I18n::tr("cir_sp_c_ac"),
        I18n::tr("cir_sp_c_acf") });
    m_spTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_spTable->verticalHeader()->setVisible(false);
    m_spTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_spTable->setMinimumHeight(140);
    m_spTable->setVisible(false);
    s->vbox()->addWidget(m_spTable);
    m_spTranPlot = new MiniPlot(s);
    m_spAcPlot = new MiniPlot(s);
    m_spAcPlot->setLabels("f [Hz]", "20log10|V| [dBV]");
    m_spAcPlot->setXTickPow10(true);
    for (MiniPlot *q : { m_spTranPlot, m_spAcPlot }) {
        q->setMinimumSize(340, 200);
        q->setVisible(false);
        s->vbox()->addWidget(q);
    }
    return s;
}

QString CircuitSolversTab::circuitRunDir() const
{
    // プロジェクトの隣 (無題ならテンポラリ)
    return m_p->filePath().isEmpty()
        ? scratchDir() + QStringLiteral("/circuit")
        : QFileInfo(m_p->filePath()).path() + QStringLiteral("/circuit_run");
}

void CircuitSolversTab::refreshSpice()
{
    const CircuitSpice c = m_p->circuitSpice();
    const bool prev = m_updating;
    m_updating = true;
    const QString shown = m_netFile->text().trimmed();    // 入力の途中を書き換えない
    if ((shown.isEmpty() ? QString()
         : QFileInfo(QDir::fromNativeSeparators(shown)).absoluteFilePath()) != c.netlist)
        m_netFile->setText(QDir::toNativeSeparators(c.netlist));
    m_spInsert->setChecked(c.insert);
    m_spCompare->setChecked(c.compare);
    m_spCompare->setEnabled(c.insert);
    m_spTran->setChecked(c.tran);
    m_spAc->setChecked(c.ac);
    const QString v[6] = { c.tstep, c.tstop, c.acPoints, c.f0, c.f1, c.probes };
    for (int i = 0; i < 6; ++i) m_spEdit[i]->setText(v[i]);

    // 等価回路は前に抽出したものも使える。いつのものかを見せる
    const QFileInfo fi(circuitRunDir() + QStringLiteral("/peec.cir"));
    QFile f(fi.filePath());
    const PeecCircuit pc = f.open(QIODevice::ReadOnly)
        ? SpiceDeckIO::parsePeec(QString::fromUtf8(f.readAll())) : PeecCircuit();
    m_spPeec->setText(pc.valid()
        ? I18n::tr("cir_sp_peec").arg(QLocale().toString(fi.lastModified(), QLocale::ShortFormat))
              .arg(pc.ports.size())
        : I18n::tr("cir_sp_nopeec"));
    m_spPeec->setVisible(c.insert);
    m_spPorts->setVisible(c.insert && pc.valid());
    QStringList nodes;
    QFile net(c.netlist);
    if (!c.netlist.isEmpty() && net.open(QIODevice::ReadOnly))
        nodes = SpiceDeckIO::inspect(QString::fromUtf8(net.readAll())).nodes;
    nodes.prepend(QStringLiteral("0"));
    nodes.prepend(QString());
    m_spPorts->setRowCount(0);
    for (int i = 0; i < pc.ports.size(); ++i) {
        m_spPorts->insertRow(i);
        auto *no = new QTableWidgetItem(QString::number(i + 1));
        no->setFlags(Qt::ItemIsEnabled);
        m_spPorts->setItem(i, 0, no);
        for (int k = 0; k < 2; ++k) {
            auto *box = new QComboBox(m_spPorts);
            box->addItems(nodes);
            const QString want = k ? c.connections.value(i).second : c.connections.value(i).first;
            if (box->findText(want) < 0) box->addItem(want);   // 消えた節点も黙って替えない
            box->setCurrentText(want);
            connect(box, &QComboBox::activated, this, &CircuitSolversTab::applySpice);
            m_spPorts->setCellWidget(i, 1 + k, box);
        }
    }
    m_updating = prev;
}

void CircuitSolversTab::applySpice()
{
    if (m_updating) return;
    CircuitSpice &c = m_p->circuitSpice();
    c.insert = m_spInsert->isChecked();
    c.compare = m_spCompare->isChecked();
    c.tran = m_spTran->isChecked();
    c.ac = m_spAc->isChecked();
    QString *v[6] = { &c.tstep, &c.tstop, &c.acPoints, &c.f0, &c.f1, &c.probes };
    for (int i = 0; i < 6; ++i) *v[i] = m_spEdit[i]->text().trimmed();
    // 等価回路がまだ無いときは表も空。保存してある接続は残す
    for (int i = 0; i < m_spPorts->rowCount(); ++i) {
        while (c.connections.size() <= i) c.connections.push_back({});
        auto text = [&](int col) {
            return qobject_cast<QComboBox *>(m_spPorts->cellWidget(i, col))->currentText();
        };
        c.connections[i] = { text(1), text(2) };
    }
    m_spCompare->setEnabled(c.insert);
    m_spPeec->setVisible(c.insert);
    m_spPorts->setVisible(c.insert && m_spPorts->rowCount() > 0);
    if (!c.netlist.isEmpty()) m_p->touch();
}

SpiceDeck CircuitSolversTab::spiceDeck(PeecInsert insert, const QString &out)
{
    const CircuitSpice &c = m_p->circuitSpice();
    SpiceDeck d;
    QFile net(c.netlist);
    if (c.netlist.isEmpty() || !net.open(QIODevice::ReadOnly)) {
        d.reason = c.netlist.isEmpty() ? I18n::tr("cir_sp_nonet")
            : I18n::tr("cir_net_fail").arg(QDir::toNativeSeparators(c.netlist), net.errorString());
        return d;
    }
    PeecCircuit pc;
    if (insert != PeecInsert::None) {
        QFile f(circuitRunDir() + QStringLiteral("/peec.cir"));
        if (f.open(QIODevice::ReadOnly))
            pc = SpiceDeckIO::parsePeec(QString::fromUtf8(f.readAll()));
        if (!pc.valid()) { d.reason = I18n::tr("cir_sp_nopeec"); return d; }
    }
    SpiceRunOptions o;
    o.tran = c.tran; o.ac = c.ac;
    o.tstep = c.tstep; o.tstop = c.tstop;
    o.acPoints = c.acPoints; o.f0 = c.f0; o.f1 = c.f1;
    static const QRegularExpression sep(QStringLiteral("[\\s,]+"));
    o.probes = c.probes.split(sep, Qt::SkipEmptyParts);
    return SpiceDeckIO::build(QString::fromUtf8(net.readAll()),
                              QFileInfo(c.netlist).absolutePath(), pc, c.connections, insert, o, out);
}

void CircuitSolversTab::runSpice()
{
    applySpice();
    m_spStatus->setVisible(true);
    m_spTable->setVisible(false);
    m_spTranPlot->setVisible(false);
    m_spAcPlot->setVisible(false);
    const CircuitSpice &c = m_p->circuitSpice();
    const QStringList where = qEnvironmentVariableIsEmpty("NGSPICE_HOME") ? QStringList()
        : QStringList{ qEnvironmentVariable("NGSPICE_HOME"),
                       qEnvironmentVariable("NGSPICE_HOME") + QStringLiteral("/bin") };
    QString bin;
    // Windows の ngspice.exe は画面を開くので、コンソール版を先に探す
    for (const char *n : { "ngspice_con", "ngspice" }) {
        if (bin.isEmpty() && !where.isEmpty())
            bin = QStandardPaths::findExecutable(QLatin1String(n), where);
        if (bin.isEmpty()) bin = QStandardPaths::findExecutable(QLatin1String(n));
    }
    if (bin.isEmpty()) { m_spStatus->setText(I18n::tr("cir_sp_nobin")); return; }

    m_spDir = circuitRunDir();
    if (!m_spLock.acquire(m_spDir, QStringLiteral("-spice"))) {
        m_spStatus->setText(I18n::tr("run_dir_busy").arg(QDir::toNativeSeparators(m_spDir)));
        return;
    }
    m_spQueue.clear();
    m_spDone.clear();
    struct Case { PeecInsert insert; const char *name; };
    QVector<Case> cases;
    if (c.insert) cases << Case{ PeecInsert::Extracted, "spice_with" };
    if (!c.insert || c.compare)
        cases << Case{ c.insert ? PeecInsert::Ideal : PeecInsert::None, "spice_without" };
    // 前回の結果を今回のものとして読まない
    for (const char *n : { "spice_with", "spice_without" })
        for (const char *e : { "_tran.dat", "_ac.dat", ".log", ".cir" })
            QFile::remove(m_spDir + '/' + QLatin1String(n) + QLatin1String(e));
    QStringList warnings;
    for (const Case &k : cases) {
        const SpiceDeck d = spiceDeck(k.insert, QLatin1String(k.name));
        QFile f(m_spDir + '/' + QLatin1String(k.name) + QStringLiteral(".cir"));
        if (d.text.isEmpty()) {
            m_spLock.release();
            m_spStatus->setText(QStringLiteral("⚠ ") + d.reason);
            return;
        }
        if (!f.open(QIODevice::WriteOnly) || f.write(d.text.toUtf8()) < 0) {
            m_spLock.release();
            m_spStatus->setText(I18n::tr("cir_ex_nowrite").arg(f.errorString()));
            return;
        }
        warnings = d.warnings;
        m_spQueue << QLatin1String(k.name);
    }
    static const QRegularExpression sep(QStringLiteral("[\\s,]+"));
    m_spProbes = c.probes.split(sep, Qt::SkipEmptyParts);
    m_spStatus->setProperty("warnings", warnings.isEmpty()
        ? QString() : QStringLiteral("\n⚠ ") + warnings.join(QStringLiteral("\n⚠ ")));
    if (!m_spProc) {
        m_spProc = new QProcess(this);
        m_spProc->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_spProc, qOverload<int, QProcess::ExitStatus>(&QProcess::finished), this, [this] {
            m_spProc->readAll();
            if (m_spQueue.isEmpty()) {             // 中止した
                m_spLock.release();
                m_spRun->setEnabled(true);
                m_spStop->setVisible(false);
                m_spStatus->setText(I18n::tr("cir_sp_stopped"));
                return;
            }
            m_spDone << m_spQueue.takeFirst();
            if (!m_spQueue.isEmpty()) { startSpice(); return; }
            showSpice();
            m_spLock.release();
        });
        connect(m_spProc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) return;
            m_spRun->setEnabled(true);
            m_spStop->setVisible(false);
            m_spLock.release();
            m_spStatus->setText(I18n::tr("cir_ex_nostart").arg(m_spProc->errorString()));
        });
    }
    m_spRun->setEnabled(false);
    m_spStop->setVisible(true);
    m_spStatus->setText(I18n::tr("cir_sp_running"));
    m_spProc->setProgram(bin);
    m_spProc->setWorkingDirectory(m_spDir);
    startSpice();
}

void CircuitSolversTab::startSpice()
{
    const QString n = m_spQueue.first();
    // -n: 作業フォルダや利用者の .spiceinit (これもコマンド) を読まない
    m_spProc->setArguments({ "-n", "-b", "-o", n + QStringLiteral(".log"),
                             n + QStringLiteral(".cir") });
    m_spProc->start();
}

void CircuitSolversTab::showSpice()
{
    m_spRun->setEnabled(true);
    m_spStop->setVisible(false);
    const CircuitSpice &c = m_p->circuitSpice();
    static const QColor colors[] = { QColor("#0078D4"), QColor("#D83B01"), QColor("#107C10"),
                                     QColor("#8764B8"), QColor("#C19C00"), QColor("#038387") };
    auto read = [&](const QString &name, int cols) {
        QFile f(m_spDir + '/' + name);
        return f.open(QIODevice::ReadOnly)
            ? SpiceDeckIO::readTable(QString::fromUtf8(f.readAll()), cols)
            : QVector<QVector<double>>();
    };
    QVector<MiniSeries> tran, ac;
    QString failed;
    const int np = int(m_spProbes.size());
    double tmax = 0;
    m_spTable->setRowCount(0);
    for (const QString &name : m_spDone) {
        const auto t = c.tran ? read(name + QStringLiteral("_tran.dat"), 1 + np)
                              : QVector<QVector<double>>();
        const auto a = c.ac ? read(name + QStringLiteral("_ac.dat"), 1 + 2 * np)
                            : QVector<QVector<double>>();
        if ((c.tran && t.isEmpty()) || (c.ac && a.isEmpty())) {
            QFile log(m_spDir + '/' + name + QStringLiteral(".log"));
            QStringList why;
            if (log.open(QIODevice::ReadOnly))
                for (const QString &l : QString::fromUtf8(log.readAll()).split('\n'))
                    if (!l.trimmed().isEmpty() && !l.startsWith('*')) why << l.trimmed();
            // 原因の行に決まった書式は無いので、ログの末尾をそのまま見せる
            failed = why.mid(qMax(0, int(why.size()) - 10)).join('\n') + QStringLiteral("\n")
                     + QDir::toNativeSeparators(log.fileName());
        }
        const bool with = name == QLatin1String("spice_with");
        const QString label = c.insert ? I18n::tr(with ? "cir_sp_with" : "cir_sp_without") : QString();
        if (!t.isEmpty()) tmax = t.last()[0];
        for (int i = 0; i < np; ++i) {
            MiniSeries st, sa;
            st.color = sa.color = c.insert && !with ? colors[i % 6].lighter(160) : colors[i % 6];
            st.dashed = sa.dashed = c.insert && !with;
            st.label = sa.label = (m_spProbes[i] + QLatin1Char(' ') + label).trimmed();
            double hi = -1e300, lo = 1e300, peak = -1e300, at = 0;
            for (const auto &row : t) {
                st.pts << QPointF(row[0], row[1 + i]);
                hi = qMax(hi, row[1 + i]);
                lo = qMin(lo, row[1 + i]);
            }
            for (const auto &row : a) {
                const double m = std::hypot(row[1 + 2 * i], row[2 + 2 * i]);
                if (!(row[0] > 0) || !(m > 0)) continue;    // AC 源が無いと 0 V
                const double db = 20 * std::log10(m);
                sa.pts << QPointF(std::log10(row[0]), db);
                if (db > peak) { peak = db; at = row[0]; }
            }
            const int r = m_spTable->rowCount();
            m_spTable->insertRow(r);
            auto num = [](bool ok, double v) {
                return ok ? QString::number(v, 'g', 5) : QStringLiteral("—");
            };
            const QString cells[6] = { m_spProbes[i], label.isEmpty() ? QStringLiteral("—") : label,
                num(!t.isEmpty(), hi), num(!t.isEmpty(), lo), num(!sa.pts.isEmpty(), peak),
                num(!sa.pts.isEmpty(), at) };
            for (int k = 0; k < 6; ++k) m_spTable->setItem(r, k, new QTableWidgetItem(cells[k]));
            if (!st.pts.isEmpty()) tran << st;
            if (!sa.pts.isEmpty()) ac << sa;
        }
    }
    const double unit = tmax < 1e-6 ? 1e9 : tmax < 1e-3 ? 1e6 : tmax < 1 ? 1e3 : 1;
    for (MiniSeries &q : tran)
        for (QPointF &pt : q.pts) pt.setX(pt.x() * unit);
    m_spTranPlot->setLabels(unit == 1e9 ? "t [ns]" : unit == 1e6 ? "t [µs]"
                            : unit == 1e3 ? "t [ms]" : "t [s]", "V [V]");
    // 凡例は左上に重なるので、上を空ける
    auto fit = [](MiniPlot *plot, const QVector<MiniSeries> &series) {
        double lo = 1e300, hi = -1e300;
        for (const MiniSeries &q : series)
            for (const QPointF &pt : q.pts) { lo = qMin(lo, pt.y()); hi = qMax(hi, pt.y()); }
        const double span = qMax(hi - lo, 1e-3 * qMax(1.0, qAbs(hi)));
        if (hi >= lo) plot->setYRange(lo - 0.05 * span, hi + 0.25 * span);
        plot->setSeries(series);
    };
    fit(m_spTranPlot, tran);
    fit(m_spAcPlot, ac);
    m_spTranPlot->setVisible(!tran.isEmpty());
    m_spAcPlot->setVisible(!ac.isEmpty());
    m_spTable->setVisible(failed.isEmpty() && m_spTable->rowCount() > 0);
    m_spStatus->setText((failed.isEmpty()
        ? I18n::tr("cir_sp_done").arg(QDir::toNativeSeparators(m_spDir))
        : I18n::tr("cir_sp_failed").arg(failed)) + m_spStatus->property("warnings").toString());
}

// ── SPICE 共シミュレーション ────────────────────────────────────────────────
QWidget *CircuitSolversTab::buildSpicePage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    // ── ネットリスト取込 (実配線) ───────────────────────────────────────
    // 外部の回路図から出した .cir/.sp を読み、R/L/C を .ofd の load 行として
    // プロジェクトへ入れる。配置 (方向・座標) はネットリストに無いので
    // 利用者が表で与える (GUI が座標を捏造しない — 絶対規則 5)。
    auto *sn = new SectionBox(I18n::tr("cir_net_section"), page);
    sn->vbox()->addWidget(hintLabel(I18n::tr("cir_net_hint"), sn));
    auto *netRow = new QHBoxLayout();
    m_netFile = new QLineEdit(sn);
    m_netFile->setPlaceholderText(QStringLiteral("circuit.cir"));
    netRow->addWidget(m_netFile, 1);
    auto *netBrowse = new QPushButton(I18n::tr("cir_browse"), sn);
    connect(netBrowse, &QPushButton::clicked,
            this, &CircuitSolversTab::browseNetlist);
    netRow->addWidget(netBrowse);
    sn->form()->addRow(I18n::tr("cir_netlist"), netRow);
    connect(m_netFile, &QLineEdit::textChanged,
            this, [this](const QString &t) {
        const QString path = t.trimmed().isEmpty() ? QString()
            : QFileInfo(QDir::fromNativeSeparators(t.trimmed())).absoluteFilePath();
        loadNetlist(path);
        if (m_updating) return;                // 保存してある設定を戻しているだけ
        CircuitSpice &c = m_p->circuitSpice();
        c.netlist = path;
        QFile f(path);
        if (!path.isEmpty() && f.open(QIODevice::ReadOnly)) {
            // 回路に書いてある解析の値を使う
            const SpiceCircuitInfo i = SpiceDeckIO::inspect(QString::fromUtf8(f.readAll()));
            if (i.cards.tran || i.cards.ac) { c.tran = i.cards.tran; c.ac = i.cards.ac; }
            if (i.cards.tran) { c.tstep = i.cards.tstep; c.tstop = i.cards.tstop; }
            if (i.cards.ac) {
                c.acPoints = i.cards.acPoints;
                c.f0 = i.cards.f0;
                c.f1 = i.cards.f1;
            }
            if (c.probes.isEmpty()) c.probes = i.nodes.mid(0, 4).join(QLatin1Char(' '));
        }
        refreshSpice();
        m_p->touch();
    });

    m_netStatus = hintLabel(QString(), sn);
    sn->vbox()->addWidget(m_netStatus);
    m_netTable = new QTableWidget(0, 9, sn);
    m_netTable->setHorizontalHeaderLabels(
        { QString(), I18n::tr("cir_net_col_name"), I18n::tr("cir_net_col_kind"),
          I18n::tr("cir_net_col_nodes"), I18n::tr("cir_net_col_value"),
          I18n::tr("cir_net_col_dir"), QStringLiteral("x [m]"),
          QStringLiteral("y [m]"), QStringLiteral("z [m]") });
    m_netTable->horizontalHeader()->setStretchLastSection(true);
    m_netTable->verticalHeader()->setVisible(false);
    m_netTable->setMinimumHeight(160);
    m_netTable->setVisible(false);
    sn->vbox()->addWidget(m_netTable);

    auto *addRow = new QHBoxLayout();
    m_netAdd = new QPushButton(I18n::tr("cir_net_add"), sn);
    m_netAdd->setEnabled(false);
    connect(m_netAdd, &QPushButton::clicked,
            this, &CircuitSolversTab::addNetlistLoads);
    addRow->addWidget(m_netAdd);
    addRow->addStretch(1);
    sn->vbox()->addLayout(addRow);
    sn->vbox()->addWidget(hintLabel(I18n::tr("cir_net_caveat"), sn));
    v->addWidget(sn);

    v->addWidget(buildSpiceRun());

    v->addStretch(1);
    return page;
}

// ── 基板 (KiCad / Gerber) の取込 ─────────────────────────────────────────────
bool CircuitSolversTab::loadBoard(const QStringList &chosen)
{
    QStringList paths;
    for (const QString &p : chosen) paths << QFileInfo(p).absoluteFilePath();
    m_boardStale = false;
    if (!readBoard(paths)) return false;
    CircuitBoard &b = m_p->circuitBoard();
    // 同じ基板の読み直し (KiCad で直したあとなど) なら、端子の表を残す
    const bool same = b.files == paths || (b.files.size() == 1 && paths.size() == 1
        && QFileInfo(b.files.first()).fileName() == QFileInfo(paths.first()).fileName());
    b.files = paths;
    if (!same) b.terminals.clear();
    b.thick_mm = m_boardThick->text().toDouble();
    b.copper_um = m_boardCopper->text().toDouble();
    b.epsr = m_boardEpsr->text().toDouble();
    b.tand = m_boardTand->text().toDouble();
    if (b.terminals.isEmpty() && m_board.pads.size() > 1) b.terminals.push_back({});
    restoreBoard();
    m_p->touch();
    return true;
}

void CircuitSolversTab::showEvent(QShowEvent *e)
{
    QScrollArea::showEvent(e);
    // 基板は大きいことがあるので、プロジェクトを開いた時ではなくここで読む
    if (m_boardStale) restoreBoard();
}

void CircuitSolversTab::restoreBoard()
{
    const CircuitBoard b = m_p->circuitBoard();
    if (m_boardStale) {
        m_boardStale = false;
        m_boardThick->setText(QString::number(b.thick_mm));
        m_boardCopper->setText(QString::number(b.copper_um));
        m_boardEpsr->setText(QString::number(b.epsr));
        m_boardTand->setText(QString::number(b.tand));
        if (!readBoard(b.files)) {
            if (!b.files.isEmpty())
                m_boardStatus->setText(I18n::tr("cir_board_gone").arg(m_boardStatus->text()));
            return;
        }
    }
    const bool prev = m_updating;
    m_updating = true;                     // 表を作る途中を記録しない
    m_boardPairs->setRowCount(0);
    QStringList missing;
    for (const BoardTerminal &t : b.terminals) {
        addBoardTerminal(t.kind ? PcbTerminalPair::Resistor : PcbTerminalPair::Port,
                         t.a, t.b, t.ohm);
        for (const QString &n : { t.a, t.b })
            if (!n.isEmpty()
                && std::none_of(m_board.pads.begin(), m_board.pads.end(),
                                [&](const PcbPad &p) { return p.name == n; }))
                missing << n;
    }
    m_updating = prev;
    m_boardPeecStatus->setVisible(!missing.isEmpty());
    m_boardPeecStatus->setText(I18n::tr("cir_bp_missing").arg(missing.join(QStringLiteral(", "))));
}

void CircuitSolversTab::storeTerminals()
{
    if (m_updating || m_boardPaths.isEmpty()) return;
    QVector<BoardTerminal> t;
    for (int r = 0; r < m_boardPairs->rowCount(); ++r) {
        auto combo = [&](int c) {
            return qobject_cast<QComboBox *>(m_boardPairs->cellWidget(r, c));
        };
        const QTableWidgetItem *ohm = m_boardPairs->item(r, 3);
        if (!combo(0) || !combo(1) || !combo(2) || !ohm) return;   // 行を作る途中
        t.push_back({ combo(0)->currentIndex(), combo(1)->currentData().toString(),
                      combo(2)->currentData().toString(), ohm->text().toDouble() });
    }
    if (t == m_p->circuitBoard().terminals) return;
    m_p->circuitBoard().terminals = t;
    m_p->touch();
}

// 読むだけ。空のときは画面を空に戻す
bool CircuitSolversTab::readBoard(const QStringList &paths)
{
    m_boardPaths = paths;
    m_board = PcbBoard();
    m_boardNets->clear();
    m_boardNets->setVisible(false);
    m_boardAdd->setEnabled(false);
    m_boardResult->setVisible(false);
    m_boardPairs->setRowCount(0);
    m_boardPeec->setVisible(false);
    m_boardPeecStatus->setVisible(false);
    m_boardStatus->setVisible(!paths.isEmpty());
    if (paths.isEmpty()) {
        m_boardFile->clear();
        m_boardFile->setToolTip(QString());
        m_boardStack->setVisible(false);
        return false;
    }
    const QString name = paths.size() == 1
        ? QFileInfo(paths.first()).fileName()
        : QStringLiteral("%1 (+%2)").arg(QFileInfo(paths.value(0)).fileName())
              .arg(paths.size() - 1);
    m_boardFile->setText(name);
    m_boardFile->setToolTip(paths.join(QLatin1Char('\n')));

    int kicad = 0;
    for (const QString &p : paths)
        kicad += p.endsWith(QLatin1String(".kicad_pcb"), Qt::CaseInsensitive);
    m_boardStack->setVisible(!kicad);
    QString err;
    bool ok = false;
    if (kicad && paths.size() > 1) {
        err = I18n::tr("cir_board_mix");
    } else if (kicad) {
        ok = KicadPcb::load(paths.first(), m_board, &err);
    } else {
        ok = GerberIO::loadSet(paths, m_boardThick->text().toDouble() * 1e-3,
                               m_boardCopper->text().toDouble() * 1e-6,
                               qMax(1.0, m_boardEpsr->text().toDouble()),
                               qMax(0.0, m_boardTand->text().toDouble()), m_board, &err);
    }
    if (!ok) {
        m_board = PcbBoard();
        m_boardStatus->setText(I18n::tr("cir_board_fail").arg(name, err));
        return false;
    }
    QString msg = I18n::tr("cir_board_ok").arg(name).arg(m_board.copper.size())
                      .arg(m_board.totalThickness() * 1e3, 0, 'g', 4)
                      .arg(m_board.shapes.size()).arg(m_board.vias.size());
    if (!m_board.outline.isEmpty()) {
        double x0 = 1e9, x1 = -1e9, y0 = 1e9, y1 = -1e9;
        for (const QPointF &q : m_board.outline.first()) {
            x0 = qMin(x0, q.x()); x1 = qMax(x1, q.x());
            y0 = qMin(y0, q.y()); y1 = qMax(y1, q.y());
        }
        msg += I18n::tr("cir_board_size").arg((x1 - x0) * 1e3, 0, 'f', 2)
                   .arg((y1 - y0) * 1e3, 0, 'f', 2);
    }
    for (const QString &w : m_board.warnings) msg += QStringLiteral("\n⚠ ") + w;
    m_boardStatus->setText(msg);

    QMap<QString, int> nets;
    for (const PcbShape &s : m_board.shapes) ++nets[s.net];
    for (const PcbVia &q : m_board.vias) nets[q.net] += 0;
    for (auto it = nets.cbegin(); it != nets.cend(); ++it) {
        auto *item = new QListWidgetItem(
            QStringLiteral("%1  (%2)")
                .arg(it.key().isEmpty() ? I18n::tr("cir_board_nonet") : it.key())
                .arg(it.value()), m_boardNets);
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable
                       | Qt::ItemIsUserCheckable);
        item->setCheckState(Qt::Checked);
        item->setData(Qt::UserRole, it.key());
    }
    m_boardNets->setVisible(nets.size() > 0);
    m_boardAdd->setEnabled(nets.size() > 0);
    // Gerber には部品の端子が無いので、直接抽出は出さない
    m_boardPeec->setVisible(m_board.pads.size() > 1);
    return true;
}

void CircuitSolversTab::addBoardTerminal(PcbTerminalPair::Kind kind, const QString &padA,
                                         const QString &padB, double ohm)
{
    const int r = m_boardPairs->rowCount();
    m_boardPairs->insertRow(r);
    auto *k = new QComboBox(m_boardPairs);
    k->addItem(I18n::tr("cir_bp_port"));
    k->addItem(I18n::tr("cir_bp_res"));
    k->setCurrentIndex(kind == PcbTerminalPair::Port ? 0 : 1);
    m_boardPairs->setCellWidget(r, 0, k);
    QVector<const PcbPad *> pads;
    for (const PcbPad &p : m_board.pads) pads << &p;
    QCollator natural;                  // U1.2 を U1.10 の前に
    natural.setNumericMode(true);
    std::stable_sort(pads.begin(), pads.end(), [&](const PcbPad *a, const PcbPad *b) {
        return natural.compare(a->name, b->name) < 0;
    });
    for (int c = 0; c < 2; ++c) {
        auto *b = new QComboBox(m_boardPairs);
        b->addItem(QStringLiteral("—"), QString());
        for (const PcbPad *p : pads)
            b->addItem(p->net.isEmpty() ? p->name : p->name + "  (" + p->net + ")", p->name);
        const QString want = c ? padB : padA;
        int at = b->findData(want);
        if (at < 0) {                   // 基板から消えた端子も、勝手に別の物にしない
            b->addItem(QStringLiteral("⚠ ") + want, want);
            at = b->count() - 1;
        }
        b->setCurrentIndex(at);
        connect(b, qOverload<int>(&QComboBox::currentIndexChanged), this,
                &CircuitSolversTab::storeTerminals);
        m_boardPairs->setCellWidget(r, 1 + c, b);
    }
    m_boardPairs->setItem(r, 3, new QTableWidgetItem(QString::number(ohm)));
    // ポートと抵抗で既定値が違うので、触っていなければ入れ替える
    connect(k, qOverload<int>(&QComboBox::currentIndexChanged), this, [this, k](int now) {
        for (int i = 0; i < m_boardPairs->rowCount(); ++i)
            if (m_boardPairs->cellWidget(i, 0) == k) {
                QTableWidgetItem *it = m_boardPairs->item(i, 3);
                if (it->text() == (now ? "50" : "0")) it->setText(now ? "0" : "50");
            }
        storeTerminals();
    });
}

PcbPeecInput CircuitSolversTab::boardPeecInput() const
{
    QVector<PcbTerminalPair> pairs;
    PcbPeecOptions o;
    for (int r = 0; r < m_boardPairs->rowCount(); ++r) {
        auto combo = [&](int c) {
            return static_cast<QComboBox *>(m_boardPairs->cellWidget(r, c));
        };
        PcbTerminalPair p;
        p.kind = combo(0)->currentIndex() ? PcbTerminalPair::Resistor : PcbTerminalPair::Port;
        p.a = combo(1)->currentData().toString();
        p.b = combo(2)->currentData().toString();
        bool ok = false;
        p.ohm = m_boardPairs->item(r, 3)->text().toDouble(&ok);
        if (!ok || p.ohm < 0 || (p.kind == PcbTerminalPair::Port && p.ohm <= 0)) {
            PcbPeecInput bad;
            bad.reason = QStringLiteral("%1 行目の Z0 / 抵抗が正しくありません").arg(r + 1);
            return bad;
        }
        pairs << p;
        for (const PcbPad &q : m_board.pads)
            if ((q.name == p.a || q.name == p.b) && !o.nets.contains(q.net)) o.nets << q.net;
    }
    const CircuitOpts &c = m_p->circuit();
    o.mesh_m = qMax(1e-6, c.peecMesh_mm * 1e-3);
    o.sigma = c.peecSigma_Spm;
    o.capacitance = c.peecCapacitance;
    o.skinEffect = c.peecSkinEffect;
    o.retardation = c.peecRetardation;
    o.fmin_Hz = c.fmin_Hz;
    o.fmax_Hz = c.fmax_Hz;
    o.fdiv = c.fdiv;
    o.logSweep = c.fLog;
    o.spice = c.peecSpice;
    return pcbToPeec(m_board, pairs, o);
}

void CircuitSolversTab::runBoardExtraction()
{
    m_boardPeecStatus->setVisible(true);
    if (m_proc && m_proc->state() != QProcess::NotRunning) {
        m_boardPeecStatus->setText(I18n::tr("cir_ex_busy"));
        return;
    }
    const PcbPeecInput in = boardPeecInput();
    if (in.text.isEmpty()) {
        m_boardPeecStatus->setText(I18n::tr("cir_bp_none").arg(in.reason));
        return;
    }
    m_boardPeecStatus->setVisible(false);
    m_solver->setCurrentIndex(0);
    m_tabs->setCurrentIndex(1);             // 結果は「抽出設定」に出る
    startExtraction(0, in.text, QStringLiteral("board"), in.bars + in.wires, in.ports,
                    in.warnings);
}

void CircuitSolversTab::addBoardGeometry()
{
    m_boardResult->setVisible(true);
    PcbConvertOptions o;
    for (int i = 0; i < m_boardNets->count(); ++i)
        if (m_boardNets->item(i)->checkState() == Qt::Checked)
            o.nets << m_boardNets->item(i)->data(Qt::UserRole).toString();
    if (o.nets.isEmpty()) {
        m_boardResult->setText(I18n::tr("cir_board_nocheck"));
        return;
    }
    o.step_m = qMax(1e-3, m_boardStep->text().toDouble()) * 1e-3;
    o.flatCopper = m_boardFlat->isChecked();
    o.dielectric = m_boardDiel->isChecked();
    o.vias = m_boardVias->isChecked();
    o.freq_Hz = 0.5 * (m_p->general().f1min + m_p->general().f1max);
    o.firstMaterialId = 2 + m_p->materials().size();
    const PcbGeometry g = pcbToGeometry(m_board, o);
    if (!g.error.isEmpty()) {
        m_boardResult->setText(I18n::tr("cir_board_none").arg(g.error));
        return;
    }
    for (const Material &m : g.materials) m_p->materials().push_back(m);
    for (const Geometry &u : g.units) m_p->geometries().push_back(u);
    if (!g.materials.isEmpty()) emit m_p->materialsEdited();
    m_p->touch();
    QString msg = I18n::tr("cir_board_added").arg(g.copperBoxes).arg(g.viaBoxes)
                      .arg(g.dielectricBoxes).arg(g.slanted).arg(o.step_m * 1e3);
    bool lossy = false;
    for (const Material &m : g.materials) lossy = lossy || m.esgm > 0;
    if (lossy) msg += I18n::tr("cir_board_loss").arg(o.freq_Hz * 1e-9);
    m_boardResult->setText(msg);
}

// ── SPICE ネットリストの取込 ────────────────────────────────────────────────
// ── SPICE サブサーキット書出 ────────────────────────────────────────────────
// 上の集中定数モデル (直列/並列 + R/L/C) をそのまま 2 端子の .subckt にする。
// 抽出が出すのはこの 3 値だけなので、それ以上を「それらしく」書き足さない。
void CircuitSolversTab::exportSpiceSubckt()
{
    SpiceSubckt sub;
    sub.name = QStringLiteral("EXTRACTED");
    sub.series = (m_rlcTopology && m_rlcTopology->currentIndex() == 0);
    bool ok = false;
    if (m_rlcR) { const double v = m_rlcR->text().trimmed().toDouble(&ok); if (ok) sub.r_ohm = v; }
    if (m_rlcL) { const double v = m_rlcL->text().trimmed().toDouble(&ok); if (ok) sub.l_h = v * 1e-9; }   // nH
    if (m_rlcC) { const double v = m_rlcC->text().trimmed().toDouble(&ok); if (ok) sub.c_f = v * 1e-12; }  // pF
    if (!sub.hasAny()) {
        QMessageBox::information(this, I18n::tr("cir_exp_spice"),
                                 I18n::tr("cir_exp_spice_bad"));
        return;
    }
    sub.comment = QStringLiteral("OpenFDTD-X lumped model (%1)")
                      .arg(sub.series ? I18n::tr("cir_exp_spice_series")
                                      : I18n::tr("cir_exp_spice_parallel"));

    QString base = m_p->filePath();
    base = base.isEmpty() ? QStringLiteral("extracted.cir")
                          : QFileInfo(base).absolutePath()
                                + QStringLiteral("/extracted.cir");
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("cir_exp_spice"), base,
        QStringLiteral("SPICE (*.cir *.sp *.net);;All files (*)"));
    if (path.isEmpty()) return;
    QString err;
    if (!SpiceIO::writeSubckt(path, sub, &err)) {
        QMessageBox::warning(this, I18n::tr("cir_exp_spice"), err);
        return;
    }
    QMessageBox::information(
        this, I18n::tr("cir_exp_spice"),
        I18n::tr("cir_exp_spice_ok")
            .arg(QFileInfo(path).fileName(),
                 sub.series ? I18n::tr("cir_exp_spice_series")
                            : I18n::tr("cir_exp_spice_parallel")));
}

// 集中定数モデル → Touchstone .s1p (S11)。
// **|Z| 曲線とまったく同じ掃引・同じ `em::rlcImpedance()`** を使うので、
// 書き出した値は画面の曲線と必ず一致する (数値を別に組み直さない)。
void CircuitSolversTab::exportTouchstone1p()
{
    const em::RlcModel m = rlcModelFromUi();
    if (!(m.r_ohm > 0) && !(m.l_H > 0) && !(m.c_F > 0)) {
        QMessageBox::information(this, I18n::tr("cir_exp_snp"),
                                 I18n::tr("cir_exp_snp_bad"));
        return;
    }

    QVector<double> freqHz;
    QVector<std::complex<double>> s11;
    int skipped = 0;
    double worst = 0.0;
    for (int i = 0; i < kZPlotPoints; ++i) {
        const double lg = kZPlotLogMin
                        + (kZPlotLogMax - kZPlotLogMin) * i / (kZPlotPoints - 1);
        const double f_Hz = std::pow(10.0, lg) * 1e6;
        const em::RlcImpedance z = em::rlcImpedance(m, f_Hz);
        if (!z.valid) { ++skipped; continue; }   // 開放点は書かない (.h 参照)
        const std::complex<double> s =
            Touchstone::zToS({ z.resistance_ohm, z.reactance_ohm }, kSnpZ0);
        freqHz.push_back(f_Hz);
        s11.push_back(s);
        worst = std::max(worst, std::abs(s));
    }
    if (freqHz.isEmpty()) {
        QMessageBox::information(this, I18n::tr("cir_exp_snp"),
                                 I18n::tr("cir_exp_snp_bad"));
        return;
    }

    QString base = m_p->filePath();
    base = base.isEmpty() ? QStringLiteral("circuit.s1p")
                          : QFileInfo(base).absolutePath()
                                + QStringLiteral("/circuit.s1p");
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("cir_exp_snp"), base,
        QStringLiteral("Touchstone (*.s1p);;All files (*)"));
    if (path.isEmpty()) return;
    QString err;
    if (!Touchstone::writeS1p(path, freqHz, s11, &err)) {
        QMessageBox::warning(this, I18n::tr("cir_exp_snp"), err);
        return;
    }
    // 「入力したモデルの S11 であって抽出結果ではない」ことを必ず書く
    QString msg = I18n::tr("cir_exp_snp_ok")
        .arg(QFileInfo(path).fileName(),
             QString::number(freqHz.size()),
             QString::number(freqHz.first() * 1e-6, 'g', 3),
             QString::number(freqHz.last() * 1e-6, 'g', 3),
             QString::number(kSnpZ0, 'g', 4),
             m.topology == em::RlcTopology::Series
                 ? I18n::tr("cir_exp_spice_series")
                 : I18n::tr("cir_exp_spice_parallel"),
             QString::number(worst, 'f', 4));
    if (skipped > 0)
        msg += I18n::tr("cir_exp_snp_skip").arg(skipped);
    QMessageBox::information(this, I18n::tr("cir_exp_snp"), msg);
}

void CircuitSolversTab::browseNetlist()
{
    const QString path = QFileDialog::getOpenFileName(
        this, I18n::tr("cir_netlist"), m_netFile->text(),
        SpiceIO::fileDialogFilter());
    if (!path.isEmpty()) m_netFile->setText(path);   // → loadNetlist
}

// パスを読み、素子表を作る。読めない場合は **表を空にして理由を出す**。
void CircuitSolversTab::loadNetlist(const QString &path)
{
    m_netlist = SpiceNetlist{};
    m_netTable->setRowCount(0);
    m_netTable->setVisible(false);
    m_netAdd->setEnabled(false);

    if (path.isEmpty()) {
        m_netStatus->setText(I18n::tr("cir_net_none"));
        return;
    }
    QString err;
    if (!SpiceIO::read(path, m_netlist, &err)) {
        m_netStatus->setText(I18n::tr("cir_net_fail")
                                 .arg(QDir::toNativeSeparators(path), err));
        return;
    }

    const bool prev = m_updating;
    m_updating = true;
    for (const SpiceElement &e : m_netlist.elements) {
        const int r = m_netTable->rowCount();
        m_netTable->insertRow(r);
        auto *chk = new QTableWidgetItem();
        chk->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                      Qt::ItemIsUserCheckable);
        chk->setCheckState(Qt::Checked);
        m_netTable->setItem(r, 0, chk);
        auto ro = [](const QString &t) {
            auto *it = new QTableWidgetItem(t);
            it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            return it;
        };
        m_netTable->setItem(r, 1, ro(e.name));
        m_netTable->setItem(r, 2, ro(QString(e.type)));
        m_netTable->setItem(r, 3, ro(e.node1 + QStringLiteral(" – ") + e.node2));
        // 単位は .ofd の load 行と同じ SI (Ω / H / F)
        const QChar unit = (e.type == 'R') ? QChar(0x03A9)      // Ω
                         : (e.type == 'L') ? QChar('H') : QChar('F');
        m_netTable->setItem(r, 4, ro(QString::number(e.value, 'g', 6)
                                     + QLatin1Char(' ') + unit));
        // 配置 (方向・座標) は空で始める — 与えられた行だけを書き出す
        auto *dir = new QTableWidgetItem(QStringLiteral("Z"));
        m_netTable->setItem(r, 5, dir);
        for (int c = 6; c < 9; ++c)
            m_netTable->setItem(r, c, new QTableWidgetItem(QString()));
    }
    m_updating = prev;
    m_netTable->resizeColumnsToContents();
    m_netTable->setVisible(true);
    m_netAdd->setEnabled(true);

    QString head = I18n::tr("cir_net_ok")
                       .arg(QDir::toNativeSeparators(path))
                       .arg(m_netlist.elements.size())
                       .arg(m_netlist.count('R'))
                       .arg(m_netlist.count('L'))
                       .arg(m_netlist.count('C'));
    for (const QString &w : m_netlist.warnings)
        head += QStringLiteral("\n• ") + w;
    m_netStatus->setText(head);
}

// チェックの入った行のうち、配置 (方向 X/Y/Z + 座標 3 つ) が揃っているものを
// `.ofd` の load 行としてプロジェクトへ足す。揃っていない行は**書かずに数える**。
void CircuitSolversTab::addNetlistLoads()
{
    if (m_netlist.elements.isEmpty()) return;
    int added = 0, noPlace = 0;
    for (int r = 0; r < m_netTable->rowCount()
                    && r < m_netlist.elements.size(); ++r) {
        const QTableWidgetItem *chk = m_netTable->item(r, 0);
        if (!chk || chk->checkState() != Qt::Checked) continue;

        const QString dirTxt = m_netTable->item(r, 5)
                                   ? m_netTable->item(r, 5)->text().trimmed().toUpper()
                                   : QString();
        if (dirTxt.size() != 1 || !QStringLiteral("XYZ").contains(dirTxt)) {
            ++noPlace;
            continue;
        }
        double xyz[3] = {0, 0, 0};
        bool ok = true;
        for (int c = 0; c < 3 && ok; ++c) {
            const QTableWidgetItem *it = m_netTable->item(r, 6 + c);
            const QString t = it ? it->text().trimmed() : QString();
            if (t.isEmpty()) { ok = false; break; }
            xyz[c] = t.toDouble(&ok);
        }
        if (!ok) { ++noPlace; continue; }

        Load l;
        l.dir = dirTxt.at(0);
        l.x = xyz[0]; l.y = xyz[1]; l.z = xyz[2];
        l.kind = m_netlist.elements[r].type;
        l.value = m_netlist.elements[r].value;
        m_p->loads().push_back(l);
        ++added;
    }
    if (added > 0) m_p->touch();
    m_netStatus->setText(added > 0
        ? I18n::tr("cir_net_added").arg(added).arg(noPlace)
        : I18n::tr("cir_net_added_none").arg(noPlace));
    if (added > 0) refresh();     // 結果ページの集中定数モデルを取り直す
}

// ── 結果 (集中定数モデルの |Z| — 抽出は未実装) ──────────────────────────────
QWidget *CircuitSolversTab::buildResultsPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("cir_results"), page);
    // 抽出は未実行 (未実装) — 何が無くて何を表示しているのかを明示する
    s->vbox()->addWidget(hintLabel(I18n::tr("cir_res_note"), s));

    // 集中定数モデルの入力 (プロジェクトの load 行があればそこから初期化)
    auto *modelForm = new QFormLayout();
    modelForm->setContentsMargins(0, 0, 0, 0);
    m_rlcTopology = new QComboBox(s);
    m_rlcTopology->addItem(I18n::tr("cir_topo_series"));
    m_rlcTopology->addItem(I18n::tr("cir_topo_parallel"));
    modelForm->addRow(I18n::tr("cir_topology"), m_rlcTopology);

    auto *rlcRow = new QHBoxLayout();
    m_rlcR = numEdit("0.01", 80, s);
    m_rlcL = numEdit("50", 80, s);
    m_rlcC = numEdit("200", 80, s);
    rlcRow->addWidget(new QLabel("R [Ω]", s));
    rlcRow->addWidget(m_rlcR);
    rlcRow->addWidget(new QLabel("L [nH]", s));
    rlcRow->addWidget(m_rlcL);
    rlcRow->addWidget(new QLabel("C [pF]", s));
    rlcRow->addWidget(m_rlcC);
    rlcRow->addStretch(1);
    modelForm->addRow(I18n::tr("cir_model"), rlcRow);
    s->vbox()->addLayout(modelForm);

    m_rlcSource = hintLabel(QString(), s);
    s->vbox()->addWidget(m_rlcSource);

    m_resultTable = new QTableWidget(4, 4, s);
    m_resultTable->setHorizontalHeaderLabels({ I18n::tr("cir_col_item"), "@1MHz",
                                               "@10MHz", "@100MHz" });
    m_resultTable->verticalHeader()->setVisible(false);
    m_resultTable->verticalHeader()->setDefaultSectionSize(24);
    m_resultTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_resultTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_resultTable->setMaximumHeight(140);
    const char *rowKeys[4] = { "cir_row_r", "cir_row_xl", "cir_row_xc",
                               "cir_row_z" };
    for (int r = 0; r < 4; ++r) {
        m_resultTable->setItem(r, 0, new QTableWidgetItem(I18n::tr(rowKeys[r])));
        for (int c = 0; c < 3; ++c) {
            auto *it = new QTableWidgetItem(QStringLiteral("—"));
            it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
            m_resultTable->setItem(r, c + 1, it);
        }
    }
    s->vbox()->addWidget(m_resultTable);

    m_resonance = hintLabel(QString(), s);
    s->vbox()->addWidget(m_resonance);

    // |Z(f)| — 集中定数モデルの解析式 (log10 f[MHz] 軸、縦軸 dBΩ)
    m_zPlot = new MiniPlot(s);
    m_zPlot->setLabels("f [MHz]", "20log10|Z| [dBΩ]");
    m_zPlot->setXTickPow10(true);        // x は log10 値 → 目盛りは実周波数
    m_zPlot->setMinimumSize(340, 120);
    s->vbox()->addWidget(m_zPlot);

    for (QLineEdit *e : { m_rlcR, m_rlcL, m_rlcC })
        connect(e, &QLineEdit::textChanged, this,
                &CircuitSolversTab::updateResults);
    connect(m_rlcTopology, &QComboBox::currentIndexChanged,
            this, &CircuitSolversTab::updateResults);

    // .s1p・SPICE・FDTD の負荷は集中定数モデルから出せる。.h5 は未配線
    auto *btnRow = new QHBoxLayout();
    auto *expSnp   = new QPushButton(I18n::tr("cir_exp_snp"), s);
    auto *expSpice = new QPushButton(I18n::tr("cir_exp_spice"), s);
    auto *expH5    = new QPushButton(I18n::tr("cir_exp_h5"), s);
    auto *expFdtd  = new QPushButton(I18n::tr("cir_exp_fdtd"), s);
    // SPICE サブサーキットの書出だけは実装済み (io/SpiceNetlist)
    expSpice->setToolTip(I18n::tr("cir_exp_spice_tip"));
    expSnp->setToolTip(I18n::tr("cir_exp_snp_tip"));
    connect(expSpice, &QPushButton::clicked, this,
            &CircuitSolversTab::exportSpiceSubckt);
    connect(expSnp, &QPushButton::clicked, this,
            &CircuitSolversTab::exportTouchstone1p);
    // .h5 は未配線 — 集中定数モデルからは出せない
    tabhelp::markNotImplemented(expH5, I18n::tr(tabhelp::notimpl::kEngine));
    connect(expFdtd, &QPushButton::clicked, this, [this] {
        const em::RlcModel m = rlcModelFromUi();
        if (m.topology != em::RlcTopology::Series) {
            m_rlcSource->setText(I18n::tr("cir_ld_parallel"));
            return;
        }
        fillLoadValues(m);
        m_loadFit->setText(I18n::tr("cir_ld_model"));
        m_tabs->setCurrentIndex(1);        // 置く場所は抽出ページで決める
        ensureWidgetVisible(m_loadStatus);
    });
    for (QPushButton *b : { expSnp, expSpice, expH5, expFdtd })
        btnRow->addWidget(b);
    btnRow->addStretch(1);
    s->vbox()->addLayout(btnRow);
    v->addWidget(s);

    v->addStretch(1);
    return page;
}

// ── モデル → 集中定数フォーム (プロジェクトの load 行から初期化) ────────────
// .ofd の `load = dir x y z R|L|C value` は集中定数素子そのものなので、
// 定義されていれば最初の R/L/C をモデルの初期値に使う (無ければ既定値)。
void CircuitSolversTab::refresh()
{
    m_updating = true;
    refreshPorts();
    refreshExtract();
    refreshSpice();
    if (m_p->circuitBoard().files != m_boardPaths) {
        m_boardStale = true;
        if (isVisible()) restoreBoard();
    } else if (!m_boardPaths.isEmpty()) {
        restoreBoard();                    // 同じ基板で端子だけ違う
    }

    int nR = 0, nL = 0, nC = 0;
    double r = -1, l = -1, c = -1;
    for (const Load &ld : m_p->loads()) {
        const QChar k = ld.kind.toUpper();
        if (k == QLatin1Char('R')) { if (nR++ == 0) r = ld.value; }
        else if (k == QLatin1Char('L')) { if (nL++ == 0) l = ld.value; }
        else if (k == QLatin1Char('C')) { if (nC++ == 0) c = ld.value; }
    }
    if (nR + nL + nC > 0) {
        // load が 1 つでもあれば、その値で埋める (欠けている種類は 0 = 素子なし)
        m_rlcR->setText(QString::number(r >= 0 ? r : 0.0, 'g', 6));
        m_rlcL->setText(QString::number(l >= 0 ? l * 1e9 : 0.0, 'g', 6));
        m_rlcC->setText(QString::number(c >= 0 ? c * 1e12 : 0.0, 'g', 6));
        m_rlcSource->setText(I18n::tr("cir_res_loads")
                                 .arg(nR).arg(nL).arg(nC));
    } else {
        m_rlcSource->setText(I18n::tr("cir_res_noloads"));
    }
    m_updating = false;
    updateResults();
}

// ── 集中定数モデル → 表 + |Z(f)| 曲線 (解析式、em/LumpedRlc) ────────────────
// UI の 3 欄 + トポロジ → 集中定数モデル。表・曲線・書出が同じ入力を見るよう
// 1 箇所にまとめる (別々に組み立てると画面と書き出しがずれる)
em::RlcModel CircuitSolversTab::rlcModelFromUi() const
{
    em::RlcModel m;
    m.r_ohm = m_rlcR ? m_rlcR->text().toDouble() : 0.0;             // [Ω]
    m.l_H   = m_rlcL ? m_rlcL->text().toDouble() * 1e-9 : 0.0;      // nH → H
    m.c_F   = m_rlcC ? m_rlcC->text().toDouble() * 1e-12 : 0.0;     // pF → F
    m.topology = (m_rlcTopology && m_rlcTopology->currentIndex() == 1)
                     ? em::RlcTopology::Parallel : em::RlcTopology::Series;
    return m;
}

void CircuitSolversTab::updateResults()
{
    const em::RlcModel m = rlcModelFromUi();

    auto cell = [](double v) {
        return (v > 0) ? QString::number(v, 'g', 4) : QStringLiteral("—");
    };
    for (int c = 0; c < 3; ++c) {
        const em::RlcImpedance z = em::rlcImpedance(m, kEvalFreqHz[c]);
        const QString vals[4] = {
            (m.r_ohm > 0) ? QString::number(m.r_ohm, 'g', 4) : QStringLiteral("—"),
            z.valid ? cell(z.xL_ohm) : QStringLiteral("—"),
            z.valid ? cell(z.xC_ohm) : QStringLiteral("—"),
            z.valid ? QString::number(z.magnitude_ohm, 'g', 4)
                    : QStringLiteral("—"),
        };
        for (int r = 0; r < 4; ++r)
            if (auto *it = m_resultTable->item(r, c + 1)) it->setText(vals[r]);
    }

    const double f0 = em::rlcResonanceHz(m.l_H, m.c_F);
    m_resonance->setText(f0 > 0
        ? I18n::tr("cir_res_f0")
              .arg(QString::number(f0 * 1e-6, 'f', 3) + QStringLiteral(" MHz"))
        : I18n::tr("cir_res_f0_none"));

    // |Z(f)| を dBΩ で描く (0.01 MHz 〜 100 MHz の対数軸)。
    // |Z| = 0 (完全短絡) の点は dB に落とせないので打たない。
    MiniSeries z;
    z.color = QColor("#0078D4");
    for (int i = 0; i < kZPlotPoints; ++i) {
        const double lg = kZPlotLogMin
                        + (kZPlotLogMax - kZPlotLogMin) * i / (kZPlotPoints - 1);
        const double f_Hz = std::pow(10.0, lg) * 1e6;
        const em::RlcImpedance zi = em::rlcImpedance(m, f_Hz);
        if (!zi.valid || zi.magnitude_ohm <= 0) continue;
        // x は log10(f[MHz])。MiniPlot::setXTickPow10 が 10^x = MHz で目盛る
        z.pts.push_back({ lg, 20.0 * std::log10(zi.magnitude_ohm) });
    }
    m_zPlot->setSeries({ z });
}

// ── 抽出実行 (OpenPEEC / OpenFEM) ───────────────────────────────────────────
// 入力を作業ディレクトリへ書き、QProcess で起動して zin.csv を読む。
// 入力が作れない場合は **起動せず理由を出す** (絶対規則 5 / gui.md)。
void CircuitSolversTab::runExtraction()
{
    if (m_proc && m_proc->state() != QProcess::NotRunning) return;

    const int kind = m_solver ? m_solver->currentIndex() : 0;
    const CircuitInput in = (kind == 0) ? CircuitIO::peecText(*m_p)
                                        : CircuitIO::femText(*m_p);
    if (!in.isValid()) {
        m_zinTable->setVisible(false);
        m_extractLog->setVisible(false);
        m_extractStatus->setText(I18n::tr("cir_ex_noinput").arg(in.reason));
        return;
    }
    startExtraction(kind, in.text, CircuitIO::caseName(*m_p), in.conductors, in.ports,
                    in.warnings);
}

void CircuitSolversTab::startExtraction(int kind, const QString &text, const QString &base,
                                        int conductors, int ports, const QStringList &warnings)
{
    const Kernel kernel = (kind == 0) ? Kernel::PEEC : Kernel::FEM;
    m_runKind = kind;
    m_stopped = false;
    m_zinTable->setVisible(false);
    m_extractLog->setVisible(false);
    m_extractLog->clear();
    m_zinExtra->setVisible(false);
    RunConfig cfg;
    cfg.kernel = kernel;
    const QString bin = Runner::resolvedSolverPath(cfg);
    if (bin.isEmpty()) {
        m_extractStatus->setText(
            I18n::tr("cir_ex_nokernel")
                .arg(kind == 0 ? QStringLiteral("peec") : QStringLiteral("ofe"))
                .arg(QLatin1String(Runner::homeVarFor(kernel))));
        return;
    }

    m_runDir = circuitRunDir();
    if (!m_runLock.acquire(m_runDir)) {
        m_extractStatus->setText(I18n::tr("run_dir_busy")
                                     .arg(QDir::toNativeSeparators(m_runDir)));
        return;
    }
    const QString inPath = m_runDir + QLatin1Char('/') + base
                           + (kind == 0 ? QStringLiteral(".peec")
                                        : QStringLiteral(".ofe"));
    // 前回の結果を消す (残骸を今回の結果として拾わない)
    QFile::remove(m_runDir + QStringLiteral("/zin.csv"));
    QFile::remove(m_runDir + QStringLiteral("/peec.cir"));
    static const QRegularExpression snp(QStringLiteral("^peec\\.s\\d+p$"));
    for (const QString &n : QDir(m_runDir).entryList(QDir::Files))
        if (snp.match(n).hasMatch()) QFile::remove(m_runDir + QLatin1Char('/') + n);
    QFile f(inPath);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        m_runLock.release();
        m_extractStatus->setText(I18n::tr("cir_ex_nowrite").arg(f.errorString()));
        return;
    }
    f.write(text.toUtf8());
    f.close();

    QString head = I18n::tr("cir_ex_running")
                       .arg(QFileInfo(inPath).fileName())
                       .arg(conductors).arg(ports);
    for (const QString &w : warnings)
        head += QStringLiteral("\n• ") + w;
    m_extractStatus->setText(head);

    if (!m_proc) {
        m_proc = new QProcess(this);
        m_proc->setProcessChannelMode(QProcess::MergedChannels);
        connect(m_proc, &QProcess::readyReadStandardOutput, this, [this] {
            m_extractLog->setVisible(true);
            m_extractLog->appendPlainText(
                QString::fromLocal8Bit(m_proc->readAllStandardOutput()).trimmed());
        });
        connect(m_proc, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                this, [this](int code, QProcess::ExitStatus) {
                    onExtractionFinished(code);
                    m_runLock.release();
                });
        // 起動に失敗すると finished は来ない (ボタンが押せないままになる)
        connect(m_proc, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
            if (e != QProcess::FailedToStart) return;
            m_runExtract->setEnabled(true);
            m_stopExtract->setVisible(false);
            m_runLock.release();
            m_extractStatus->setText(I18n::tr("cir_ex_nostart").arg(m_proc->errorString()));
        });
    }
    m_runExtract->setEnabled(false);
    m_stopExtract->setVisible(true);
    m_proc->setWorkingDirectory(m_runDir);
    m_proc->start(bin, { QFileInfo(inPath).fileName() });
}

void CircuitSolversTab::onExtractionFinished(int exitCode)
{
    if (m_stopped || exitCode != 0) {
        // PEEC は等価回路を先に書くので、解けなくても peec.cir が残る。挿せないよう消す
        QFile::remove(m_runDir + QStringLiteral("/peec.cir"));
        refreshSpice();
    }
    m_runExtract->setEnabled(true);
    m_stopExtract->setVisible(false);
    if (m_stopped) {
        m_extractStatus->setText(I18n::tr("cir_ex_stopped"));
        return;
    }
    if (exitCode != 0) {
        m_extractStatus->setText(I18n::tr("cir_ex_failed").arg(exitCode));
        m_extractLog->setVisible(true);
        return;
    }
    // PEEC は zin.csv、FEM は ofe.log に結果が出る
    if (m_runKind != 0) {
        showFemLog(m_runDir + QStringLiteral("/ofe.log"));
        return;
    }
    showZinCsv(m_runDir + QStringLiteral("/zin.csv"));
    refreshSpice();                        // 新しい等価回路のポートを出す
}

// zin.csv: port, frequency[Hz], Rin[ohm], Xin[ohm], Gin[mS], Bin[mS], Zabs[ohm]
void CircuitSolversTab::showZinCsv(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_extractStatus->setText(I18n::tr("cir_ex_nocsv"));
        return;
    }
    const QStringList lines = QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'));
    m_zinTable->setRowCount(0);
    m_zinTable->setColumnCount(4);
    m_zinTable->setHorizontalHeaderLabels(
        { I18n::tr("cir_ex_port"), I18n::tr("cir_ex_freq"),
          I18n::tr("cir_ex_r"), I18n::tr("cir_ex_x") });
    int rows = 0;
    QMap<QString, QVector<std::array<double, 3>>> curves;   // ポート → f, R, X
    for (const QString &line : lines) {
        const QStringList t = line.split(QLatin1Char(','));
        if (t.size() < 4) continue;
        bool okF = false, okR = false, okX = false;
        const double fr = t[1].toDouble(&okF);
        const double re = t[2].toDouble(&okR);
        const double im = t[3].toDouble(&okX);
        if (!okF || !okR || !okX) continue;   // ヘッダ行
        curves[t[0].trimmed()].push_back({ fr, re, im });
        const int r = m_zinTable->rowCount();
        m_zinTable->insertRow(r);
        m_zinTable->setItem(r, 0, new QTableWidgetItem(t[0].trimmed()));
        m_zinTable->setItem(r, 1, new QTableWidgetItem(
            QString::number(fr / 1e6, 'g', 6) + QStringLiteral(" MHz")));
        m_zinTable->setItem(r, 2, new QTableWidgetItem(QString::number(re, 'g', 6)));
        // Xin から等価 L / C も出す (X>0 は誘導性、X<0 は容量性)
        const double L = (fr > 0 && im > 0) ? im / (2 * M_PI * fr) : 0.0;
        const double C = (fr > 0 && im < 0) ? -1.0 / (2 * M_PI * fr * im) : 0.0;
        QString x = QString::number(im, 'g', 6);
        if (L > 0) x += QStringLiteral("  (L = %1 nH)").arg(L * 1e9, 0, 'g', 5);
        if (C > 0) x += QStringLiteral("  (C = %1 pF)").arg(C * 1e12, 0, 'g', 5);
        m_zinTable->setItem(r, 3, new QTableWidgetItem(x));
        ++rows;
    }
    // 周波数特性。L は誘導性 (X > 0) の点だけ
    static const QColor colors[] = { QColor("#0078D4"), QColor("#D83B01"), QColor("#107C10"),
                                     QColor("#8764B8"), QColor("#C19C00"), QColor("#038387") };
    QVector<MiniSeries> rs, ls;
    int points = 0;
    for (auto it = curves.cbegin(); it != curves.cend(); ++it) {
        MiniSeries a, b;
        a.color = b.color = colors[rs.size() % 6];
        a.label = b.label = curves.size() > 1 ? it.key() : QString();
        for (const auto &q : it.value()) {
            if (!(q[0] > 0)) continue;
            const double x = std::log10(q[0] * 1e-6);
            a.pts << QPointF(x, q[1]);
            if (q[2] > 0) b.pts << QPointF(x, q[2] / (2 * M_PI * q[0]) * 1e9);
        }
        points = qMax(points, int(a.pts.size()));
        rs << a;
        if (!b.pts.isEmpty()) ls << b;
    }
    m_rPlot->setSeries(rs);
    m_lPlot->setSeries(ls);
    // 縦軸は 0 から。自動だと、ほぼ一定の値の丸め誤差まで拡大して見せてしまう
    auto fromZero = [](MiniPlot *p, const QVector<MiniSeries> &s) {
        double hi = 0;
        for (const MiniSeries &c : s)
            for (const QPointF &q : c.pts) hi = qMax(hi, q.y());
        if (hi > 0) p->setYRange(0, 1.1 * hi); else p->clearYRange();
    };
    fromZero(m_rPlot, rs);
    fromZero(m_lPlot, ls);
    m_rPlot->setVisible(points > 1);
    m_lPlot->setVisible(points > 1 && !ls.isEmpty());
    m_snpFile = m_runDir + QStringLiteral("/peec.s%1p").arg(curves.size());
    m_saveSnp->setVisible(QFileInfo::exists(m_snpFile));
    m_saveCir->setVisible(QFileInfo::exists(m_runDir + QStringLiteral("/peec.cir")));
    m_zin.clear();
    m_loadPort->clear();
    for (auto it = curves.cbegin(); it != curves.cend(); ++it) {
        for (const auto &q : it.value()) m_zin[it.key()].push_back({ q[0], q[1], q[2] });
        m_loadPort->addItem(it.key());
    }
    m_loadPort->setEnabled(m_loadPort->count() > 0);
    fitExtracted();
    m_zinExtra->setVisible(rows > 0);
    m_zinTable->setVisible(rows > 0);
    m_extractStatus->setText(rows > 0
        ? I18n::tr("cir_ex_done").arg(rows).arg(QDir::toNativeSeparators(m_runDir))
        : I18n::tr("cir_ex_nocsv"));
}

void CircuitSolversTab::fillLoadValues(const em::RlcModel &m)
{
    const double v[3] = { m.r_ohm, m.l_H * 1e9, m.c_F * 1e12 };
    for (int i = 0; i < 3; ++i)
        m_loadRlc[i]->setText(v[i] > 0 ? QString::number(v[i], 'g', 6) : QString());
    m_loadStatus->setVisible(false);
}

void CircuitSolversTab::fitExtracted()
{
    const std::vector<em::ZSample> z = m_zin.value(m_loadPort->currentText());
    const em::RlcFit f = em::fitSeriesRlc(z);
    if (!f.valid) {
        m_loadFit->setText(I18n::tr("cir_ld_nofit"));
        return;
    }
    fillLoadValues(f.model);
    QString t = I18n::tr("cir_ld_fit").arg(z.size())
                    .arg(f.maxRelError < 1e-3 ? QStringLiteral("< 0.1")
                                              : QString::number(100 * f.maxRelError, 'g', 2));
    if (f.maxRelError > 0.1) t += QLatin1Char('\n') + I18n::tr("cir_ld_poor");
    m_loadFit->setText(t);
}

void CircuitSolversTab::placeFdtdLoads()
{
    m_loadStatus->setVisible(true);
    double v[6] = {};
    for (int i = 0; i < 6; ++i) {
        const QString t = (i < 3 ? m_loadRlc[i] : m_loadPos[i - 3])->text().trimmed();
        bool ok = i < 3 && t.isEmpty();
        if (!ok) v[i] = t.toDouble(&ok);
        if (!ok) {
            m_loadStatus->setText(I18n::tr("cir_ld_badnum").arg(t));
            return;
        }
    }
    const SeriesLoadPlacement s = placeSeriesLoads(
        *m_p, m_loadDir->currentText().at(0), v[3] * 1e-3, v[4] * 1e-3, v[5] * 1e-3,
        v[0], v[1] * 1e-9, v[2] * 1e-12);
    if (s.loads.isEmpty()) {
        m_loadStatus->setText(QStringLiteral("⚠ ") + s.reason);
        return;
    }
    QStringList at;
    for (const Load &l : s.loads) {
        m_p->loads().push_back(l);
        at << QStringLiteral("%1 (%2, %3, %4) mm").arg(l.kind).arg(l.x * 1e3, 0, 'g', 6)
                  .arg(l.y * 1e3, 0, 'g', 6).arg(l.z * 1e3, 0, 'g', 6);
    }
    m_p->touch();
    refresh();                             // 結果ページの集中定数モデルを取り直す
    m_loadStatus->setText(I18n::tr("cir_ld_done").arg(s.loads.size())
                              .arg(at.join(QStringLiteral(", "))));
}

// カーネルが書いた結果を、利用者の選んだ場所へ写す
void CircuitSolversTab::saveResultFile(const QString &file, const QString &filter)
{
    const QString dir = m_p->filePath().isEmpty() ? QDir::homePath()
                                                  : QFileInfo(m_p->filePath()).absolutePath();
    const QString to = QFileDialog::getSaveFileName(
        this, QString(), dir + QStringLiteral("/circuit.") + QFileInfo(file).suffix(), filter);
    if (to.isEmpty()) return;
    QFile in(file);
    QSaveFile out(to);
    const bool ok = in.open(QIODevice::ReadOnly) && out.open(QIODevice::WriteOnly)
                    && out.write(in.readAll()) >= 0 && out.commit();
    m_extractStatus->setText(ok
        ? I18n::tr("cir_ex_saved").arg(QDir::toNativeSeparators(to))
        : I18n::tr("cir_ex_nosave").arg(in.error() ? in.errorString() : out.errorString()));
}

// OpenFEM の結果は ofe.log の表 (C / L / R / Z0 / eps_eff) に出る。
// 「= 数値 [単位]」の行だけを拾って項目表にする。
void CircuitSolversTab::showFemLog(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        m_extractStatus->setText(I18n::tr("cir_ex_nolog"));
        return;
    }
    static const QRegularExpression re(
        QStringLiteral("^\\s*([A-Za-z_][\\w\\[\\]/,]*)\\s*=\\s*"
                       "([-+0-9.eE]+)\\s*(\\[[^\\]]*\\])?\\s*$"));
    m_zinTable->setRowCount(0);
    m_zinTable->setColumnCount(2);
    m_zinTable->setHorizontalHeaderLabels(
        { I18n::tr("cir_col_item"), I18n::tr("cir_ex_value") });
    int rows = 0;
    for (const QString &line :
         QString::fromUtf8(f.readAll()).split(QLatin1Char('\n'))) {
        const auto m = re.match(line);
        if (!m.hasMatch()) continue;
        const int r = m_zinTable->rowCount();
        m_zinTable->insertRow(r);
        m_zinTable->setItem(r, 0, new QTableWidgetItem(m.captured(1)));
        m_zinTable->setItem(r, 1, new QTableWidgetItem(
            (m.captured(2) + QLatin1Char(' ') + m.captured(3)).trimmed()));
        ++rows;
    }
    m_zinTable->setVisible(rows > 0);
    m_extractStatus->setText(rows > 0
        ? I18n::tr("cir_ex_done").arg(rows).arg(QDir::toNativeSeparators(m_runDir))
        : I18n::tr("cir_ex_nolog"));
}
