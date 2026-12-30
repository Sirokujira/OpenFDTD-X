// InteropTab.cpp
#include "InteropTab.h"
#include "TabHelpers.h"
#include "../core/Project.h"
#include "../io/Touchstone.h"
#include "../widgets/SectionBox.h"
#include "../I18n.h"
#include "../Theme.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QColor>
#include <QDir>
#include <QFileDialog>
#include <QFileInfo>
#include <QFont>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QSet>
#include <QSettings>
#include <QStandardPaths>
#include <QTableWidget>
#include <QVBoxLayout>

using namespace ofd;

namespace {
// タブ専用語彙 (接頭辞 iop_) — file-local 登録
const bool s_i18n = [] {
    ofd::I18n::reg("iop_detect_title", "🧰 インストール済みツール検出", "🧰 Detected tools");
    ofd::I18n::reg("iop_detect_hint",
        "起動時にローカル環境をスキャン。未検出のツール連携はファイル形式変換のみ "
        "(相手ツールの起動・実行は不可) として動作します。",
        "The local environment is scanned at start-up. For tools that are not "
        "detected, only file-format conversion is available (the tool itself "
        "cannot be launched or run).");
    ofd::I18n::reg("iop_h_tool", "ツール", "Tool");
    ofd::I18n::reg("iop_h_kind", "種別", "Type");
    ofd::I18n::reg("iop_h_found", "検出", "Detected");
    ofd::I18n::reg("iop_h_alt", "未検出時の代替", "Fallback when not detected");
    ofd::I18n::reg("iop_found", "✓ 検出", "✓ Detected");
    ofd::I18n::reg("iop_found_manual", "✓ 検出 (手動)", "✓ Detected (manual)");
    ofd::I18n::reg("iop_notfound", "未検出", "Not found");
    ofd::I18n::reg("iop_notimpl", "未実装", "Not implemented");
    ofd::I18n::reg("iop_watch_ph", "監視フォルダを選択…",
                   "Choose a folder to watch…");
    ofd::I18n::reg("iop_probe_tip",
        "PATH 上の実行ファイルと Python モジュール (importlib) で検出します。"
        "GUI 専用の商用ツールは自動検出できないため、実行体を手動設定 (📁) "
        "しない限り「未検出」表示です",
        "Detected via executables on PATH and Python modules (importlib). "
        "GUI-only commercial tools cannot be auto-detected and show "
        "\"Not found\" unless their executable is set manually (📁)");
    ofd::I18n::reg("iop_kind_oss", "OSS", "OSS");
    ofd::I18n::reg("iop_kind_free", "無償", "Freeware");
    ofd::I18n::reg("iop_kind_comm", "商用", "Commercial");
    ofd::I18n::reg("iop_kind_cloud", "商用クラウド", "Commercial cloud");
    ofd::I18n::reg("iop_rescan", "↻ 再スキャン", "↻ Rescan");
    ofd::I18n::reg("iop_setpath", "📁 ツールパスを手動設定…",
                   "📁 Set tool paths manually…");
    ofd::I18n::reg("iop_setpath_tip",
        "表で選択したツールの実行ファイルを直接指定します "
        "(自動検出より優先、QSettings に保存)",
        "Pick the executable for the tool selected in the table "
        "(takes precedence over auto-detection; stored in QSettings)");
    ofd::I18n::reg("iop_clearpath", "✕ 手動パスを解除", "✕ Clear manual path");
    ofd::I18n::reg("iop_clearpath_tip",
        "選択したツールの手動パス指定を解除します",
        "Remove the manual path override for the selected tool");
    ofd::I18n::reg("iop_pick_exe", "%1 の実行ファイルを選択",
                   "Choose the executable for %1");
    ofd::I18n::reg("iop_manual_at", "手動設定: %1", "Manually set: %1");
    ofd::I18n::reg("iop_manual_missing",
        "手動設定パスが見つかりません: %1",
        "Manually set path not found: %1");
    ofd::I18n::reg("iop_policy",
        "▸ 方針: 商用ツールがなくても全ワークフローが内蔵ソルバで完結する設計。"
        "外部ツールは「あれば相互検証に使う」位置づけ。"
        "ファイル取込・書出は相手ツールのインストール不要 (形式を直接パース)。",
        "▸ Policy: every workflow can be completed with the built-in solvers even "
        "without commercial tools. External tools are there \"for cross-validation "
        "if available\". Import/export needs no installation of the other tool "
        "(the formats are parsed directly).");

    ofd::I18n::reg("iop_bridge_title", "🔗 外部ツール連携", "🔗 Tool interoperability");
    ofd::I18n::reg("iop_bridge_hint",
        "サードパーティ製ツールとの入出力ブリッジ。すべてローカルファイル経由 "
        "(オフライン運用前提)。",
        "Import/export bridges to third-party tools — all through local files "
        "(offline operation assumed).");
    ofd::I18n::reg("iop_import", "⬅ インポート", "⬅ Import");
    ofd::I18n::reg("iop_export", "➡ エクスポート", "➡ Export");
    ofd::I18n::reg("iop_h_fmt", "形式", "Format");
    ofd::I18n::reg("iop_h_target", "対象ツール", "Target tool");
    ofd::I18n::reg("iop_h_what", "内容", "Contents");
    ofd::I18n::reg("iop_h_support", "対応", "Support");
    ofd::I18n::reg("iop_sup_ok", "対応", "Supported");
    ofd::I18n::reg("iop_sup_partial", "一部対応", "Partial");
    ofd::I18n::reg("iop_do_import", "📁 取込…", "📁 Import…");
    ofd::I18n::reg("iop_do_export", "💾 書出…", "💾 Export…");
    // 行ごとの「できない理由」。実装がある機能は「どこでできるか」まで書く
    ofd::I18n::reg("iop_why_elsewhere_snp",
        "この画面からは実行できません (ポスト処理が書いた Touchstone を"
        "「ファイル」メニューの Touchstone 出力で保存できます)",
        "it cannot be run from this screen (save the Touchstone file written "
        "by the post step from the File menu instead)");
    ofd::I18n::reg("iop_why_elsewhere_spice",
        "この画面からは実行できません (回路系電磁解析タブの「結果」ページに "
        "SPICE サブサーキット書出があります)",
        "it cannot be run from this screen (the circuit solvers tab has the "
        "SPICE subcircuit export on its results page)");
    ofd::I18n::reg("iop_why_elsewhere_board",
        "この画面からは実行できません (回路系電磁解析タブの「モデル/ポート」で"
        "読み込めます)",
        "it cannot be run from this screen (load it on the model / ports page of "
        "the circuit solvers tab)");
    ofd::I18n::reg("iop_why_elsewhere_tidy3d",
        "この画面からは実行できません (tidy3d タブで .json を書き出せます)",
        "it cannot be run from this screen (the tidy3d tab writes the .json)");
    ofd::I18n::reg("iop_why_elsewhere_gds",
        "この画面からは実行できません (レイアウト GDS タブで取込・書出ができます)",
        "it cannot be run from this screen (the layout GDS tab imports and "
        "exports it)");
    ofd::I18n::reg("iop_why_nospec",
        "書き出す書式の公開仕様を確認できていません (推測で書くと、開ける"
        "けれど中身が違うファイルになります)",
        "the published specification of the output format could not be "
        "confirmed (guessing would produce a file that opens but is wrong)");
    ofd::I18n::reg("iop_snp_tip",
        "実測・他ソルバの .sNp を読み、検証タブで比較できる参照系列 CSV "
        "(freq_Hz, S11_dB, …) に変換します。",
        "Reads a measured or third-party .sNp and converts it to a reference "
        "series CSV (freq_Hz, S11_dB, …) for the verification tab.");
    ofd::I18n::reg("iop_snp_title", "Touchstone の取込", "Import Touchstone");
    ofd::I18n::reg("iop_snp_filter",
        "Touchstone (*.s1p *.s2p *.s3p *.s4p *.snp);;すべてのファイル (*)",
        "Touchstone (*.s1p *.s2p *.s3p *.s4p *.snp);;All files (*)");
    ofd::I18n::reg("iop_snp_ng", "読めませんでした: %1", "Could not read: %1");
    ofd::I18n::reg("iop_snp_ok",
        "取り込みました: %1\n%2 ポート / %3 点 (%4 〜 %5 Hz) / 基準 %6 Ω。\n"
        "参照系列 CSV として保存しました: %7\n"
        "検証タブの参照データとして読み込めます (1・2 列目が周波数と S11 の dB)。",
        "Imported: %1\n%2 port(s) / %3 points (%4 to %5 Hz) / reference %6 ohm.\n"
        "Saved as a reference series CSV: %7\n"
        "The verification tab can load it (columns 1 and 2 are frequency and "
        "S11 in dB).");
    ofd::I18n::reg("iop_snp_col1",
        "\nこのファイルは第 1 列 (S_n1) だけが計算されています。"
        "残りの要素は列にしていません。",
        "\nOnly the first column (S_n1) was computed in this file, so the "
        "other elements are not written as columns.");
    ofd::I18n::reg("iop_bridge_note",
        "▸ 対応列は目標仕様です。この画面から実行できるのは Touchstone (.s*p) の"
        "取込だけで、ほかの行はボタンのツールチップに理由を書いています (別の"
        "タブで実装済みの書式はその場所を示します)。取込/書出は本体内蔵の"
        "パーサ・ライタで処理し、対象ツールのインストールは不要です。",
        "▸ The Support column shows the target spec. Only the Touchstone (.s*p) "
        "import runs from this screen; the button tooltip of every other row "
        "gives the reason (and points to the tab for formats implemented "
        "elsewhere). Import/export uses built-in parsers and writers; no "
        "installation of the target tool is required.");

    ofd::I18n::reg("iop_batch_title", "一括変換", "Batch conversion");
    ofd::I18n::reg("iop_watch", "監視フォルダ", "Watch folder");
    ofd::I18n::reg("iop_browse", "📁 参照…", "📁 Browse…");
    ofd::I18n::reg("iop_auto_detect",
        "フォルダ内の対応形式を自動検出して取込キューへ",
        "Auto-detect supported formats in the folder and queue them for import");
    ofd::I18n::reg("iop_save_log", "取込後に変換ログを保存",
                   "Save a conversion log after importing");
    ofd::I18n::reg("iop_run_batch", "▶ 一括変換実行", "▶ Run batch conversion");

    ofd::I18n::reg("iop_script_title", "スクリプトAPI連携", "Scripting bridges");
    ofd::I18n::reg("iop_bd_matlab", "MATLAB (.mat 読書き)", "MATLAB (.mat read/write)");
    ofd::I18n::reg("iop_bd_jupyter", "Jupyter (HDF5経由)", "Jupyter (via HDF5)");
    ofd::I18n::reg("iop_script_note",
        "▸ 詳細はスクリプトタブ参照。全結果は HDF5 (.h5) が正本 — "
        "外部ツールはそこから読むのが最も確実。",
        "▸ See the Script tab for details. HDF5 (.h5) is the master copy of every "
        "result — reading from there is the most reliable route for external tools.");

    ofd::I18n::reg("iop_oss_title", "OSS代替スタック",
                   "Free && open-source alternatives");
    ofd::I18n::reg("iop_oss_hint",
        "商用ツールを持たない環境向けの推奨無償スタック (相互検証・後処理用)。",
        "Recommended free stack for environments without commercial tools "
        "(cross-validation and post-processing).");
    ofd::I18n::reg("iop_h_commercial", "商用ツール", "Commercial tool");
    ofd::I18n::reg("iop_h_oss", "OSS代替", "OSS alternative");
    ofd::I18n::reg("iop_h_role", "本体での位置づけ", "Role in OpenFDTD-X");
    return true;
}();

// ── バッジ (VerificationTab と同じ流儀) ─────────────────────────────────────
QLabel *makeBadge(const QString &text, const char *kind, QWidget *parent)
{
    auto *b = new QLabel(text, parent);
    QString css = "border-radius:3px; padding:1px 6px; font-size:11px;";
    if (qstrcmp(kind, "ok") == 0)        css += "background:#DFF6DD; color:#0F7B0F;";
    else if (qstrcmp(kind, "warn") == 0) css += "background:#FFF4CE; color:#9D5D00;";
    else if (qstrcmp(kind, "acc") == 0)  css += "background:#DEECF9; color:#0078D4;";
    else                                  css += "background:palette(midlight);";
    b->setStyleSheet(css);
    return b;
}

// 表セル内バッジ (左寄せ)
QWidget *badgeCell(const QString &text, const char *kind)
{
    auto *w = new QWidget;
    auto *h = new QHBoxLayout(w);
    h->setContentsMargins(4, 2, 4, 2);
    h->addWidget(makeBadge(text, kind, w));
    h->addStretch(1);
    return w;
}

QLabel *hintLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setWordWrap(true);
    return l;
}

// ── mock の DATA / 検出表 / OSS表を転記 (検出列のみ実機スキャンに変更) ──────
// 取込/書出の実処理。既定は無し (無効化 + 理由)
enum class BridgeAction { None = 0, TouchstoneImport };
// why: この行だけの「できない理由」(I18n キー)。nullptr なら汎用の理由。
// **行ごとに事情が違う**ので、全部まとめて「パーサが無い」にしない
// (実際にはパーサを持っている書式が混ざっていた)
struct BridgeRow { const char *fmt, *tool, *what; bool ok;
                   const char *why = nullptr;
                   BridgeAction action = BridgeAction::None; };   // ok=false → 一部対応
// exe: PATH から探す実行ファイル名の候補 (';' 区切り)。pymod: python の
// import で探すモジュール名。どちらも nullptr のツール (GUI 専用の商用製品
// 等) は自動検出できず常に「未検出」表示になる — モックの固定 true/false は
// 使わない (実機と異なる「✓検出」を見せない)。
struct ToolRow   { const char *name; const char *kindKey;
                   const char *exe;  const char *pymod; const char *alt; };
struct OssRow    { const char *commercial, *oss, *role; };

// EM
const BridgeRow kEmIn[] = {
    { ".hfss / .aedt",   "Ansys HFSS/AEDT", "形状・材料・ポート",       true  },
    { ".cst",            "CST Studio",      "形状・境界条件",           true  },
    { ".pre / .cfx",     "FEKO",            "形状・MoM設定",            false },
    { ".kicad_pcb",      "KiCad",           "PCB導体層 → FDTD",    true,
      "iop_why_elsewhere_board" },
    { "Gerber / ドリル",  "Altium/Eagle",    "PCB導体層 → FDTD",    true,
      "iop_why_elsewhere_board" },
    { "ODB++",           "Altium/Eagle",    "PCBスタックアップ",        true  },
    { ".s*p Touchstone", "VNA実測/他ソルバ", "測定Sパラ (検証比較)",     true,
      nullptr, BridgeAction::TouchstoneImport },
};
const BridgeRow kEmOut[] = {
    { ".s*p Touchstone",   "ADS / AWR / QUCS",   "Sパラメータ",              true,
      "iop_why_elsewhere_snp" },
    { ".ffe / .ffs",       "FEKO / CST",         "遠方界パターン",           true,
      "iop_why_nospec" },
    { ".msi (MSI Planet)", "電波伝搬ツール",      "アンテナパターン",         true  },
    { ".cir / .subckt",    "SPICE系",            "等価回路 (PEEC)",          true,
      "iop_why_elsewhere_spice" },
    { ".uan",              "Savant/EMIT",        "3D放射パターン",           false },
    { "EMC report",        "CISPR32/FCC測定所",  "放射エミッション比較表",    true  },
};
const ToolRow kEmTools[] = {
    { "ngspice",   "iop_kind_oss",  "ngspice",          nullptr, "— (内蔵)" },
    { "KiCad",     "iop_kind_oss",  "kicad;kicad-cli",  nullptr, ".kicad_pcb 直接パース" },
    { "Ansys HFSS","iop_kind_comm", nullptr,            nullptr, "内蔵FEM波動ソルバで代替 / .aedtは形状のみ取込" },
    { "CST Studio","iop_kind_comm", nullptr,            nullptr, "本体FDTDで同等解析 / .cst形状取込" },
    { "openEMS",   "iop_kind_oss",  "openEMS",          nullptr, "インストール推奨 (相互検証用の無償FDTD)" },
    { "scikit-rf", "iop_kind_oss",  nullptr,            "skrf",  "— (Touchstone処理)" },
};
const OssRow kEmOss[] = {
    { "HFSS / CST", "openEMS, gprMax, scikit-rf", "相互検証 (本体FDTDが主)" },
    { "ADS / AWR",  "QUCS-S + ngspice",           "回路側の共シミュレーション" },
    { "Altium",     "KiCad",                      "PCB取込元として全対応" },
};

// Optical
const BridgeRow kOptIn[] = {
    { ".zmx / .zar", "Zemax OpticStudio",   "レンズ系 → Lens Editor",    true  },
    { ".agf / .xml", "Zemax/CODE V ガラス", "ガラスカタログ (取込済)",    true  },
    { ".seq",        "CODE V",              "順次光学系",                false },
    { ".fsp",        "Lumerical FDTD",      "形状・波源・モニター",       true  },
    { ".py (MEEP)",  "MEEP",                "Python形状定義の解釈",       false },
    { "GDSII/OASIS", "KLayout/SiEPIC",      "フォトニックICレイアウト",   true,
      "iop_why_elsewhere_gds" },
};
const BridgeRow kOptOut[] = {
    { ".json (td.Simulation)", "tidy3d",              "クラウド解析 (専用タブ)",       true,
      "iop_why_elsewhere_tidy3d" },
    { ".zmx",                  "Zemax OpticStudio",   "設計逆輸出 (レンズ)",           false },
    { ".s*p / .dat",           "INTERCONNECT/Aspic",  "光Sパラ・コンパクトモデル",     true  },
    { ".fsp",                  "Lumerical",           "相互検証用",                    false },
    { "GDSII",                 "ファウンドリ (AMF等)", "製造テープアウト (DRC済)",      true,
      "iop_why_elsewhere_gds" },
    { ".mat / .npz",           "MATLAB / Python",     "場データ・スペクトル",          true  },
};
const ToolRow kOptTools[] = {
    { "tidy3d client",       "iop_kind_cloud", nullptr, "tidy3d",
      "ローカルFDTDで縮小モデル検証→後日送信用 .json を保存" },
    { "Lumerical",           "iop_kind_comm",  nullptr, nullptr,
      "本体FDTD/RCWAで同等解析 / .fspは形状のみ取込" },
    { "Zemax OpticStudio",   "iop_kind_comm",  nullptr, nullptr,
      "内蔵 Lens Editor (順次光線追跡) で代替" },
    { "MEEP",                "iop_kind_oss",   nullptr, "meep",
      "インストール推奨 (相互検証用)" },
    { "KLayout",             "iop_kind_oss",   "klayout", nullptr,
      "— (GDS確認に使用可)" },
    { "RayOptics (Python)",  "iop_kind_oss",   nullptr, "rayoptics", "—" },
};
const OssRow kOptOss[] = {
    { "Lumerical",       "MEEP, Tidy3D無償枠, EMpy",
      "相互検証 (本体FDTD/RCWAが主)" },
    { "Zemax / CODE V",  "RayOptics, ray-optics (Python), Goptical",
      "内蔵Lens Editorの検証" },
    { "INTERCONNECT",    "SAX (Python S-matrix), Simphony", "回路レベル検証" },
};

// Acoustic
const BridgeRow kAcIn[] = {
    { ".xhn / .frd", "AFMG EASE",              "ホールモデル・スピーカー設定", true  },
    { ".par / .odm", "Odeon",                   "室形状・材料割当",            false },
    { ".geo / .md9", "CATT-Acoustic",           "室形状",                      false },
    { ".ifc",        "Revit / ArchiCAD (BIM)",  "建築モデル+材料属性",         true  },
    { ".skp / .dae", "SketchUp",                "ホール3D形状",                true  },
    { ".gll / .clf", "スピーカーメーカー",       "指向性 (音源タブ)",           true  },
    { ".sofa",       "HRTF DB (可聴化タブ)",     "個人化HRTF",                  true  },
};
const BridgeRow kAcOut[] = {
    { ".wav (IR)",        "REW / Smaart / DAW",   "インパルス応答 (畳込リバーブ)",         true  },
    { ".sofa",            "SPARTA / Reaper",      "空間IR (Ambisonics/バイノーラル)",      true  },
    { ".etx / .txt",      "EASERA / ARTA",        "実測解析ツールとの比較",                true  },
    { ".xhn",             "AFMG EASE",            "モデル逆輸出",                          false },
    { "ISO 3382 report",  "報告書 (PDF/HTML)",    "全指標の準拠レポート",                  true  },
};
const ToolRow kAcTools[] = {
    { "AFMG EASE",     "iop_kind_comm", nullptr, nullptr,
      "内蔵幾何音響+電気音響タブで代替 / .xhn取込は可" },
    { "Odeon",         "iop_kind_comm", nullptr, nullptr,
      "内蔵レイトレース/ISMで同等解析" },
    { "REW",           "iop_kind_free", "roomeqwizard;rew", nullptr,
      "— (IR検証に推奨)" },
    { "SPARTA (VST)",  "iop_kind_oss",  nullptr, nullptr,
      "内蔵バイノーラルレンダラで可聴化" },
    { "SketchUp",      "iop_kind_comm", nullptr, nullptr,
      ".skpは直接パース (起動不要) / IFC・STL経由も可" },
    { "Blender",       "iop_kind_oss",  "blender", nullptr,
      "— (形状編集に推奨)" },
};
const OssRow kAcOss[] = {
    { "EASE / Odeon / CATT", "内蔵ソルバ + pyroomacoustics, RAVEN(学術)",
      "本体で完結、OSS で追検証" },
    { "EASERA / Smaart",     "REW (無償), ARTA(シェアウェア)", "実測IRの取得・比較" },
    { "SketchUp Pro",        "Blender, FreeCAD",               "形状編集→STL/IFC取込" },
};

// Underwater
const BridgeRow kUwIn[] = {
    { ".env / .bty",   "Bellhop (AT)",       "SSP・海底地形・レイ設定",       true },
    { ".in (RAM)",     "RAM PE",             "放物線方程式入力",              true },
    { ".nc (NetCDF)",  "WOA/CMEMS/HYCOM",    "水温・塩分格子 (海洋環境タブ)", true },
    { ".xyz / .grd",   "GEBCO/ETOPO",        "海底地形 (海洋環境タブ)",       true },
    { ".csv (CTD)",    "CTD観測データ",       "実測プロファイル → SSP",        true },
};
const BridgeRow kUwOut[] = {
    { ".env",         "Bellhop / Kraken",    "解析条件の相互検証",              true },
    { ".shd",         "AT plotshd",          "伝搬損失場",                      true },
    { ".nc (NetCDF)", "MATLAB/Python/GIS",   "TL格子・時系列",                  true },
    { ".wav",         "ソナー信号処理",       "受信波形 (整合フィルタ検証)",     true },
    { ".h5",          "本体H5アニメ/外部",   "時系列場データ",                  true },
};
const ToolRow kUwTools[] = {
    // bellhopcxx は PATH に加えて $BELLHOPCUDA_HOME (と bin/) も探索する
    // (exeFound の特例 — GUI が実際に起動するカーネルと同じ解決規則)
    { "Bellhop (AT)",     "iop_kind_oss",  "bellhopcxx;bellhop", nullptr,
      "— (内蔵ポートもあり)" },
    { "RAM PE",           "iop_kind_oss",  "ram;rampe", nullptr,
      "内蔵PEソルバで代替 / .in書出は可" },
    { "Kraken",           "iop_kind_oss",  "krakenc;kraken", nullptr,
      "内蔵法線モードソルバで代替" },
    { "MATLAB",           "iop_kind_comm", "matlab", nullptr,
      "Python/NumPy ブリッジ (.npz/.h5) で代替" },
    { "Python+netCDF4",   "iop_kind_oss",  nullptr, "netCDF4", "—" },
};
const OssRow kUwOss[] = {
    { "—(商用少数)",
      "Bellhop/Kraken/RAM (AT一式), arlpy, UnderwaterAcoustics.jl",
      "標準ツール群がOSS — 本体ポート内蔵" },
    { "MATLAB", "Python + NumPy/SciPy/netCDF4", ".npz/.h5/.nc ブリッジ" },
};

// ── 実機のツール検出 ────────────────────────────────────────────────────────
// 実行ファイルは PATH (QStandardPaths::findExecutable)、Python モジュールは
// python3 の importlib.util.find_spec で探す。Python の確認はプロセス起動を
// 伴うので、結果をキャッシュして再スキャン時のみ取り直す。
struct ToolScanCache {
    bool scanned = false;
    QSet<QString> pymods;   // import 可能だったモジュール名
};
ToolScanCache g_toolScan;

// 検出対象の Python モジュール (全ドメインの ToolRow.pymod の合併)
const char *kPyMods = "skrf meep rayoptics netCDF4 tidy3d";

void scanPythonModules()
{
    g_toolScan.pymods.clear();
    const QString py = QStandardPaths::findExecutable("python3").isEmpty()
        ? QStandardPaths::findExecutable("python")
        : QStandardPaths::findExecutable("python3");
    if (py.isEmpty()) return;   // Python 自体が無い → 全モジュール未検出
    // 1 回の起動で全モジュールをまとめて確認する (起動コスト削減)
    QStringList args{ QStringLiteral("-c"),
                      QStringLiteral(
                          "import importlib.util,sys\n"
                          "print(' '.join(m for m in sys.argv[1:]\n"
                          "      if importlib.util.find_spec(m)))") };
    for (const QString &m : QString::fromLatin1(kPyMods).split(' '))
        args << m;
    QProcess p;
    p.start(py, args);
    if (!p.waitForFinished(3000) || p.exitCode() != 0) return;
    const QStringList found = QString::fromUtf8(p.readAllStandardOutput())
                                  .trimmed().split(' ', Qt::SkipEmptyParts);
    for (const QString &m : found) g_toolScan.pymods.insert(m);
}

bool exeFound(const char *candidates)
{
    for (const QString &name :
         QString::fromLatin1(candidates).split(';', Qt::SkipEmptyParts)) {
        if (!QStandardPaths::findExecutable(name).isEmpty()) return true;
        // bellhopcxx はカーネルと同じく $BELLHOPCUDA_HOME (直下と bin/) も見る
        if (name == QLatin1String("bellhopcxx")) {
            const QString home = qEnvironmentVariable("BELLHOPCUDA_HOME");
            if (!home.isEmpty()) {
                for (const QString &sub :
                     { QString(), QStringLiteral("bin/") }) {
                    QString full = QDir(home).absoluteFilePath(sub + name);
#ifdef Q_OS_WIN
                    full += QLatin1String(".exe");
#endif
                    if (QFileInfo::exists(full)) return true;
                }
            }
        }
    }
    return false;
}

// ── ユーザ指定パス (手動設定) ───────────────────────────────────────────────
// GUI 専用ツールや PATH 外のインストールは自動検出できないため、実行体を
// QFileDialog で選ばせて QSettings に永続化する。キーはツール名から作る
// (ドメイン間で名前は重複しないので名前が安定 ID になる)。
QString toolPathKey(const char *name)
{
    // '/' は QSettings のグループ区切りになるため潰す (現状の名前には無い)
    return QStringLiteral("interop/toolpath/")
         + QString::fromUtf8(name).replace(QLatin1Char('/'), QLatin1Char('_'));
}

QString manualToolPath(const char *name)
{
    return QSettings().value(toolPathKey(name)).toString();
}

// 検出結果: 未検出 / 自動検出 (PATH・python) / 手動設定パス
enum class Detect { NotFound, Auto, Manual };

Detect toolDetect(const ToolRow &t)
{
    // ユーザが手動設定したパスを最優先 (実在すれば検出扱い)。
    // 消えている場合は無視して自動検出へフォールバックする。
    const QString mp = manualToolPath(t.name);
    if (!mp.isEmpty() && QFileInfo(mp).isFile()) return Detect::Manual;
    if (!g_toolScan.scanned) {
        scanPythonModules();
        g_toolScan.scanned = true;
    }
    if (t.exe && exeFound(t.exe)) return Detect::Auto;
    if (t.pymod && g_toolScan.pymods.contains(QString::fromLatin1(t.pymod)))
        return Detect::Auto;
    return Detect::NotFound;
}

// ドメイン → データ束 (mock の DATA[domain] || DATA.em 相当)
struct DomainData {
    const BridgeRow *imports; int nImp;
    const BridgeRow *exports; int nExp;
    const ToolRow   *tools;   int nTools;
    const OssRow    *oss;     int nOss;
};

DomainData dataFor(ofd::Domain d)
{
    switch (d) {
    case ofd::Domain::Optical:
        return { kOptIn, 6, kOptOut, 6, kOptTools, 6, kOptOss, 3 };
    case ofd::Domain::Acoustic:
        return { kAcIn, 7, kAcOut, 5, kAcTools, 6, kAcOss, 3 };
    case ofd::Domain::Underwater:
        return { kUwIn, 5, kUwOut, 5, kUwTools, 5, kUwOss, 2 };
    default:
        return { kEmIn, 6, kEmOut, 6, kEmTools, 6, kEmOss, 3 };
    }
}

// 種別バッジは OSS / 無償 のとき ok 色 (mock: k==="OSS"||k==="無償")
bool kindIsFree(const char *kindKey)
{
    return qstrcmp(kindKey, "iop_kind_oss") == 0
        || qstrcmp(kindKey, "iop_kind_free") == 0;
}

QTableWidgetItem *monoItem(const QString &text)
{
    auto *it = new QTableWidgetItem(text);
    QFont f = it->font();
    // 実在するファミリのみ指定する (Theme が環境ごとに解決済み)
    const QString mono = Theme::monoFontFamily();
    if (!mono.isEmpty())
        f.setFamily(mono);
    f.setStyleHint(QFont::Monospace);
    it->setFont(f);
    return it;
}

QTableWidgetItem *mutedItem(const QString &text)
{
    auto *it = new QTableWidgetItem(text);
    it->setForeground(QColor("#888888"));
    return it;
}
} // namespace

// ── InteropTab ──────────────────────────────────────────────────────────────
InteropTab::InteropTab(Project *project, QWidget *parent)
    : QScrollArea(parent), m_p(project)
{
    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);

    // 🧰 インストール済みツール検出 / Detected tools
    auto *sd = new SectionBox(I18n::tr("iop_detect_title"), body);
    sd->vbox()->addWidget(hintLabel(I18n::tr("iop_detect_hint"), sd));
    m_detected = new QTableWidget(0, 4, sd);
    m_detected->setToolTip(I18n::tr("iop_probe_tip"));
    m_detected->setHorizontalHeaderLabels({ I18n::tr("iop_h_tool"),
                                            I18n::tr("iop_h_kind"),
                                            I18n::tr("iop_h_found"),
                                            I18n::tr("iop_h_alt") });
    m_detected->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_detected->horizontalHeader()->setSectionResizeMode(3, QHeaderView::Stretch);
    m_detected->verticalHeader()->setVisible(false);
    m_detected->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_detected->setWordWrap(false);
    // 手動パス設定の対象ツールを行選択で指定する
    m_detected->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_detected->setSelectionMode(QAbstractItemView::SingleSelection);
    sd->vbox()->addWidget(m_detected);
    auto *drow = new QHBoxLayout();
    auto *rescan = new QPushButton(I18n::tr("iop_rescan"), sd);
    connect(rescan, &QPushButton::clicked, this, [this] {
        g_toolScan.scanned = false;   // Python モジュールを取り直す
        rebuildDetected();
    });
    drow->addWidget(rescan);
    // ツールパスの手動設定: 表で選んだツールの実行体を QFileDialog で指定し
    // QSettings ("interop/toolpath/<ツール名>") に保存する。解除ボタンで戻せる。
    m_setPath = new QPushButton(I18n::tr("iop_setpath"), sd);
    m_setPath->setToolTip(I18n::tr("iop_setpath_tip"));
    connect(m_setPath, &QPushButton::clicked, this, &InteropTab::setManualPath);
    drow->addWidget(m_setPath);
    m_clearPath = new QPushButton(I18n::tr("iop_clearpath"), sd);
    m_clearPath->setToolTip(I18n::tr("iop_clearpath_tip"));
    connect(m_clearPath, &QPushButton::clicked,
            this, &InteropTab::clearManualPath);
    drow->addWidget(m_clearPath);
    connect(m_detected, &QTableWidget::itemSelectionChanged,
            this, &InteropTab::updatePathButtons);
    drow->addStretch(1);
    sd->vbox()->addLayout(drow);
    sd->vbox()->addWidget(hintLabel(I18n::tr("iop_policy"), sd));
    v->addWidget(sd);

    // 🔗 外部ツール連携 / Tool interoperability
    auto *sb = new SectionBox(I18n::tr("iop_bridge_title"), body);
    sb->vbox()->addWidget(hintLabel(I18n::tr("iop_bridge_hint"), sb));
    auto *segRow = new QHBoxLayout();
    m_dirImport = new QPushButton(I18n::tr("iop_import"), sb);
    m_dirImport->setCheckable(true);
    m_dirImport->setChecked(true);
    m_dirExport = new QPushButton(I18n::tr("iop_export"), sb);
    m_dirExport->setCheckable(true);
    auto *dirGroup = new QButtonGroup(this);      // <Seg> 相当 (排他トグル)
    dirGroup->setExclusive(true);
    dirGroup->addButton(m_dirImport, 0);
    dirGroup->addButton(m_dirExport, 1);
    segRow->addWidget(m_dirImport);
    segRow->addWidget(m_dirExport);
    segRow->addStretch(1);
    sb->vbox()->addLayout(segRow);

    m_bridges = new QTableWidget(0, 5, sb);
    m_bridges->setHorizontalHeaderLabels({ I18n::tr("iop_h_fmt"),
                                           I18n::tr("iop_h_target"),
                                           I18n::tr("iop_h_what"),
                                           I18n::tr("iop_h_support"), "" });
    m_bridges->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_bridges->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_bridges->verticalHeader()->setVisible(false);
    m_bridges->setEditTriggers(QAbstractItemView::NoEditTriggers);
    sb->vbox()->addWidget(m_bridges);
    sb->vbox()->addWidget(hintLabel(I18n::tr("iop_bridge_note"), sb));
    v->addWidget(sb);

    // 一括変換 / Batch conversion — 変換エンジン未実装のため実行は無効表示
    // (固定の "D:/exchange/inbox/" や存在しない ofdx-convert CLI は出さない)
    auto *sc = new SectionBox(I18n::tr("iop_batch_title"), body);
    auto *wrow = new QHBoxLayout();
    m_watchDir = new QLineEdit(sc);
    m_watchDir->setPlaceholderText(I18n::tr("iop_watch_ph"));
    wrow->addWidget(m_watchDir, 1);
    auto *watchBrowse = new QPushButton(I18n::tr("iop_browse"), sc);
    connect(watchBrowse, &QPushButton::clicked, this, [this] {
        const QString d = QFileDialog::getExistingDirectory(
            this, I18n::tr("iop_watch"), m_watchDir->text());
        if (!d.isEmpty()) m_watchDir->setText(d);
    });
    wrow->addWidget(watchBrowse);
    sc->form()->addRow(I18n::tr("iop_watch"), wrow);
    auto *ckAuto = new QCheckBox(I18n::tr("iop_auto_detect"), sc);
    ckAuto->setChecked(true);
    auto *ckLog = new QCheckBox(I18n::tr("iop_save_log"), sc);
    ckLog->setChecked(true);
    sc->form()->addRow(ckAuto);
    sc->form()->addRow(ckLog);
    auto *brow = new QHBoxLayout();
    auto *runBatch = new QPushButton(I18n::tr("iop_run_batch"), sc);
    runBatch->setEnabled(false);
    runBatch->setToolTip(I18n::tr("iop_notimpl"));
    brow->addWidget(runBatch);
    brow->addStretch(1);
    sc->vbox()->addLayout(brow);
    v->addWidget(sc);

    // スクリプトAPI連携 / Scripting bridges
    auto *ss = new SectionBox(I18n::tr("iop_script_title"), body);
    auto *srow = new QHBoxLayout();
    srow->addWidget(makeBadge("Python API", "acc", ss));
    srow->addWidget(makeBadge(I18n::tr("iop_bd_matlab"), "", ss));
    srow->addWidget(makeBadge(I18n::tr("iop_bd_jupyter"), "", ss));
    srow->addWidget(makeBadge("ParaView (.xdmf)", "", ss));
    srow->addStretch(1);
    ss->vbox()->addLayout(srow);
    ss->vbox()->addWidget(hintLabel(I18n::tr("iop_script_note"), ss));
    v->addWidget(ss);

    // OSS代替スタック / Free & open-source alternatives
    auto *so = new SectionBox(I18n::tr("iop_oss_title"), body);
    so->vbox()->addWidget(hintLabel(I18n::tr("iop_oss_hint"), so));
    m_oss = new QTableWidget(0, 3, so);
    m_oss->setHorizontalHeaderLabels({ I18n::tr("iop_h_commercial"),
                                       I18n::tr("iop_h_oss"),
                                       I18n::tr("iop_h_role") });
    m_oss->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_oss->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    m_oss->verticalHeader()->setVisible(false);
    m_oss->setEditTriggers(QAbstractItemView::NoEditTriggers);
    so->vbox()->addWidget(m_oss);
    v->addWidget(so);

    v->addStretch(1);
    setWidget(body);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);

    // ── 接続 ──
    connect(dirGroup, &QButtonGroup::idClicked, this, [this](int id) {
        m_dir = id;
        rebuildBridges();
    });
    connect(project, &Project::domainChanged, this, &InteropTab::refresh);
    connect(project, &Project::loaded, this, &InteropTab::refresh);
    refresh();
}

void InteropTab::refresh()
{
    m_updating = true;
    rebuildDetected();
    rebuildBridges();
    rebuildOss();
    m_updating = false;
}

// 🧰 インストール済みツール検出 (mock: domain 分岐の配列)
void InteropTab::rebuildDetected()
{
    const DomainData d = dataFor(m_p->activeDomain());
    m_detected->setRowCount(0);
    m_detected->setRowCount(d.nTools);
    for (int r = 0; r < d.nTools; ++r) {
        const ToolRow &t = d.tools[r];
        m_detected->setItem(r, 0, new QTableWidgetItem(QString::fromUtf8(t.name)));
        m_detected->setCellWidget(r, 1,
            badgeCell(I18n::tr(t.kindKey), kindIsFree(t.kindKey) ? "ok" : ""));
        // 検出バッジ: 手動設定パスを最優先。ツールチップに実パスを出し、
        // 設定済みなのにファイルが消えている場合はその旨も明示する。
        const QString mp = manualToolPath(t.name);
        QWidget *cell = nullptr;
        switch (toolDetect(t)) {
        case Detect::Manual:
            cell = badgeCell(I18n::tr("iop_found_manual"), "ok");
            cell->setToolTip(I18n::tr("iop_manual_at").arg(mp));
            break;
        case Detect::Auto:
            cell = badgeCell(I18n::tr("iop_found"), "ok");
            if (!mp.isEmpty())
                cell->setToolTip(I18n::tr("iop_manual_missing").arg(mp));
            break;
        default:
            cell = badgeCell(I18n::tr("iop_notfound"), "warn");
            if (!mp.isEmpty())
                cell->setToolTip(I18n::tr("iop_manual_missing").arg(mp));
            break;
        }
        m_detected->setCellWidget(r, 2, cell);
        m_detected->setItem(r, 3, mutedItem(QString::fromUtf8(t.alt)));
    }
    m_detected->resizeRowsToContents();
    m_detected->setMinimumHeight(30 * d.nTools + 38);
    updatePathButtons();    // 再構築で選択が消えるためボタン状態も追従させる
}

// 手動パス設定ボタンの有効化 (表の行選択に追従)
void InteropTab::updatePathButtons()
{
    const DomainData d = dataFor(m_p->activeDomain());
    const int r = m_detected->currentRow();
    const bool sel = (r >= 0 && r < d.nTools);
    m_setPath->setEnabled(sel);
    m_clearPath->setEnabled(sel && !manualToolPath(d.tools[r].name).isEmpty());
}

// 選択ツールの実行体を QFileDialog で指定して QSettings に保存する
void InteropTab::setManualPath()
{
    const DomainData d = dataFor(m_p->activeDomain());
    const int r = m_detected->currentRow();
    if (r < 0 || r >= d.nTools) return;
    const ToolRow &t = d.tools[r];
    const QString cur = manualToolPath(t.name);
    const QString start = cur.isEmpty() ? QString()
                                        : QFileInfo(cur).absolutePath();
    const QString f = QFileDialog::getOpenFileName(
        this, I18n::tr("iop_pick_exe").arg(QString::fromUtf8(t.name)), start);
    if (f.isEmpty()) return;    // キャンセル
    QSettings().setValue(toolPathKey(t.name), f);
    rebuildDetected();
    m_detected->setCurrentCell(r, 0);   // 再構築で消えた選択を戻す
}

// 選択ツールの手動パス指定を解除して自動検出へ戻す
void InteropTab::clearManualPath()
{
    const DomainData d = dataFor(m_p->activeDomain());
    const int r = m_detected->currentRow();
    if (r < 0 || r >= d.nTools) return;
    QSettings().remove(toolPathKey(d.tools[r].name));
    rebuildDetected();
    m_detected->setCurrentCell(r, 0);
}

// 実測・他ソルバの .sNp → 検証タブが読める参照系列 CSV。
// **読み手も書き手も既にある** (io/Touchstone) ので、ここは配線だけ。
void InteropTab::importTouchstone()
{
    const QString path = QFileDialog::getOpenFileName(
        this, I18n::tr("iop_snp_title"), QString(), I18n::tr("iop_snp_filter"));
    if (path.isEmpty()) return;

    TouchstoneData d;
    QString err;
    if (!Touchstone::read(path, &d, &err)) {
        QMessageBox::warning(this, I18n::tr("iop_snp_title"),
                             I18n::tr("iop_snp_ng").arg(err));
        return;
    }
    const QString csv = Touchstone::toCsv(d, QFileInfo(path).fileName(), &err);
    if (csv.isEmpty()) {
        QMessageBox::warning(this, I18n::tr("iop_snp_title"),
                             I18n::tr("iop_snp_ng").arg(err));
        return;
    }
    const QString outPath = tabhelp::saveTextFile(
        this, I18n::tr("iop_snp_title"),
        QFileInfo(path).completeBaseName() + QStringLiteral("_sparam.csv"),
        QStringLiteral("CSV (*.csv);;All files (*)"), csv);
    if (outPath.isEmpty()) return;     // 取り消し / 失敗

    QString msg = I18n::tr("iop_snp_ok")
        .arg(QFileInfo(path).fileName(), QString::number(d.ports),
             QString::number(d.freqHz.size()),
             QString::number(d.freqHz.first(), 'g', 6),
             QString::number(d.freqHz.last(), 'g', 6),
             QString::number(d.z0, 'g', 4), QFileInfo(outPath).fileName());
    // 第 1 列だけのファイルは、その旨を必ず言う (残りを黙って 0 にしない)
    if (d.column1Only) msg += I18n::tr("iop_snp_col1");
    QMessageBox::information(this, I18n::tr("iop_snp_title"), msg);
}

// 🔗 インポート / エクスポート形式 (dir トグルで rows を差し替え)
void InteropTab::rebuildBridges()
{
    const DomainData d = dataFor(m_p->activeDomain());
    const BridgeRow *rows = (m_dir == 0) ? d.imports : d.exports;
    const int n           = (m_dir == 0) ? d.nImp : d.nExp;
    const QString btn = I18n::tr(m_dir == 0 ? "iop_do_import" : "iop_do_export");

    m_bridges->setRowCount(0);
    m_bridges->setRowCount(n);
    for (int r = 0; r < n; ++r) {
        m_bridges->setItem(r, 0, monoItem(QString::fromUtf8(rows[r].fmt)));
        m_bridges->setItem(r, 1, new QTableWidgetItem(QString::fromUtf8(rows[r].tool)));
        m_bridges->setItem(r, 2, new QTableWidgetItem(QString::fromUtf8(rows[r].what)));
        m_bridges->setCellWidget(r, 3,
            rows[r].ok ? badgeCell(I18n::tr("iop_sup_ok"), "ok")
                       : badgeCell(I18n::tr("iop_sup_partial"), "warn"));
        auto *doBtn = new QPushButton(btn, m_bridges);
        if (rows[r].action == BridgeAction::TouchstoneImport) {
            // 読み手 (io/Touchstone) を持っている書式なので実際に取り込める
            doBtn->setToolTip(I18n::tr("iop_snp_tip"));
            connect(doBtn, &QPushButton::clicked, this,
                    &InteropTab::importTouchstone);
        } else {
            // 実処理は未実装 — 無効化して明示する (絶対規則 5)。
            // 理由は行ごとに違うので、指定があればそれを使う
            ofd::tabhelp::markNotImplemented(
                doBtn, I18n::tr(rows[r].why ? rows[r].why
                                            : tabhelp::notimpl::kParser));
        }
        m_bridges->setCellWidget(r, 4, doBtn);
    }
    m_bridges->resizeRowsToContents();
    m_bridges->setMinimumHeight(30 * n + 38);
}

// OSS代替スタック (mock: domain 分岐の配列)
void InteropTab::rebuildOss()
{
    const DomainData d = dataFor(m_p->activeDomain());
    m_oss->setRowCount(0);
    m_oss->setRowCount(d.nOss);
    for (int r = 0; r < d.nOss; ++r) {
        m_oss->setItem(r, 0,
            new QTableWidgetItem(QString::fromUtf8(d.oss[r].commercial)));
        m_oss->setItem(r, 1, mutedItem(QString::fromUtf8(d.oss[r].oss)));
        m_oss->setItem(r, 2, mutedItem(QString::fromUtf8(d.oss[r].role)));
    }
    m_oss->resizeRowsToContents();
    m_oss->setMinimumHeight(30 * d.nOss + 38);
}
