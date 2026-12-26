// ThinFilmTab.cpp
#include "ThinFilmTab.h"
#include "TabHelpers.h"
#include "../core/GlassCatalog.h"
#include "../core/Project.h"
#include "../optics/FilmNotation.h"
#include "../optics/MaterialDispersion.h"
#include "../optics/NeedleDesign.h"
#include "../optics/ThinFilmStack.h"
#include "../widgets/MiniPlot.h"
#include "../widgets/FieldHeatmap.h"
#include <QPainter>
#include "../widgets/SectionBox.h"
#include "../I18n.h"
#include "../Theme.h"

#include <QApplication>
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QFont>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QStringList>
#include <QTabWidget>
#include <QTableWidget>
#include <QThread>
#include <QVBoxLayout>

#include <algorithm>
#include <map>
#include <cmath>
#include <memory>
#include <string>
#include <utility>
#include <vector>

using namespace ofd;

// ── タブ専用語彙 (file-local 登録, 接頭辞 tfc_) ──────────────────────────────
namespace {
const bool s_i18n = [] {
    using ofd::I18n;
    // 上段
    I18n::reg("tfc_title", "薄膜多層膜設計 / Multilayer coating design",
              "Multilayer coating design");
    I18n::reg("tfc_hint",
              "特性行列法 (Abeles 行列) で R/T/A・反射位相・群遅延を厳密計算する。"
              "層構成・波長・入射角の編集は即座に反映される。"
              "膜厚の最適化は単純降下法 (局所) と遺伝的アルゴリズム (大域) の "
              "2 つから選べる (層数・材料を変えるニードル法ほかは未実装)。",
              "Reflectance, transmittance, absorptance, reflection phase and "
              "group delay are computed exactly with the characteristic-matrix "
              "(Abeles) method. Edits to the stack, wavelength and angle apply "
              "immediately. Thicknesses can be optimised either by simplex "
              "method; the needle method and other algorithms that change the "
              "layer count or materials are not implemented.");
    I18n::reg("tfc_preset", "プリセット", "Preset");
    I18n::reg("tfc_layers_n", "%1 層", "%1 layers");
    I18n::reg("tfc_target_fmt", "目標: %1", "Target: %1");
    I18n::reg("tfc_preset_note",
              "▸ プリセットは λ₀ における四分の一波長 (QWOT) 起点の設計であり、"
              "上の「目標」を満たすよう最適化した製品設計ではない。"
              "達成度は「分光特性」タブの指標と「最適化設計」タブの Merit で確認する。",
              "▸ Each preset is a quarter-wave (QWOT) starting design at λ₀, not a "
              "design optimised to meet the target above. Check the metrics on the "
              "Spectral response tab and the merit value on the Optimization tab.");

    // プリセット名
    I18n::reg("tfc_p_ar",   "ARコート (可視域)", "AR coating (visible)");
    I18n::reg("tfc_p_dbr",  "DBRミラー", "DBR mirror");
    I18n::reg("tfc_p_bpf",  "バンドパスフィルタ", "Bandpass filter");
    I18n::reg("tfc_p_dich", "ダイクロイックミラー", "Dichroic mirror");
    I18n::reg("tfc_p_heat", "熱線反射 (Low-E)", "Heat-reflective (Low-E)");
    I18n::reg("tfc_p_pol",  "薄膜偏光子 (MacNeille)",
              "Thin-film polarizer (MacNeille)");
    // プリセットの目標仕様
    I18n::reg("tfc_t_ar",   "R < 0.5% @ 450-650nm", "R < 0.5% @ 450-650nm");
    I18n::reg("tfc_t_dbr",  "R > 99.9% @ 1550nm", "R > 99.9% @ 1550nm");
    I18n::reg("tfc_t_bpf",  "T>90% @ 1530-1570, OD>4 外側",
              "T>90% @ 1530-1570, OD>4 outside");
    I18n::reg("tfc_t_dich", "R>95% <500nm, T>95% >550nm",
              "R>95% <500nm, T>95% >550nm");
    I18n::reg("tfc_t_heat", "可視T>70%, 赤外R>85%", "Visible T>70%, IR R>85%");
    I18n::reg("tfc_t_pol",  "Tp>95%, Ts<1% @45°", "Tp>95%, Ts<1% @45°");

    // サブタブ
    I18n::reg("tfc_tab_stack",  "層構成", "Layer stack");
    I18n::reg("tfc_tab_spec",   "分光特性", "Spectral response");
    I18n::reg("tfc_tab_design", "最適化設計", "Optimization");
    I18n::reg("tfc_tab_mfg",    "製造・誤差", "Manufacturing / tolerance");

    // 層構成
    I18n::reg("tfc_stack_sec", "層構成 / Layer stack", "Layer stack");
    I18n::reg("tfc_substrate", "基板", "Substrate");
    I18n::reg("tfc_sub_bk7",      "N-BK7 (Schott)", "N-BK7 (Schott)");
    I18n::reg("tfc_sub_sio2",     "溶融石英 SiO₂ (Malitson 1965)",
              "Fused silica SiO₂ (Malitson 1965)");
    I18n::reg("tfc_sub_si",       "Si (赤外, Salzberg 1957)",
              "Si (infrared, Salzberg 1957)");
    I18n::reg("tfc_sub_sapphire", "サファイア Al₂O₃ (Malitson 1962)",
              "Sapphire Al₂O₃ (Malitson 1962)");
    I18n::reg("tfc_sub_pmma",     "PMMA (樹脂, Sultanova 2009)",
              "PMMA (polymer, Sultanova 2009)");
    I18n::reg("tfc_incident", "入射媒質", "Incident medium");
    I18n::reg("tfc_inc_air", "空気 (n = 1)", "Air (n = 1)");
    I18n::reg("tfc_inc_bk7", "N-BK7 キューブ (プリズム貼合せ)",
              "N-BK7 cube (cemented prism)");
    I18n::reg("tfc_lambda0", "設計波長 λ₀ [nm]", "Design wavelength λ₀ [nm]");
    I18n::reg("tfc_c_mat",   "材料", "Material");
    I18n::reg("tfc_c_n",     "n @λ₀", "n @λ₀");
    I18n::reg("tfc_c_k",     "k", "k");
    I18n::reg("tfc_c_dphys", "物理膜厚 [nm]", "Physical thickness [nm]");
    I18n::reg("tfc_c_qwot",  "光学膜厚 n·d/λ₀", "Optical thickness n·d/λ₀");
    I18n::reg("tfc_c_role",  "役割", "Role");
    I18n::reg("tfc_r_outer", "最外層", "Outermost layer");
    I18n::reg("tfc_r_high",  "高屈折率", "High index");
    I18n::reg("tfc_r_low",   "低屈折率", "Low index");
    I18n::reg("tfc_r_sub",   "基板側", "Substrate side");
    I18n::reg("tfc_layer_add", "＋ 層を追加 (この行をクリック)",
              "+ Add a layer (click this row)");
    I18n::reg("tfc_layer_del", "選択行の層を削除", "Delete the selected layer");
    I18n::reg("tfc_layer_enable", "この層を計算に含める",
              "Include this layer in the computation");
    I18n::reg("tfc_periodic", "周期記法", "Periodic notation");
    I18n::reg("tfc_expand", "展開", "Expand");
    I18n::reg("tfc_dispersion", "材料の分散 (n の λ依存) を使用",
              "Use material dispersion (λ-dependent n)");
    I18n::reg("tfc_absorption", "吸収 (k) を考慮", "Include absorption (k)");
    I18n::reg("tfc_matsource",
              "材料 n は公刊 Sellmeier 係数 (MaterialDispersion / GlassCatalog) から。"
              "k はカタログに無いため利用者入力 (既定 0 = 無損失)。",
              "n comes from published Sellmeier coefficients (MaterialDispersion / "
              "GlassCatalog). k is not in the catalogue and is entered by the user "
              "(default 0 = lossless).");
    I18n::reg("tfc_stack_note",
              "▸ 編集できるのは材料・k・物理膜厚と各層の有効/無効。n と光学膜厚は "
              "λ₀ における計算値。層の順序は入射側 → 基板側。",
              "▸ Editable: material, k, physical thickness and the per-layer "
              "enable flag. n and the optical thickness are computed at λ₀. "
              "Layers are ordered from the incident side to the substrate.");

    // 分光特性
    I18n::reg("tfc_spec_sec", "分光特性 / Spectral response", "Spectral response");
    I18n::reg("tfc_aoi", "入射角", "Angle of incidence");
    I18n::reg("tfc_aoi_unit", "° · ", "° · ");
    I18n::reg("tfc_angle_sweep", "角度スイープ 0-60° (λ₀ 固定)",
              "Angle sweep 0-60° (at λ₀)");
    I18n::reg("tfc_split_sp", "s/p 偏光を分離", "Separate s / p polarization");
    I18n::reg("tfc_lam_range", "波長範囲", "Wavelength range");
    I18n::reg("tfc_y_rt", "R, T [%]", "R, T [%]");
    I18n::reg("tfc_y_r",  "R [%]", "R [%]");
    I18n::reg("tfc_x_lam", "λ [nm]", "λ [nm]");
    I18n::reg("tfc_x_aoi", "入射角 [°]", "Angle of incidence [°]");
    I18n::reg("tfc_c_metric", "指標", "Metric");
    I18n::reg("tfc_c_pol_s",  "s 偏光", "s-polarization");
    I18n::reg("tfc_c_pol_p",  "p 偏光", "p-polarization");
    I18n::reg("tfc_c_cond",   "評価条件", "Evaluation condition");
    I18n::reg("tfc_m_ravg",  "平均反射率 R̄", "Mean reflectance R̄");
    I18n::reg("tfc_m_rmax",  "最大反射率", "Peak reflectance");
    I18n::reg("tfc_m_rmin",  "最小反射率", "Minimum reflectance");
    I18n::reg("tfc_m_tavg",  "平均透過率 T̄", "Mean transmittance T̄");
    I18n::reg("tfc_m_amax",  "最大吸収率 A", "Peak absorptance A");
    I18n::reg("tfc_m_gdr",   "群遅延リップル (反射, P-P)",
              "Group-delay ripple (reflection, peak-to-peak)");
    I18n::reg("tfc_cond_fmt", "λ %1–%2 nm / %3°", "λ %1–%2 nm / %3°");
    I18n::reg("tfc_spec_note",
              "▸ 評価波長域 %1–%2 nm (%3 点)。前提: 各層は完全コヒーレント、"
              "基板は半無限 (裏面反射を含まない)、入射媒質は無損失。"
              "群遅延は反射位相の数値微分 τ = (λ²/2πc)·dφ/dλ。",
              "▸ Evaluated over %1–%2 nm (%3 points). Assumptions: every layer is "
              "fully coherent, the substrate is semi-infinite (no back-surface "
              "reflection) and the incident medium is lossless. The group delay is "
              "the numerical derivative of the reflection phase, "
              "τ = (λ²/2πc)·dφ/dλ.");
    I18n::reg("tfc_spec_skip",
              " 材料データの有効範囲外の %1 点は外挿せず除外した。",
              " %1 points outside the validity range of the material data were "
              "dropped rather than extrapolated.");
    I18n::reg("tfc_spec_fail",
              "⚠ この設定では計算できない — 材料データの有効範囲に入る波長が無い。"
              "波長範囲・材料・基板を見直すこと。",
              "⚠ Cannot compute with these settings — no wavelength falls inside "
              "the validity range of the material data. Revise the wavelength "
              "range, the materials or the substrate.");
    I18n::reg("tfc_na", "—", "—");
    I18n::reg("tfc_btn_rta",   "📊 R/T/A スペクトル", "📊 R/T/A spectra");
    // 吸収 A の併記。R/T は既に図に出ているので、A を足して R+T+A=1 を見せる
    I18n::reg("tfc_rta_on",  "📊 R/T/A スペクトル (A を隠す)",
                             "📊 R/T/A spectra (hide A)");
    I18n::reg("tfc_y_rta", "R / T / A [%]", "R / T / A [%]");
    I18n::reg("tfc_rta_note",
        "▸ A = 1 − R − T (特性行列法の値からエネルギー保存で求めた吸収)。"
        "この範囲での最大は s 偏光 %1 %、p 偏光 %2 % です。"
        "吸収が 0 になるのは材料の消衰係数 k がすべて 0 のとき (透明多層膜) で、"
        "その場合 A の線は 0 に張り付きます",
        "▸ A = 1 - R - T (absorptance from energy conservation on the "
        "characteristic-matrix values). Over this range the maximum is %1 % "
        "for s and %2 % for p. A stays at zero when every material has k = 0 "
        "(a transparent stack)");
    I18n::reg("tfc_btn_map",   "🌈 角度-波長マップ", "🌈 Angle-wavelength map");
    I18n::reg("tfc_map_on",    "🌈 角度-波長マップ (閉じる)",
                               "🌈 Angle-wavelength map (close)");
    I18n::reg("tfc_map_note",
        "▸ 上の図と同じ特性行列法で、波長 %1〜%2 nm × 入射角 0〜%3° を "
        "%4 × %5 点で解いた %6 のマップです (偏光は %7)。色は 0 % (青) 〜 "
        "この範囲の最大 %9 % (赤) — 反射率の低い設計でも起伏が見えるよう "
        "最大値で正規化しています (0 の意味は固定)。「横の白線が分光特性の "
        "入射角 %8°」で、その線上の値は上の曲線と同じものです",
        "▸ Map of %6 over %1 to %2 nm and 0 to %3 degrees on a %4 x %5 grid, "
        "solved with the same characteristic-matrix method as the plot above "
        "(polarisation: %7). Colour runs 0 % (blue) to 100 % (red). The "
        "white line marks the angle of incidence %8 deg used by the plot "
        "above; values along it are the same numbers. Colour is normalised to "
        "the maximum over this range, %9 %, so that low-reflectance designs "
        "still show structure; zero stays fixed at blue");
    I18n::reg("tfc_map_r", "反射率 R", "reflectance R");
    I18n::reg("tfc_map_pol_avg", "平均", "average");
    I18n::reg("tfc_map_pol_s", "s", "s");
    I18n::reg("tfc_map_fail", "マップを計算できません (層構成か波長範囲を確認)",
              "Cannot compute the map (check the stack and wavelength range)");
    I18n::reg("tfc_btn_field", "📐 電界分布 (層内)",
              "📐 Field distribution (inside the stack)");
    I18n::reg("tfc_btn_fdtd",  "🔍 FDTDで検証", "🔍 Verify with FDTD");
    I18n::reg("tfc_field_on",  "📐 電界分布 (閉じる)", "📐 Field distribution (close)");
    I18n::reg("tfc_field_x",   "表面からの深さ z [nm] (負 = 入射媒質)",
                               "depth from the surface z [nm] (negative = incident medium)");
    I18n::reg("tfc_field_y",   "|E/E0+|²", "|E/E0+|²");
    I18n::reg("tfc_field_inc", "入射媒質", "incident medium");
    I18n::reg("tfc_field_odd", "奇数層", "odd layers");
    I18n::reg("tfc_field_even","偶数層", "even layers");
    I18n::reg("tfc_field_sub", "基板", "substrate");
    I18n::reg("tfc_field_note",
        "▸ 設計波長 λ₀ = %1 nm・入射角 %2° の s 偏波で、特性行列を層の途中で"
        "打ち切って求めた電界の強さ |E/E0+|² です (E0+ = 入射波の電界。"
        "垂直入射では偏波によりません。斜入射の p 偏波は法線方向の成分を"
        "別に組み立てる必要があるので出していません)。最大 %3 (%4)、"
        "膜の表面 %5。基板は透過波だけで、裏面の反射は含みません。",
        "▸ The field strength |E/E0+|² for s polarization at the design "
        "wavelength λ₀ = %1 nm and %2° incidence, obtained by stopping the "
        "characteristic matrix partway through each layer (E0+ = incident "
        "field; at normal incidence it does not depend on polarization; p "
        "polarization at oblique incidence needs the normal component built "
        "separately, so it is not shown). Peak %3 (%4), at the film surface "
        "%5. The substrate carries the transmitted wave only; the rear-face "
        "reflection is not included.");
    I18n::reg("tfc_field_where_layer", "層 %1 の内部", "inside layer %1");
    I18n::reg("tfc_field_where_inc",   "入射媒質", "in the incident medium");
    I18n::reg("tfc_field_where_sub",   "基板", "in the substrate");
    I18n::reg("tfc_field_abs",
        "層ごとの吸収 (分布を体積で積分): %1 — 合計 %2 % (特性行列法の "
        "1 − R − T = %3 %)",
        "absorption per layer (volume integral of the distribution): %1 — "
        "total %2 % (characteristic matrix 1 − R − T = %3 %)");
    I18n::reg("tfc_field_lossless", "どの層も無損失 (k = 0) なので層内の吸収はありません",
                                    "every layer is lossless (k = 0), so nothing is absorbed in the stack");
    I18n::reg("tfc_field_fail",
        "λ₀ = %1 nm で層構成を作れないため (材料データの範囲外など) 描けません",
        "cannot be drawn: the stack cannot be built at λ₀ = %1 nm "
        "(outside the material data, for example)");

    // 最適化設計
    I18n::reg("tfc_design_sec", "最適化設計 / Optimization", "Optimization");
    I18n::reg("tfc_method", "手法", "Method");
    I18n::reg("tfc_m_simplex", "単純降下法", "Simplex descent");
    I18n::reg("tfc_m_needle",  "ニードル法 (層追加)", "Needle method (layer insertion)");
    I18n::reg("tfc_m_tunnel",  "トンネル法 (大域)", "Tunneling method (global)");
    I18n::reg("tfc_m_ga",      "遺伝的アルゴリズム", "Genetic algorithm");
    I18n::reg("tfc_vars", "変数", "Variables");
    I18n::reg("tfc_v_thick", "各層の膜厚", "Thickness of each layer");
    I18n::reg("tfc_v_count", "層数 (ニードル)", "Layer count (needle)");
    I18n::reg("tfc_v_mat",   "材料選択 (離散)", "Material choice (discrete)");
    I18n::reg("tfc_targets", "ターゲット", "Targets");
    I18n::reg("tfc_c_lamrange", "λ範囲 [nm]", "λ range [nm]");
    I18n::reg("tfc_c_quantity", "量", "Quantity");
    I18n::reg("tfc_c_pol", "偏光", "Polarization");
    I18n::reg("tfc_c_goal",     "目標 [%]", "Goal [%]");
    I18n::reg("tfc_c_tol",      "許容 [%]", "Tolerance [%]");
    I18n::reg("tfc_c_weight",   "重み", "Weight");
    I18n::reg("tfc_run_opt", "▶ 最適化実行", "▶ Run optimization");
    I18n::reg("tfc_merit_fmt", "Merit = %1  (現在の層構成の実計算値 / %2 点で評価)",
              "Merit = %1  (computed for the present stack over %2 points)");
    I18n::reg("tfc_merit_na", "Merit = — (評価できない: ターゲット帯域に"
                              "計算可能な波長が無い)",
              "Merit = — (cannot evaluate: no computable wavelength in the "
              "target bands)");
    I18n::reg("tfc_merit_note",
              "▸ Merit はターゲット表と現在の層構成から実計算した値 "
              "(F = √(Σw((Q−目標)/許容)²/Σw)、Furman & Tikhonravov 1992)。"
              "F ≤ 1 が「平均して許容内」。「最適化実行」は膜厚だけを動かす"
              "シンプレックス法 (Nelder-Mead 1965) で、改善したときだけ層構成に"
              "書き戻す。手法は単純降下法 (Nelder-Mead 1965) と遺伝的アルゴリズム "
              "(実数値 GA。初期値を集団に入れエリート保存するので、今より悪い結果は "
              "返らない)、層を差し込んで層数を変えるニードル法 (Tikhonravov 他 1996) の "
              "3 つ。単純降下法とニードル法には材料の選び直しを"
              "組み合わせられる。tunneling は未実装。",
              "▸ The merit value is computed from the target table and the present "
              "stack (F = √(Σw((Q−goal)/tol)²/Σw), Furman & Tikhonravov 1992); "
              "F ≤ 1 means \"within tolerance on average\". \"Run optimisation\" "
              "offers the simplex method (Nelder-Mead 1965) and a real-coded "
              "genetic algorithm (which keeps the present design in the "
              "population and preserves the elite, so it never returns something "
              "worse), both moving the layer thicknesses only and writing the "
              "result back only when it improves, plus the needle method "
              "(Tikhonravov et al. 1996), which inserts layers. Simplex descent "
              "and the needle method can be combined with the material choice. "
              "Tunneling is not implemented.");
    I18n::reg("tfc_q_r", "R", "R");
    I18n::reg("tfc_q_t", "T", "T");
    I18n::reg("tfc_pol_avg", "無偏光", "unpolarized");
    I18n::reg("tfc_pol_s", "s", "s");
    I18n::reg("tfc_pol_p", "p", "p");

    // 製造・誤差
    I18n::reg("tfc_mfg_sec", "製造誤差・歩留まり / Manufacturing tolerance",
              "Manufacturing tolerance and yield");
    I18n::reg("tfc_depo", "成膜法", "Deposition process");
    I18n::reg("tfc_d_eb",   "EB蒸着", "E-beam evaporation");
    I18n::reg("tfc_d_ibs",  "IBS (高精度)", "IBS (high precision)");
    I18n::reg("tfc_d_ald",  "ALD", "ALD");
    I18n::reg("tfc_d_sput", "スパッタ", "Sputtering");
    I18n::reg("tfc_thickerr", "膜厚誤差", "Thickness error");
    I18n::reg("tfc_thickerr_unit", "% (1σ, ランダム)", "% (1σ, random)");
    I18n::reg("tfc_systematic", "系統誤差 (成膜レートドリフト)",
              "Systematic error (deposition-rate drift)");
    I18n::reg("tfc_correlated", "層間の誤差相関", "Layer-to-layer error correlation");
    I18n::reg("tfc_corr_note",
              "層間の誤差相関 ρ は、層ごとの相対誤差を "
              "e = σ(√ρ·共通 + √(1−ρ)·層固有) と分ける等相関モデルです。"
              "1 層あたりのばらつきは ρ に依らず σ のままで、層どうしの "
              "相関係数が ρ になります。ρ = 0 は層ごとに独立 (チェックを "
              "外したときと同じ)、ρ = 1 は全層が同じ相対誤差 (純粋な "
              "レートドリフト)。「系統誤差」はこれとは別に足す共通ドリフトです。",
              "The layer-to-layer error correlation rho splits each layer's "
              "relative error as e = sigma(sqrt(rho)*common + "
              "sqrt(1-rho)*per-layer). The spread of a single layer stays "
              "sigma whatever rho is; what rho sets is the correlation "
              "between layers. rho = 0 means independent layers (the same as "
              "leaving the box unchecked) and rho = 1 means every layer takes "
              "the same relative error (a pure rate drift). The systematic "
              "error is a separate common drift added on top.");
    I18n::reg("tfc_indexerr", "屈折率のばらつき", "Index scatter");
    I18n::reg("tfc_indexerr_unit", "% (1σ, 相対値)", "% (1σ, relative)");
    I18n::reg("tfc_index_common", "同じ材料の層は共通", "Shared by layers of one material");
    I18n::reg("tfc_index_note",
              "▸ 屈折率のばらつきは、各層の n を全波長で同じ比率だけ変えます "
              "(分散の形と消衰係数は設計のまま)。「共通」は材料ごとに 1 つのずれ "
              "(成膜条件のずれ)、外すと層ごとに独立です。水晶振動子は幾何膜厚で"
              "止めるので光学膜厚がずれ、光学モニタは膜厚で補います。装置の実績値を"
              "入れてください。0 なら考えません。",
              "▸ Index scatter changes n of each layer by the same ratio at every "
              "wavelength (the shape of the dispersion and the extinction stay as "
              "designed). “Shared” uses one deviation per material (a shift of the "
              "process); otherwise every layer is independent. The quartz crystal "
              "stops at the geometric thickness, so the optical thickness is off; "
              "the optical monitor makes up for it with the thickness. Enter the "
              "value your coater achieves; 0 leaves it out.");
    I18n::reg("tfc_index_bad",
              "歩留まり — (計算できない: 屈折率のばらつきは 0 以上の数で入れて"
              "ください)",
              "Yield — (cannot compute: the index scatter must be a number, "
              "0 or more)");
    I18n::reg("tfc_yield_index_c", " [屈折率のばらつき 1σ = %1% / 同じ材料は共通]",
              " [index scatter 1 sigma = %1% / shared per material]");
    I18n::reg("tfc_yield_index_i", " [屈折率のばらつき 1σ = %1% / 層ごとに独立]",
              " [index scatter 1 sigma = %1% / layers independent]");
    I18n::reg("tfc_yield_model", "[前提: 膜厚誤差 1σ = %1%",
              "[assumed: thickness error 1 sigma = %1%");
    I18n::reg("tfc_yield_sys", " + 系統ドリフト", " + systematic drift");
    I18n::reg("tfc_yield_indep", " / 層間は独立]", " / layers independent]");
    I18n::reg("tfc_yield_corr", " / 層間の相関 ρ = %1]",
              " / layer correlation rho = %1]");
    I18n::reg("tfc_yield_nominal_fail",
              " ※ 誤差ゼロの公称設計 (Merit %1) がすでに許容外の点を含むため、"
              "歩留まりの低さは製造誤差ではなく設計が原因です "
              "(膜厚誤差を小さくしても上がりません)。",
              " Note: the nominal design itself (merit %1) already has points "
              "outside tolerance, so the low yield comes from the design, not "
              "from manufacturing scatter (reducing the thickness error will "
              "not raise it).");
    I18n::reg("tfc_monitor", "モニタリング", "Monitoring");
    I18n::reg("tfc_mon_quartz",  "水晶振動子", "Quartz crystal");
    I18n::reg("tfc_mon_optical", "光学モニタ", "Optical monitor");
    I18n::reg("tfc_mon_both",    "併用", "Both");
    I18n::reg("tfc_run_mc", "▶ モンテカルロ (1000回)", "▶ Monte Carlo (1000 runs)");
    I18n::reg("tfc_yield_pending", "歩留まり — (モンテカルロ未実行)",
              "Yield — (Monte Carlo not run)");
    I18n::reg("tfc_yield_fmt", "歩留まり %1% (%2/%3 試行が全ターゲット帯域で許容内)",
              "Yield %1% (%2 of %3 trials within tolerance in every target band)");
    I18n::reg("tfc_yield_fail", "歩留まり — (計算できない: ターゲット帯域に"
                                "計算可能な波長が無い)",
              "Yield — (cannot compute: no computable wavelength in the target "
              "bands)");
    I18n::reg("tfc_sens_fmt", "最も敏感な層: #%1 (%2) — 感度 %3 %/nm "
                              "(ターゲット帯域平均, Δd = ±%4 nm の中心差分)",
              "Most sensitive layer: #%1 (%2) — sensitivity %3 %/nm (mean over the "
              "target bands, central difference with Δd = ±%4 nm)");
    I18n::reg("tfc_sens_na", "膜厚感度 — (評価できない)",
              "Thickness sensitivity — (cannot evaluate)");
    I18n::reg("tfc_mc_note",
              "▸ 合格判定は「全ターゲット帯域の全サンプル点で |値 − 目標| ≤ 許容」。"
              "膜厚誤差は 1σ の相対値を全層へ独立に適用し、系統誤差を有効にすると"
              "全層共通のドリフト (同じ 1σ) を加算する。乱数は固定 seed なので"
              "同じ設定なら同じ結果になる。",
              "▸ A trial passes when |value − goal| ≤ tolerance holds at every "
              "sampled wavelength of every target band. The thickness error is "
              "applied independently to each layer as a relative 1σ value; the "
              "systematic option adds one common drift (same 1σ) to all layers. "
              "The random seed is fixed, so identical settings give identical "
              "results.");
    I18n::reg("tfc_mfg_unwired",
              "▸ 成膜法の選択はモンテカルロに反映されません (未実装)。膜厚誤差は"
              "装置の実績値を入れてください。",
              "▸ The deposition process is not used by the Monte Carlo (not "
              "implemented). Enter the thickness error your coater achieves.");
    I18n::reg("tfc_mon_lam", "モニタ波長", "Monitor wavelength");
    I18n::reg("tfc_mon_lam_unit", "nm (空欄 = λ₀)", "nm (blank = λ₀)");
    I18n::reg("tfc_mon_sig", "透過率の読みの誤差", "Transmittance reading error");
    I18n::reg("tfc_mon_sig_unit", "% (1σ, 絶対値)", "% (1σ, absolute)");
    I18n::reg("tfc_mon_note",
              "▸ 水晶振動子は上の「膜厚誤差」で各層を止めます。光学モニタは"
              "基板側の層から順に、成膜中の膜の透過率 (垂直入射・真空側・裏面反射"
              "なし) が設計の停止位置に来たところで止めます。前の層の誤差を次の層が"
              "打ち消すので、膜厚の誤差が大きくてもモニタ波長の特性は保たれやすく"
              "なります。膜厚誤差・系統誤差・相関は光学モニタの層には効きません。"
              "併用は、設計値で見積もった誤差の小さい方を層ごとに選びます。"
              "モニタ波長で吸収のある層は常に水晶振動子で止めます。"
              "モニタ波長の誤差と帯域幅は含みません。",
              "▸ The quartz crystal stops every layer with the thickness error "
              "above. The optical monitor works up from the substrate and stops "
              "each layer when the transmittance of the growing film (normal "
              "incidence from vacuum, no back-surface reflection) reaches its "
              "design stop position. The next layer cancels the error of the "
              "previous one, so the response at the monitor wavelength tends to "
              "survive even large thickness errors. The thickness error, drift "
              "and correlation do not act on optically stopped layers. “Both” "
              "picks, layer by layer, the method with the smaller error "
              "estimated from the design. Layers that absorb at the monitor "
              "wavelength are always stopped by the crystal. The "
              "monitor's wavelength error and bandwidth are not included.");
    I18n::reg("tfc_yield_opt",
              "[前提: 光学モニタ λm = %1 nm, 読みの誤差 1σ = %2% / 光学 %3 層・"
              "水晶 %4 層 / 膜厚誤差の実効値 %5%]",
              "[assumed: optical monitor λm = %1 nm, reading error 1 sigma = "
              "%2% / %3 optical, %4 quartz layers / rms thickness error %5%]");
    I18n::reg("tfc_yield_qpart", " [水晶の層: 膜厚誤差 1σ = %1%",
              " [quartz layers: thickness error 1 sigma = %1%");
    I18n::reg("tfc_yield_blind",
              " ※ %1 層は信号がほとんど動かず、この波長では止め時が決まりません "
              "(モニタ波長を変えるか「併用」にしてください)。",
              " Note: the signal of %1 layer(s) barely moves, so they cannot be "
              "stopped at this wavelength (change the monitor wavelength or use "
              "“Both”).");
    I18n::reg("tfc_mon_fail",
              "歩留まり — (計算できない: モニタ波長か読みの誤差が不正、または"
              "その波長に材料データが無い)",
              "Yield — (cannot compute: invalid monitor wavelength or reading "
              "error, or no material data at that wavelength)");
    I18n::reg("tfc_btn_recipe", "📄 成膜レシピ書出 (装置向け)",
              "📄 Export deposition recipe (for the coater)");
    I18n::reg("tfc_btn_sens", "📊 感度解析", "📊 Sensitivity analysis");

    // 周期記法の展開
    I18n::reg("tfc_expand_tip",
              "周期記法を層構成へ展開します。記号への材料割当 (H=Si3N4 など) と、"
              "λ₀ を変えるなら @ 波長 も書いてください。",
              "Expands the shorthand into a layer stack. Give a material for "
              "every symbol (e.g. H=Si3N4), and '@ <wavelength>' if λ₀ changes.");
    I18n::reg("tfc_expand_title", "周期記法の展開", "Expand shorthand notation");
    I18n::reg("tfc_expand_bad", "記法を解釈できません: %1",
              "Cannot parse the notation: %1");
    I18n::reg("tfc_expand_nomat",
              "記号 '%1' に材料が割り当てられていません "
              "(例: 末尾に「%1=SiO2」と書く)。層構成は変更していません。",
              "No material is assigned to the symbol '%1' (add e.g. \"%1=SiO2\" "
              "at the end). The stack was left unchanged.");
    I18n::reg("tfc_expand_badmat",
              "材料 '%1' の屈折率が %2 nm で得られません "
              "(材料表に無いか、分散式の有効範囲外)。層構成は変更していません。",
              "The refractive index of '%1' is not available at %2 nm (unknown "
              "material, or outside the validity range of its dispersion "
              "formula). The stack was left unchanged.");

    // 膜厚最適化
    I18n::reg("tfc_run_opt_tip",
              "ターゲット表の Merit を最小化するように膜厚だけを動かします "
              "(手法は上で選べます)。改善したときだけ層構成へ書き戻します。",
              "Minimises the merit value of the target table by moving the layer "
              "thicknesses only (pick the method above). The stack is updated only when "
              "the merit improves.");
    I18n::reg("tfc_opt_title", "膜厚最適化", "Thickness optimisation");
    I18n::reg("tfc_opt_novar",
              "「膜厚」にチェックを入れてください (動かせる変数がありません)。",
              "Tick \"thickness\" — there is no variable to move.");
    I18n::reg("tfc_opt_nolayer", "有効な層がありません。",
              "There is no enabled layer.");
    I18n::reg("tfc_opt_notarget", "ターゲットが 1 行もありません。",
              "The target table is empty.");
    I18n::reg("tfc_opt_fail",
              "最適化できません (ターゲット帯域に計算可能な波長が無い)。",
              "Cannot optimise: no computable wavelength in the target bands.");
    I18n::reg("tfc_opt_noimprove",
              "Merit = %1 から改善しませんでした。層構成は変更していません "
              "(層数や材料を変える手法が要ります)。",
              "No improvement over merit = %1, so the stack was left unchanged "
              "(a method that changes the layer count or the materials would be "
              "needed).");
    I18n::reg("tfc_opt_done", "Merit %1 → %2 (%3 反復, %4)",
              "Merit %1 → %2 (%3 iterations, %4)");
    I18n::reg("tfc_opt_conv", "収束", "converged");
    I18n::reg("tfc_opt_maxiter", "反復上限", "iteration limit reached");
    I18n::reg("tfc_method_hint",
              "単純降下法 (Nelder-Mead) は初期値の近くの谷を降ります — "
              "速く、乱数を使わないので何度実行しても同じ結果です。"
              "遺伝的アルゴリズムは初期膜厚の ±50% の範囲を広く探します — "
              "初期集団の 1 個体目が今の膜厚で、最良個体を必ず残すので "
              "「今より悪い結果は返りません」。乱数は種から決まるので "
              "同じ設計・同じ種なら同じ結果です。大域探索のあとに単純降下法を "
              "かけると細かく詰められます。"
              "ニードル法は「ここに薄い層を差し込んだら良くなるか」を全層の"
              "深さ方向に調べ、良くなる場所へ層を入れて膜厚を追い込む、を"
              "繰り返します。使う材料は今の層構成にあるもの (「材料選択」を入れると"
              "候補の材料も) で、2 種類以上が要ります。1〜2 枚の薄い膜からでは入れる場所が"
              "見つからないことがあり、そのときは厚めの層から始めてください。",
              "Simplex descent (Nelder-Mead) walks down the valley nearest the "
              "starting point: it is fast and uses no random numbers, so it "
              "gives the same answer every time. The genetic algorithm "
              "searches broadly within 50% of the current thicknesses: the "
              "first individual is the present design and the best individual "
              "always survives, so it never returns something worse than what "
              "you have. Its random numbers come from a seed, so the same "
              "design and seed reproduce the same result. Running simplex "
              "descent after the global search refines it further. "
              "The needle method checks, through the depth of every layer, "
              "whether inserting a thin layer there would help, inserts one "
              "where it does, refines the thicknesses, and repeats. It uses "
              "the materials already in the stack (plus the candidates when "
              "“Material choice” is on), so at least two are needed. Starting from one or two thin films it may find no "
              "place to insert; start from thicker layers in that case.");
    I18n::reg("tfc_mat_cand", "材料の候補", "Candidate materials");
    I18n::reg("tfc_mat_note",
              "「材料選択」を入れると、1 層ずつ候補の材料に替えて全層の膜厚を"
              "追い込み、最も良くなる入れ替えを改善しなくなるまで繰り返します。"
              "単純降下法と組むと層数は増えず、ニードル法と組むと入れ替えの後に"
              "候補の材料の層も差し込みます。今の層の材料は常に候補に入ります。"
              "候補の屈折率は公刊の代表値で、消衰係数は 0 とします (薄膜の値は"
              "成膜条件で変わります)。1 層ずつの探索なので、最良の組み合わせとは"
              "限りません。遺伝的アルゴリズムとは併用できません。",
              "With “Material choice” on, each layer in turn is replaced by a "
              "candidate material, all thicknesses are refined, and the best "
              "replacement is kept until none helps. Combined with simplex "
              "descent the layer count never grows; combined with the needle "
              "method, layers of the candidate materials are then inserted as "
              "well. The materials already in the stack are always candidates. "
              "Candidate indices are published reference values with zero "
              "extinction (real films depend on the process). The search "
              "changes one layer at a time, so the result need not be the best "
              "combination. It cannot be combined with the genetic algorithm.");
    I18n::reg("tfc_mat_one",
              "選べる材料が 1 種類しかありません。「材料の候補」に印を付けて"
              "ください。",
              "Only one material is available. Tick some candidate materials.");
    I18n::reg("tfc_mat_skipped",
              "屈折率データがターゲットの波長範囲を覆わないため除いた候補: %1",
              "Candidates left out because their index data does not cover the "
              "target wavelengths: %1");
    I18n::reg("tfc_mat_swaps", "材料の入れ替え %1 回で Merit %2 まで。",
              "%1 material replacements brought the merit to %2.");
    I18n::reg("tfc_mat_apply",
              "Merit %1 → %2\n材料の入れ替え %3 回、層数 %4 → %5\n"
              "膜厚だけの追い込みでは %6 まで。\n新しい層構成: %7\n\n"
              "層構成を置き換えますか?",
              "Merit %1 → %2\n%3 material replacements, layers %4 → %5\n"
              "Thickness refinement alone reached %6.\nNew stack: %7\n\n"
              "Replace the stack?");
    I18n::reg("tfc_mat_s_gain",
              "どの 1 層を替えても Merit の改善が 1 % に届かない",
              "replacing any single layer gains less than 1 % of the merit");
    I18n::reg("tfc_mat_s_lim", "入れ替え回数の上限 (%1 回) に達した",
              "the replacement limit (%1) was reached");
    I18n::reg("tfc_ndl_running", "設計を計算中…", "Running the design search…");
    I18n::reg("tfc_ndl_mats",
              "ニードル法には 2 種類以上の材料が要ります。差し込む材料は今の"
              "層構成から選ぶので、使いたい材料の層を 1 枚足してください。",
              "The needle method needs at least two materials. It picks the "
              "material to insert from the present stack, so add one layer of "
              "the material you want to use.");
    I18n::reg("tfc_ndl_disabled",
              "無効にした層があります。層を差し込むと並びが変わり、無効の層を"
              "戻す位置が決まらなくなるので、有効にするか削除してください。",
              "Some layers are disabled. Inserting layers changes the order, so "
              "there would be no defined place to put them back: enable or "
              "delete them first.");
    I18n::reg("tfc_ndl_stale",
              "計算中に設計が変わったので、結果は捨てました。",
              "The design changed during the run, so the result was "
              "discarded.");
    I18n::reg("tfc_ndl_internal", "設計の計算が内部エラーで止まりました: %1",
              "The design run stopped with an internal error: %1");
    I18n::reg("tfc_ndl_apply",
              "Merit %1 → %2\n層数 %3 → %4 (挿入 %5 回)\n"
              "膜厚だけの追い込みでは %6 まで。\n終了の理由: %7\n\n"
              "層構成を置き換えますか?",
              "Merit %1 → %2\nLayers %3 → %4 (%5 insertions)\n"
              "Thickness refinement alone reached %6.\nStopped because: %7\n\n"
              "Replace the stack?");
    I18n::reg("tfc_ndl_none",
              "Merit = %1 から改善しませんでした。層構成は変更していません。\n"
              "終了の理由: %2",
              "No improvement over merit = %1, so the stack was left "
              "unchanged.\nStopped because: %2");
    I18n::reg("tfc_ndl_s_opt",
              "薄い層を入れて良くなる場所がもう無い",
              "no place is left where a thin layer would help");
    I18n::reg("tfc_ndl_s_gain",
              "入れても Merit の改善が 1 % に届かない",
              "a further insertion gains less than 1 % of the merit");
    I18n::reg("tfc_ndl_s_layers", "層数の上限 (%1 層) に達した",
              "the layer limit (%1) was reached");
    I18n::reg("tfc_ndl_s_ins", "挿入回数の上限 (%1 回) に達した",
              "the insertion limit (%1) was reached");
    // GA は収束判定を持たないので「収束」とは言わない
    I18n::reg("tfc_opt_done_ga", "Merit %1 → %2 (%3 世代, 種 %4)",
              "Merit %1 -> %2 (%3 generations, seed %4)");
    I18n::reg("tfc_opt_noimprove_ga",
              "Merit %1 のままでした。今より良い膜厚が範囲内に見つからな"
              "かったので、設計は変えていません (探索範囲や種を変えると"
              "別の谷に届くことがあります)。",
              "The merit stayed at %1. No better thickness was found inside "
              "the search range, so the design was left unchanged (a "
              "different range or seed may reach a different valley).");

    // 成膜レシピ / 感度一覧
    I18n::reg("tfc_recipe_title", "成膜レシピを保存", "Save the deposition recipe");
    I18n::reg("tfc_recipe_filter", "CSV (*.csv);;すべてのファイル (*)",
              "CSV (*.csv);;All files (*)");
    I18n::reg("tfc_sens_title", "膜厚感度 (層別)", "Thickness sensitivity by layer");
    I18n::reg("tfc_sens_head",
              "各層の膜厚を ±0.5 nm 動かしたときの対象量の変化 "
              "(ターゲット帯域の平均, 中心差分)。太字が最も敏感な層。",
              "Change of the target quantity when each layer moves by ±0.5 nm "
              "(mean over the target bands, central difference). The most "
              "sensitive layer is shown in bold.");
    I18n::reg("tfc_sens_note",
              "▸ 無効にした層は最適化・感度・歩留まりのいずれにも含めていません。",
              "▸ Disabled layers are excluded from the optimisation, the "
              "sensitivity and the yield alike.");
    I18n::reg("tfc_sens_fail",
              "感度を評価できません (ターゲット帯域に計算可能な波長が無い)。",
              "Cannot evaluate the sensitivity: no computable wavelength in the "
              "target bands.");
    I18n::reg("tfc_c_layer", "層", "Layer");
    I18n::reg("tfc_c_sens", "感度 [%/nm]", "Sensitivity [%/nm]");
    return true;
}();

// ── 材料 (公刊分散) の解決 ──────────────────────────────────────────────────
// 材料 id が "glass:<銘柄>" なら core/GlassCatalog、それ以外は
// optics/MaterialDispersion (公刊 Sellmeier) を引く。どちらも有効範囲外では
// false を返し、値を書き換えない (外挿した「それらしい値」を作らない)。
QString glassPrefix() { return QStringLiteral("glass:"); }
// Schott N-BK7 データシートの分散式適用範囲 (0.30–2.50 μm)。GlassCatalog は
// 範囲を持たないのでここで制限する。
const double kGlassLamMinUm = 0.30;
const double kGlassLamMaxUm = 2.50;
// 円周率 (MSVC は M_PI を既定で定義しないので自前で持つ)
const double kPi = 3.14159265358979323846;

bool indexOf(const QString &id, double lam_nm, double &n)
{
    if (!(lam_nm > 0.0)) return false;
    const double um = lam_nm / 1000.0;
    if (id.startsWith(glassPrefix())) {
        if (um < kGlassLamMinUm || um > kGlassLamMaxUm) return false;
        const QString name = id.mid(glassPrefix().size());
        for (const Glass &g : GlassCatalog::all())
            if (g.name == name && g.hasSellmeier()) {
                const double v = g.n(um);
                if (!(v > 0.0)) return false;
                n = v;
                return true;
            }
        return false;
    }
    return optics::refractiveIndex(id.toUtf8().constData(), um, n);
}

// 表示名 (材料 id → 短い表示)
QString matLabel(const QString &id)
{
    if (id.startsWith(glassPrefix())) return id.mid(glassPrefix().size());
    return id;
}

// ── プリセット ──────────────────────────────────────────────────────────────
struct PresetDef {
    const char *key, *nameKey, *targetKey;
    double lam0;              // 設計波長 λ₀ [nm]
    double lamMin, lamMax;    // 表示波長範囲 [nm]
    double aoi;               // 入射角 [deg] (macneille なら計算値で上書き)
    bool   macneille;
    int    incident;          // 入射媒質 combo index (0=空気 1=N-BK7)
    int    substrate;         // 基板 combo index
    const char *hi, *lo;      // 高 / 低屈折率材料 id
};

// 高/低屈折率材料は MaterialDispersion に公刊 Sellmeier がある材料から選ぶ。
// TiO₂ は 0.43–1.5 μm でしか係数が定義されていないので可視のみに使う。
const PresetDef kPresets[6] = {
    { "ar",   "tfc_p_ar",   "tfc_t_ar",    550,  400,  800,  0, false, 0, 0,
      "Si3N4", "SiO2" },
    { "dbr",  "tfc_p_dbr",  "tfc_t_dbr",  1550, 1300, 1800,  0, false, 0, 0,
      "Si3N4", "SiO2" },
    { "bpf",  "tfc_p_bpf",  "tfc_t_bpf",  1550, 1450, 1650,  0, false, 0, 0,
      "Si3N4", "SiO2" },
    { "dich", "tfc_p_dich", "tfc_t_dich",  500,  430,  780, 45, false, 0, 0,
      "TiO2",  "SiO2" },
    { "heat", "tfc_p_heat", "tfc_t_heat", 1400,  400, 2200,  0, false, 0, 0,
      "Si3N4", "SiO2" },
    { "pol",  "tfc_p_pol",  "tfc_t_pol",  1550, 1450, 1650, 45, true,  1, 0,
      "Si3N4", "SiO2" },
};

// 層 1 枚のプリセット記述 (光学膜厚 n·d/λ₀ で与える。0.25 = 四分の一波長)
struct PLayer { const char *mat; double qwot; };

// 各プリセットの層構成 (入射側 → 基板側)。すべて古典的な四分の一波長設計:
//   AR    : W コート (L λ/4 · H λ/2 · M λ/4) — Macleod 4th ed. §4.3
//   DBR   : (H L)^12 H の四分の一波長積層 — Macleod §5.2
//   BPF   : 単一空洞ファブリペロー (H L)^4 H · 2L · H (L H)^4 — Macleod §7.2
//   Dich  : (H L)^9 の四分の一波長積層
//   Low-E : (H L)^4 H の四分の一波長積層 (赤外反射)
//   Pol   : (H L)^10 H を MacNeille 角で使う
std::vector<PLayer> presetLayers(int idx)
{
    const PresetDef &P = kPresets[idx];
    std::vector<PLayer> v;
    auto H = [&](double q) { v.push_back({ P.hi, q }); };
    auto L = [&](double q) { v.push_back({ P.lo, q }); };
    switch (idx) {
    case 0:                                       // AR (W コート)
        L(0.25); H(0.50); v.push_back({ "Al2O3", 0.25 });
        break;
    case 1:                                       // DBR
        for (int i = 0; i < 12; ++i) { H(0.25); L(0.25); }
        H(0.25);
        break;
    case 2:                                       // バンドパス (単一空洞)
        for (int i = 0; i < 4; ++i) { H(0.25); L(0.25); }
        H(0.25); L(0.50); H(0.25);
        for (int i = 0; i < 4; ++i) { L(0.25); H(0.25); }
        break;
    case 3:                                       // ダイクロイック
        for (int i = 0; i < 9; ++i) { H(0.25); L(0.25); }
        break;
    case 4:                                       // Low-E
        for (int i = 0; i < 4; ++i) { H(0.25); L(0.25); }
        H(0.25);
        break;
    default:                                      // 偏光子
        for (int i = 0; i < 10; ++i) { H(0.25); L(0.25); }
        H(0.25);
        break;
    }
    return v;
}

// ターゲット (プリセットの「目標」を数値化したもの。goal/tol は %)
struct PTarget {
    double lam0, lam1;
    int    quantity;   // 0=R 1=T
    int    pol;        // 0=無偏光 1=s 2=p
    double goal, tol, weight;
    int    samples;
};

std::vector<PTarget> presetTargets(int idx)
{
    switch (idx) {
    case 0: return { { 450, 650, 0, 0,   0.0,  0.5, 1.0, 21 },
                     { 700, 750, 0, 0,   0.0,  2.0, 0.3, 11 } };
    case 1: return { { 1540, 1560, 0, 0, 100.0, 0.1, 1.0, 11 } };
    // OD > 4 は透過率 10⁻⁴ = 0.01 %
    case 2: return { { 1530, 1570, 1, 0, 100.0, 10.0, 1.0, 21 },
                     { 1450, 1500, 1, 0,   0.0,  0.01, 0.3, 11 } };
    case 3: return { { 430, 500, 0, 0, 100.0, 5.0, 1.0, 11 },
                     { 550, 700, 1, 0, 100.0, 5.0, 1.0, 11 } };
    case 4: return { { 400,  700, 1, 0, 100.0, 30.0, 1.0, 11 },
                     { 1200, 1600, 0, 0, 100.0, 15.0, 1.0, 11 } };
    default: return { { 1500, 1600, 1, 2, 100.0, 5.0, 1.0, 11 },
                      { 1500, 1600, 1, 1,   0.0, 1.0, 1.0, 11 } };
    }
}

// バッジ (mock の .badge ok / warn / err / acc)
QString badgeCss(const char *kind)
{
    QString css = "border-radius:3px; padding:1px 6px; font-size:11px;";
    if (qstrcmp(kind, "ok") == 0)        css += "background:#DFF6DD; color:#0F7B0F;";
    else if (qstrcmp(kind, "warn") == 0) css += "background:#FFF4CE; color:#9D5D00;";
    else if (qstrcmp(kind, "err") == 0)  css += "background:#FDE7E9; color:#B91C1C;";
    else if (qstrcmp(kind, "acc") == 0)  css += "background:#DEECF9; color:#0078D4;";
    else                                 css += "background:palette(midlight);";
    return css;
}

QLabel *makeBadge(const QString &text, const char *kind, QWidget *parent)
{
    auto *b = new QLabel(text, parent);
    b->setTextFormat(Qt::PlainText);
    b->setStyleSheet(badgeCss(kind));
    return b;
}

QLabel *hintLabel(const QString &text, QWidget *parent)
{
    auto *l = new QLabel(text, parent);
    l->setTextFormat(Qt::PlainText);
    l->setWordWrap(true);
    return l;
}

QLabel *noteLabel(const QString &text, QWidget *parent)
{
    auto *l = hintLabel(text, parent);
    l->setStyleSheet("font-size:11px; color:palette(mid);");
    return l;
}

QLineEdit *numEdit(const QString &value, int width, QWidget *parent)
{
    auto *e = new QLineEdit(value, parent);
    if (width > 0) e->setMaximumWidth(width);
    return e;
}

QCheckBox *makeCheck(const QString &text, bool on, QWidget *parent)
{
    auto *c = new QCheckBox(text, parent);
    c->setChecked(on);
    return c;
}

// <Seg> 相当: 排他 checkable QPushButton の一列
QButtonGroup *segRow(QHBoxLayout *row, const QStringList &labels, int current,
                     QWidget *parent)
{
    auto *g = new QButtonGroup(parent);
    g->setExclusive(true);
    for (int i = 0; i < labels.size(); ++i) {
        auto *b = new QPushButton(labels.at(i), parent);
        b->setCheckable(true);
        b->setStyleSheet("font-size:11px; padding:2px 8px;");
        if (i == current) b->setChecked(true);
        g->addButton(b, i);
        row->addWidget(b);
    }
    row->addStretch(1);
    return g;
}

QTableWidgetItem *textItem(const QString &s)
{
    auto *it = new QTableWidgetItem(s);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return it;
}

QTableWidgetItem *numItem(const QString &s)
{
    auto *it = textItem(s);
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}

// 編集可能な数値セル
QTableWidgetItem *editNumItem(const QString &s)
{
    auto *it = new QTableWidgetItem(s);
    it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    return it;
}

QTableWidgetItem *monoItem(const QString &s)
{
    auto *it = textItem(s);
    QFont f = it->font();
    // 実在するファミリのみ指定 (Theme が環境ごとに解決済み)
    if (const QString mf = Theme::monoFontFamily(); !mf.isEmpty())
        f.setFamily(mf);
    f.setStyleHint(QFont::Monospace);
    it->setFont(f);
    return it;
}

// SectionBox::form() は 1 セクションに 1 つだけなので、表より後ろに来る
// <Row label> 用に独立したフォームを vbox の末尾へ足す
QFormLayout *appendForm(SectionBox *s)
{
    auto *f = new QFormLayout();
    f->setRowWrapPolicy(QFormLayout::DontWrapRows);
    f->setFieldGrowthPolicy(QFormLayout::ExpandingFieldsGrow);
    f->setFormAlignment(Qt::AlignLeft | Qt::AlignTop);
    f->setLabelAlignment(Qt::AlignLeft);
    f->setHorizontalSpacing(8);
    f->setVerticalSpacing(4);
    s->vbox()->addLayout(f);
    return f;
}

// 基板 combo index → 材料 id
const char *kSubstrateIds[5] = { "glass:N-BK7", "SiO2", "Si", "Al2O3", "PMMA" };
// 入射媒質 combo index → 材料 id
const char *kIncidentIds[2] = { "Air", "glass:N-BK7" };

double pct(double v) { return v * 100.0; }

QString fmtPct(double v, int prec = 3)
{
    return QString::number(pct(v), 'f', prec) + " %";
}
} // namespace

namespace ofd {

// ── 角度-波長マップ ─────────────────────────────────────────────────────────
// 上の R/T 曲線とまったく同じ特性行列法 (optics::spectrum) を入射角ごとに
// 呼んで 2 次元に並べるだけ。**別の計算を書かない** ので、マップ上の
// 入射角 = 分光特性の入射角 の線は上の曲線と同じ数字になる。
class AngleLambdaMap : public QWidget {
public:
    explicit AngleLambdaMap(QWidget *parent = nullptr) : QWidget(parent)
    {
        setMinimumSize(360, 200);
    }

    // fn: λ → 層構成、[lamMin, lamMax] nm、入射角 0..aoiMax
    void compute(const optics::StackAtLambda &fn, double lamMin, double lamMax,
                 double aoiMax, bool splitSP, double markAoi)
    {
        m_lamMin = lamMin; m_lamMax = lamMax; m_aoiMax = aoiMax;
        m_markAoi = markAoi;
        m_vals.clear();
        m_rows = 0; m_cols = 0;
        m_worstSum = 0.0;
        m_vmax = 0.0;
        if (!(lamMax > lamMin) || !(aoiMax > 0.0)) { update(); return; }
        // GUI スレッドで回すので格子は固定 (規約: 重い処理に上限を設ける)
        m_rows = 41;    // 入射角
        m_cols = 81;    // 波長
        m_vals.reserve(m_rows * m_cols);
        for (int r = 0; r < m_rows; ++r) {
            const double aoi = aoiMax * double(r) / double(m_rows - 1);
            const std::vector<optics::SpectrumPoint> sp =
                optics::spectrum(fn, lamMin, lamMax, m_cols, aoi, false);
            if (int(sp.size()) != m_cols) {   // 一部の λ が作れない構成
                m_vals.clear(); m_rows = m_cols = 0;
                update();
                return;
            }
            for (const optics::SpectrumPoint &p : sp) {
                const double v = splitSP ? p.Rs : 0.5 * (p.Rs + p.Rp);
                m_vals.push_back(v);
                m_vmax = std::max(m_vmax, v);
                // エネルギー保存の最悪値も拾っておく (画面には出さないが
                // 検証で使う。ここが崩れたら図の意味が無い)
                m_worstSum = std::max(m_worstSum,
                    std::fabs(p.Rs + p.Ts + p.As - 1.0));
                m_worstSum = std::max(m_worstSum,
                    std::fabs(p.Rp + p.Tp + p.Ap - 1.0));
            }
        }
        update();
    }

    bool valid() const { return m_rows > 0 && m_cols > 0; }
    double vmax() const { return m_vmax; }
    int rows() const { return m_rows; }
    int cols() const { return m_cols; }
    double worstEnergySum() const { return m_worstSum; }
    // r 行 c 列の値 (検証用)
    double at(int r, int c) const
    { return m_vals.value(r * m_cols + c, 0.0); }
    double aoiAt(int r) const
    { return (m_rows > 1) ? m_aoiMax * double(r) / double(m_rows - 1) : 0.0; }
    double lambdaAt(int c) const
    { return (m_cols > 1)
             ? m_lamMin + (m_lamMax - m_lamMin) * double(c) / double(m_cols - 1)
             : m_lamMin; }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.fillRect(rect(), palette().base());
        const QRectF box = QRectF(rect()).adjusted(34, 6, -8, -22);
        if (!valid() || box.width() <= 0 || box.height() <= 0) {
            p.setPen(palette().text().color());
            p.drawText(rect(), Qt::AlignCenter, I18n::tr("tfc_map_fail"));
            return;
        }
        p.setRenderHint(QPainter::Antialiasing, false);
        const double m_vmaxSafe = (m_vmax > 1e-12) ? m_vmax : 1.0;
        const double cw = box.width() / m_cols;
        const double ch = box.height() / m_rows;
        for (int r = 0; r < m_rows; ++r) {
            // 行 0 = 入射角 0° を下に置く (角度が上へ増える)
            const double y = box.bottom() - (r + 1) * ch;
            for (int c = 0; c < m_cols; ++c) {
                // **0 を青に固定したまま最大値で正規化する。** 反射率の
                // 低い設計 (AR コート等) を 0〜100 % 固定で塗ると一面が青に
                // なり、上の曲線には出ている起伏が見えなくなる。0 の意味は
                // 変えないので「青 = 反射なし」は保たれる。上限は注記に出す
                const double t = qBound(0.0, at(r, c) / m_vmaxSafe, 1.0);
                p.fillRect(QRectF(box.left() + c * cw, y, cw + 0.5, ch + 0.5),
                           FieldHeatmap::jet(t));
            }
        }
        // 分光特性で使っている入射角の線 (上の曲線と同じ値が読める位置)
        if (m_markAoi >= 0.0 && m_markAoi <= m_aoiMax) {
            const double y = box.bottom()
                           - box.height() * (m_markAoi / m_aoiMax);
            p.setPen(QPen(QColor(255, 255, 255, 200), 1));
            p.drawLine(QPointF(box.left(), y), QPointF(box.right(), y));
        }
        p.setPen(palette().mid().color());
        p.drawRect(box);
        QFont f = p.font();
        f.setPointSizeF(std::max(6.0, f.pointSizeF() - 2.0));
        p.setFont(f);
        p.setPen(palette().text().color());
        p.drawText(QRectF(0, box.bottom() - 8, 32, 14),
                   Qt::AlignRight | Qt::AlignVCenter, QStringLiteral("0°"));
        p.drawText(QRectF(0, box.top() - 4, 32, 14),
                   Qt::AlignRight | Qt::AlignVCenter,
                   QString::number(m_aoiMax, 'f', 0) + QStringLiteral("°"));
        p.drawText(QRectF(box.left(), box.bottom() + 4, 60, 14),
                   Qt::AlignLeft, QString::number(m_lamMin, 'f', 0));
        p.drawText(QRectF(box.right() - 60, box.bottom() + 4, 60, 14),
                   Qt::AlignRight, QString::number(m_lamMax, 'f', 0)
                       + QStringLiteral(" nm"));
    }

private:
    QVector<double> m_vals;
    int m_rows = 0, m_cols = 0;
    double m_lamMin = 400, m_lamMax = 700, m_aoiMax = 60, m_markAoi = 0;
    double m_worstSum = 0.0;
    double m_vmax = 0.0;
};

} // namespace ofd


// ── ThinFilmTab ─────────────────────────────────────────────────────────────
ThinFilmTab::ThinFilmTab(Project *project, QWidget *parent)
    : QScrollArea(parent), m_p(project), m_updating(false),
      m_preset(nullptr), m_layerBadge(nullptr), m_targetLabel(nullptr),
      m_tabs(nullptr),
      m_incident(nullptr), m_substrate(nullptr), m_lambda0(nullptr),
      m_layerTable(nullptr), m_periodic(nullptr),
      m_useDispersion(nullptr), m_useAbsorption(nullptr),
      m_aoi(nullptr), m_angleSweep(nullptr), m_splitSP(nullptr),
      m_lamMin(nullptr), m_lamMax(nullptr), m_specPlot(nullptr),
      m_specTable(nullptr), m_specNote(nullptr),
      m_method(nullptr), m_varThickness(nullptr), m_varCount(nullptr),
      m_varMaterial(nullptr), m_targetTable(nullptr), m_meritLabel(nullptr),
      m_deposition(nullptr), m_thickErr(nullptr), m_systematic(nullptr),
      m_correlated(nullptr), m_monitoring(nullptr), m_mcButton(nullptr),
      m_yieldBadge(nullptr), m_sensitiveLabel(nullptr)
{
    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);

    // ── 薄膜多層膜設計 (プリセット) ─────────────────────────────────────────
    auto *sTop = new SectionBox(I18n::tr("tfc_title"), body);
    sTop->vbox()->addWidget(hintLabel(I18n::tr("tfc_hint"), sTop));

    m_preset = new QComboBox(sTop);
    for (int i = 0; i < 6; ++i)
        m_preset->addItem(I18n::tr(kPresets[i].nameKey));
    sTop->form()->addRow(I18n::tr("tfc_preset"), m_preset);

    auto *pRow = new QHBoxLayout();
    m_layerBadge = makeBadge(QString(), "acc", sTop);
    pRow->addWidget(m_layerBadge);
    m_targetLabel = hintLabel(QString(), sTop);
    pRow->addWidget(m_targetLabel);
    pRow->addStretch(1);
    sTop->form()->addRow(pRow);
    sTop->vbox()->addWidget(noteLabel(I18n::tr("tfc_preset_note"), sTop));
    v->addWidget(sTop);

    // ── サブタブ ────────────────────────────────────────────────────────────
    m_tabs = new QTabWidget(body);
    m_tabs->setDocumentMode(true);
    m_tabs->addTab(buildStackPage(),  I18n::tr("tfc_tab_stack"));
    m_tabs->addTab(buildSpecPage(),   I18n::tr("tfc_tab_spec"));
    m_tabs->addTab(buildDesignPage(), I18n::tr("tfc_tab_design"));
    m_tabs->addTab(buildMfgPage(),    I18n::tr("tfc_tab_mfg"));
    v->addWidget(m_tabs);

    v->addStretch(1);
    setWidget(body);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);

    connect(m_preset, &QComboBox::currentIndexChanged,
            this, &ThinFilmTab::presetChanged);
    presetChanged(0);                    // 既定 "ar"
}

// ── プリセット → 層構成・波長・入射角・ターゲット ───────────────────────────
void ThinFilmTab::presetChanged(int index)
{
    index = qBound(0, index, 5);
    const PresetDef &P = kPresets[index];

    const bool wasUpdating = m_updating;
    m_updating = true;

    m_targetLabel->setText(
        I18n::tr("tfc_target_fmt").arg(I18n::tr(P.targetKey)));
    m_incident->setCurrentIndex(qBound(0, P.incident, 1));
    m_substrate->setCurrentIndex(qBound(0, P.substrate, 4));
    m_lambda0->setText(QString::number(P.lam0, 'g', 6));
    m_lamMin->setText(QString::number(P.lamMin, 'g', 6));
    m_lamMax->setText(QString::number(P.lamMax, 'g', 6));

    // 入射角: MacNeille 型偏光子は H/L 界面がブルースター条件を満たす角度
    //   n₀ sinθ₀ = nH·nL / √(nH² + nL²)
    // (MacNeille, US Patent 2,403,731 (1946); Macleod 4th ed. §9.5)
    double aoi = P.aoi;
    if (P.macneille) {
        double nH = 0, nL = 0, n0 = 0;
        if (indexOf(QString::fromUtf8(P.hi), P.lam0, nH) &&
            indexOf(QString::fromUtf8(P.lo), P.lam0, nL) &&
            indexOf(QString::fromUtf8(kIncidentIds[qBound(0, P.incident, 1)]),
                    P.lam0, n0)) {
            const double s = nH * nL / std::sqrt(nH * nH + nL * nL) / n0;
            if (s > 0.0 && s < 1.0)
                aoi = std::asin(s) * 180.0 / kPi;
        }
    }
    m_aoi->setText(QString::number(aoi, 'f', 2));

    // 層構成 (光学膜厚 n·d/λ₀ → 物理膜厚 d = qwot·λ₀/n(λ₀))
    m_stack.clear();
    for (const PLayer &pl : presetLayers(index)) {
        StackLayer L;
        L.mat = QString::fromUtf8(pl.mat);
        L.k = 0.0;
        double n = 0.0;
        L.d_nm = indexOf(L.mat, P.lam0, n) && n > 0.0 ? pl.qwot * P.lam0 / n : 0.0;
        L.enabled = true;
        m_stack.push_back(L);
    }

    // ターゲット
    m_targets.clear();
    for (const PTarget &t : presetTargets(index)) {
        TargetRow r;
        r.lam0 = t.lam0; r.lam1 = t.lam1;
        r.quantity = t.quantity; r.pol = t.pol;
        r.goal = t.goal; r.tol = t.tol; r.weight = t.weight;
        r.samples = t.samples;
        m_targets.push_back(r);
    }

    m_updating = wasUpdating;
    rebuildLayerTable();
    rebuildTargetTable();
    recompute();
}

double ThinFilmTab::lambda0() const
{
    bool ok = false;
    const double v = m_lambda0 ? m_lambda0->text().trimmed().toDouble(&ok) : 0.0;
    return (ok && v > 0.0) ? v : 550.0;
}

double ThinFilmTab::aoiDeg() const
{
    bool ok = false;
    const double v = m_aoi ? m_aoi->text().trimmed().toDouble(&ok) : 0.0;
    return (ok && v >= 0.0 && v < 90.0) ? v : 0.0;
}

// ── 層構成 / Layer stack ────────────────────────────────────────────────────
QWidget *ThinFilmTab::buildStackPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("tfc_stack_sec"), page);

    // 入射媒質 + 基板 + 設計波長
    m_incident = new QComboBox(s);
    m_incident->addItem(I18n::tr("tfc_inc_air"));
    m_incident->addItem(I18n::tr("tfc_inc_bk7"));
    s->form()->addRow(I18n::tr("tfc_incident"), m_incident);

    m_substrate = new QComboBox(s);
    m_substrate->addItem(I18n::tr("tfc_sub_bk7"));
    m_substrate->addItem(I18n::tr("tfc_sub_sio2"));
    m_substrate->addItem(I18n::tr("tfc_sub_si"));
    m_substrate->addItem(I18n::tr("tfc_sub_sapphire"));
    m_substrate->addItem(I18n::tr("tfc_sub_pmma"));
    s->form()->addRow(I18n::tr("tfc_substrate"), m_substrate);

    m_lambda0 = numEdit(QStringLiteral("550"), 90, s);
    s->form()->addRow(I18n::tr("tfc_lambda0"), m_lambda0);

    // 層スタック表 (層 + 「層を追加」行)
    m_layerTable = new QTableWidget(0, 8, s);
    m_layerTable->setHorizontalHeaderLabels({ QString(), "#", I18n::tr("tfc_c_mat"),
                                              I18n::tr("tfc_c_n"),
                                              I18n::tr("tfc_c_k"),
                                              I18n::tr("tfc_c_dphys"),
                                              I18n::tr("tfc_c_qwot"),
                                              I18n::tr("tfc_c_role") });
    m_layerTable->verticalHeader()->setVisible(false);
    m_layerTable->verticalHeader()->setDefaultSectionSize(24);
    m_layerTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_layerTable->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    m_layerTable->horizontalHeader()->setSectionResizeMode(1, QHeaderView::ResizeToContents);
    m_layerTable->setMaximumHeight(220);
    s->vbox()->addWidget(m_layerTable);

    auto *delBtn = new QPushButton(I18n::tr("tfc_layer_del"), s);
    auto *btnRow0 = new QHBoxLayout();
    btnRow0->addWidget(delBtn);
    btnRow0->addStretch(1);
    s->vbox()->addLayout(btnRow0);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_stack_note"), s));

    // 表より後ろの <Row> は独立フォームへ (順序をモックどおりに保つ)
    QFormLayout *f2 = appendForm(s);

    // 周期記法 (Macleod 記法)。プレースホルダは記入例で、値としては持たない
    // (現在の層構成を表すものではないため)。「展開」で層構成へ変換する。
    auto *perRow = new QHBoxLayout();
    m_periodic = numEdit(QString(), 0, s);
    m_periodic->setPlaceholderText(
        QStringLiteral("Air | (H L)^12 H | Sub    H=Si3N4 L=SiO2 @ 1550nm"));
    perRow->addWidget(m_periodic, 1);
    auto *expandBtn = new QPushButton(I18n::tr("tfc_expand"), s);
    expandBtn->setToolTip(I18n::tr("tfc_expand_tip"));
    connect(expandBtn, &QPushButton::clicked, this, &ThinFilmTab::expandPeriodic);
    perRow->addWidget(expandBtn);
    f2->addRow(I18n::tr("tfc_periodic"), perRow);

    // 材料オプション
    auto *optRow = new QHBoxLayout();
    m_useDispersion = makeCheck(I18n::tr("tfc_dispersion"), true, s);
    m_useAbsorption = makeCheck(I18n::tr("tfc_absorption"), true, s);
    optRow->addWidget(m_useDispersion);
    optRow->addWidget(m_useAbsorption);
    optRow->addStretch(1);
    f2->addRow(optRow);
    f2->addRow(noteLabel(I18n::tr("tfc_matsource"), s));
    v->addWidget(s);

    // ── 配線 ──
    connect(m_incident,  &QComboBox::currentIndexChanged, this, &ThinFilmTab::recompute);
    connect(m_substrate, &QComboBox::currentIndexChanged, this, &ThinFilmTab::recompute);
    connect(m_lambda0, &QLineEdit::editingFinished, this, &ThinFilmTab::recompute);
    connect(m_useDispersion, &QCheckBox::toggled, this, &ThinFilmTab::recompute);
    connect(m_useAbsorption, &QCheckBox::toggled, this, &ThinFilmTab::recompute);
    connect(m_layerTable, &QTableWidget::itemChanged, this, [this] {
        if (m_updating) return;
        applyLayerTable();
        recompute();
    });
    // 最終行 (「層を追加」) のクリックで層を 1 枚足す
    connect(m_layerTable, &QTableWidget::cellClicked, this, [this](int row, int) {
        if (row != m_stack.size()) return;
        StackLayer L;
        L.mat = m_stack.isEmpty() ? QStringLiteral("SiO2") : m_stack.last().mat;
        double n = 0.0;
        L.d_nm = indexOf(L.mat, lambda0(), n) && n > 0.0
                     ? 0.25 * lambda0() / n : 100.0;
        m_stack.push_back(L);
        rebuildLayerTable();
        recompute();
    });
    connect(delBtn, &QPushButton::clicked, this, [this] {
        const int row = m_layerTable->currentRow();
        if (row < 0 || row >= m_stack.size()) return;
        m_stack.removeAt(row);
        rebuildLayerTable();
        recompute();
    });

    v->addStretch(1);
    return page;
}

// ── 分光特性 / Spectral response ────────────────────────────────────────────
QWidget *ThinFilmTab::buildSpecPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("tfc_spec_sec"), page);

    auto *aoiRow = new QHBoxLayout();
    m_aoi = numEdit(QStringLiteral("0"), 70, s);
    aoiRow->addWidget(m_aoi);
    aoiRow->addWidget(new QLabel(I18n::tr("tfc_aoi_unit"), s));
    m_angleSweep = makeCheck(I18n::tr("tfc_angle_sweep"), false, s);
    m_splitSP    = makeCheck(I18n::tr("tfc_split_sp"),    true,  s);
    aoiRow->addWidget(m_angleSweep);
    aoiRow->addWidget(m_splitSP);
    aoiRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_aoi"), aoiRow);

    auto *lamRow = new QHBoxLayout();
    m_lamMin = numEdit(QStringLiteral("400"), 70, s);
    m_lamMax = numEdit(QStringLiteral("800"), 70, s);
    lamRow->addWidget(m_lamMin);
    lamRow->addWidget(new QLabel("〜", s));
    lamRow->addWidget(m_lamMax);
    lamRow->addWidget(new QLabel("nm", s));
    lamRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_lam_range"), lamRow);

    // R/T スペクトル (recompute() で実計算)
    m_specPlot = new MiniPlot(s);
    m_specPlot->setMinimumSize(360, 140);
    s->vbox()->addWidget(m_specPlot);

    // 角度-波長マップ (押されるまで隠しておく)
    m_map = new AngleLambdaMap(s);
    m_map->setVisible(false);
    s->vbox()->addWidget(m_map);
    m_mapNote = new QLabel(s);
    m_mapNote->setWordWrap(true);
    m_mapNote->setStyleSheet("font-size:11px; color:palette(mid);");
    m_mapNote->setVisible(false);
    s->vbox()->addWidget(m_mapNote);

    // 層内の電界分布 (押されるまで隠しておく)
    m_fieldPlot = new MiniPlot(s);
    m_fieldPlot->setMinimumSize(360, 140);
    m_fieldPlot->setVisible(false);
    s->vbox()->addWidget(m_fieldPlot);
    m_fieldNote = new QLabel(s);
    m_fieldNote->setWordWrap(true);
    m_fieldNote->setStyleSheet("font-size:11px; color:palette(mid);");
    m_fieldNote->setVisible(false);
    s->vbox()->addWidget(m_fieldNote);

    // R/T/A 表示中の注記 (A の出所と最大値)
    m_rtaNote = new QLabel(s);
    m_rtaNote->setWordWrap(true);
    m_rtaNote->setStyleSheet("font-size:11px; color:palette(mid);");
    m_rtaNote->setVisible(false);
    s->vbox()->addWidget(m_rtaNote);

    // 指標表 (すべて特性行列法の計算値)
    m_specTable = new QTableWidget(6, 4, s);
    m_specTable->setHorizontalHeaderLabels({ I18n::tr("tfc_c_metric"),
                                             I18n::tr("tfc_c_pol_s"),
                                             I18n::tr("tfc_c_pol_p"),
                                             I18n::tr("tfc_c_cond") });
    m_specTable->verticalHeader()->setVisible(false);
    m_specTable->verticalHeader()->setDefaultSectionSize(26);
    m_specTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_specTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_specTable->setMaximumHeight(210);
    const char *metricKeys[6] = { "tfc_m_ravg", "tfc_m_rmax", "tfc_m_rmin",
                                  "tfc_m_tavg", "tfc_m_amax", "tfc_m_gdr" };
    for (int r = 0; r < 6; ++r) {
        m_specTable->setItem(r, 0, textItem(I18n::tr(metricKeys[r])));
        for (int c = 1; c < 4; ++c)
            m_specTable->setItem(r, c, numItem(I18n::tr("tfc_na")));
    }
    s->vbox()->addWidget(m_specTable);
    m_specNote = noteLabel(QString(), s);
    s->vbox()->addWidget(m_specNote);

    auto *btnRow = new QHBoxLayout();
    // R/T は上の図と表が実計算値。以下 4 つの追加ビューのうち、
    // FDTD での検証だけが未配線 (無効化 + 「未実装」ツールチップ)
    auto *rtaBtn   = new QPushButton(I18n::tr("tfc_btn_rta"), s);
    auto *mapBtn   = new QPushButton(I18n::tr("tfc_btn_map"), s);
    auto *fieldBtn = new QPushButton(I18n::tr("tfc_btn_field"), s);
    auto *fdtdBtn  = new QPushButton(I18n::tr("tfc_btn_fdtd"), s);
    // R/T/A は特性行列法の値から A = 1 − R − T で出せる (追加の計算は不要)
    m_rtaBtn = rtaBtn;
    connect(rtaBtn, &QPushButton::clicked, this, [this] {
        m_showA = !m_showA;
        m_rtaBtn->setText(I18n::tr(m_showA ? "tfc_rta_on" : "tfc_btn_rta"));
        recompute();
    });
    btnRow->addWidget(rtaBtn);
    // 角度-波長マップは上の曲線と同じ optics::spectrum を角度ごとに呼ぶだけ
    m_mapBtn = mapBtn;
    connect(mapBtn, &QPushButton::clicked, this, [this] {
        m_showMap = !m_showMap;
        m_mapBtn->setText(I18n::tr(m_showMap ? "tfc_map_on" : "tfc_btn_map"));
        recompute();
    });
    btnRow->addWidget(mapBtn);
    // 層内の電界分布も同じ特性行列を層の途中で打ち切るだけ (optics::fieldProfileS)
    m_fieldBtn = fieldBtn;
    connect(fieldBtn, &QPushButton::clicked, this, [this] {
        m_showField = !m_showField;
        m_fieldBtn->setText(I18n::tr(m_showField ? "tfc_field_on" : "tfc_btn_field"));
        recompute();
    });
    btnRow->addWidget(fieldBtn);
    // FDTD での検証はカーネルへ渡す経路が要るので無効のまま
    tabhelp::markNotImplemented(fdtdBtn, I18n::tr(tabhelp::notimpl::kEngine));
    btnRow->addWidget(fdtdBtn);
    btnRow->addStretch(1);
    s->vbox()->addLayout(btnRow);
    v->addWidget(s);

    connect(m_aoi,    &QLineEdit::editingFinished, this, &ThinFilmTab::recompute);
    connect(m_lamMin, &QLineEdit::editingFinished, this, &ThinFilmTab::recompute);
    connect(m_lamMax, &QLineEdit::editingFinished, this, &ThinFilmTab::recompute);
    connect(m_angleSweep, &QCheckBox::toggled, this, &ThinFilmTab::recompute);
    connect(m_splitSP,    &QCheckBox::toggled, this, &ThinFilmTab::recompute);

    v->addStretch(1);
    return page;
}

// ── 最適化設計 / Optimization ───────────────────────────────────────────────
QWidget *ThinFilmTab::buildDesignPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("tfc_design_sec"), page);

    auto *mRow = new QHBoxLayout();
    mRow->setSpacing(4);
    m_method = segRow(mRow, { I18n::tr("tfc_m_simplex"), I18n::tr("tfc_m_needle"),
                              I18n::tr("tfc_m_tunnel"),  I18n::tr("tfc_m_ga") },
                      0, s);                     // 既定 "simplex" (決定的)
    // シンプレックス (局所)・GA (大域) は膜厚だけ、ニードル法は層数も動かす。
    // tunneling (ニードル法の谷から別の谷へ移る手法) は未実装。
    for (QAbstractButton *b : m_method->buttons())
        if (m_method->id(b) == 2)
            tabhelp::markNotImplemented(b, I18n::tr(tabhelp::notimpl::kEngine));
    s->form()->addRow(I18n::tr("tfc_method"), mRow);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_method_hint"), s));

    auto *vRow = new QHBoxLayout();
    m_varThickness = makeCheck(I18n::tr("tfc_v_thick"), true,  s);
    m_varCount     = makeCheck(I18n::tr("tfc_v_count"), false, s);
    m_varMaterial  = makeCheck(I18n::tr("tfc_v_mat"),   false, s);
    // 層数を動かすのはニードル法だけなので、チェックと手法を連動させる
    // (「層数」に印があるのに動かない組み合わせを作らない)
    connect(m_varCount, &QCheckBox::toggled, this, [this](bool on) {
        if (on == (m_method->checkedId() == 1)) return;
        if (QAbstractButton *b = m_method->button(on ? 1 : 0)) b->setChecked(true);
    });
    connect(m_method, &QButtonGroup::idToggled, this, [this](int id, bool on) {
        if (id == 1) m_varCount->setChecked(on);
        // 材料の選び直しは GA では動かない (下の注記)
        if (id == 3 && on) m_varMaterial->setChecked(false);
    });
    connect(m_varMaterial, &QCheckBox::toggled, this, [this](bool on) {
        for (QCheckBox *c : m_matCandidates) c->setEnabled(on);
        if (on && m_method->checkedId() == 3) m_method->button(0)->setChecked(true);
    });
    for (QCheckBox *c : { m_varThickness, m_varCount, m_varMaterial })
        vRow->addWidget(c);
    vRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_vars"), vRow);

    // 材料の候補。屈折率データを同梱している材料だけを並べる (空気は除く)
    auto *candRow = new QHBoxLayout();
    for (const optics::MaterialInfo &mi : optics::materials()) {
        const QString id = QString::fromUtf8(mi.id);
        if (id == QLatin1String("Air")) continue;
        const bool on = id == QLatin1String("SiO2") || id == QLatin1String("Al2O3")
                     || id == QLatin1String("Si3N4") || id == QLatin1String("TiO2");
        QCheckBox *c = makeCheck(id, on, s);
        c->setToolTip(QStringLiteral("%1 — %2–%3 µm")
                          .arg(QString::fromUtf8(mi.label))
                          .arg(mi.lmin_um).arg(mi.lmax_um));
        c->setEnabled(false);
        m_matCandidates.push_back(c);
        candRow->addWidget(c);
    }
    candRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_mat_cand"), candRow);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_mat_note"), s));

    // ターゲット表 (Merit と歩留まり判定の入力。編集可)
    m_targetTable = new QTableWidget(0, 6, s);
    m_targetTable->setHorizontalHeaderLabels({ I18n::tr("tfc_c_lamrange"),
                                               I18n::tr("tfc_c_quantity"),
                                               I18n::tr("tfc_c_pol"),
                                               I18n::tr("tfc_c_goal"),
                                               I18n::tr("tfc_c_tol"),
                                               I18n::tr("tfc_c_weight") });
    m_targetTable->verticalHeader()->setVisible(false);
    m_targetTable->verticalHeader()->setDefaultSectionSize(24);
    m_targetTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_targetTable->setMaximumHeight(110);
    s->form()->addRow(I18n::tr("tfc_targets"), m_targetTable);

    auto *runRow = new QHBoxLayout();
    auto *runBtn = new QPushButton(I18n::tr("tfc_run_opt"), s);
    runBtn->setDefault(true);                    // q-btn primary
    runBtn->setToolTip(I18n::tr("tfc_run_opt_tip"));
    m_optButton = runBtn;
    connect(runBtn, &QPushButton::clicked, this, &ThinFilmTab::runOptimization);
    runRow->addWidget(runBtn);
    m_meritLabel = hintLabel(QString(), s);
    runRow->addWidget(m_meritLabel);
    runRow->addStretch(1);
    s->vbox()->addLayout(runRow);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_merit_note"), s));
    v->addWidget(s);

    connect(m_targetTable, &QTableWidget::itemChanged, this, [this] {
        if (m_updating) return;
        applyTargetTable();
        recompute();
    });

    v->addStretch(1);
    return page;
}

// ── 製造誤差・歩留まり / Manufacturing tolerance ────────────────────────────
QWidget *ThinFilmTab::buildMfgPage()
{
    auto *page = new QWidget;
    auto *v = new QVBoxLayout(page);
    v->setSpacing(8);

    auto *s = new SectionBox(I18n::tr("tfc_mfg_sec"), page);

    auto *dRow = new QHBoxLayout();
    dRow->setSpacing(4);
    m_deposition = segRow(dRow, { I18n::tr("tfc_d_eb"), I18n::tr("tfc_d_ibs"),
                                  I18n::tr("tfc_d_ald"), I18n::tr("tfc_d_sput") },
                          1, s);                 // 既定 "ibs"
    // 成膜法ごとの誤差モデルは未実装 (代表値を勝手に当てはめない)
    for (QAbstractButton *b : m_deposition->buttons()) tabhelp::markNotImplemented(b, I18n::tr(tabhelp::notimpl::kEngine));
    s->form()->addRow(I18n::tr("tfc_depo"), dRow);

    auto *eRow = new QHBoxLayout();
    m_thickErr = numEdit(QStringLiteral("0.5"), 70, s);
    eRow->addWidget(m_thickErr);
    eRow->addWidget(new QLabel(I18n::tr("tfc_thickerr_unit"), s));
    eRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_thickerr"), eRow);

    auto *cRow = new QHBoxLayout();
    m_systematic = makeCheck(I18n::tr("tfc_systematic"), true,  s);
    m_correlated = makeCheck(I18n::tr("tfc_correlated"), false, s);
    cRow->addWidget(m_systematic);
    cRow->addWidget(m_correlated);
    // 相関係数 ρ。チェックを入れたときだけ効くので、外れているうちは
    // 触れないようにして「効かない値が入っている」状態を作らない
    m_correlation = numEdit(QStringLiteral("0.5"), 60, s);
    m_correlation->setEnabled(false);
    cRow->addWidget(new QLabel(QStringLiteral("ρ ="), s));
    cRow->addWidget(m_correlation);
    connect(m_correlated, &QCheckBox::toggled, this, [this](bool on) {
        m_correlation->setEnabled(on);
    });
    cRow->addStretch(1);
    s->form()->addRow(cRow);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_corr_note"), s));

    auto *nRow = new QHBoxLayout();
    m_indexErr = numEdit(QStringLiteral("0"), 70, s);
    m_indexCommon = makeCheck(I18n::tr("tfc_index_common"), true, s);
    nRow->addWidget(m_indexErr);
    nRow->addWidget(new QLabel(I18n::tr("tfc_indexerr_unit"), s));
    nRow->addSpacing(12);
    nRow->addWidget(m_indexCommon);
    nRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_indexerr"), nRow);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_index_note"), s));

    auto *monRow = new QHBoxLayout();
    monRow->setSpacing(4);
    m_monitoring = segRow(monRow, { I18n::tr("tfc_mon_quartz"),
                                    I18n::tr("tfc_mon_optical"),
                                    I18n::tr("tfc_mon_both") },
                          0, s);   // 既定 "quartz" (従来の計算そのもの)
    s->form()->addRow(I18n::tr("tfc_monitor"), monRow);
    auto *mlRow = new QHBoxLayout();
    m_monLambda = numEdit(QString(), 70, s);
    m_monSigma  = numEdit(QStringLiteral("0.1"), 60, s);
    mlRow->addWidget(m_monLambda);
    mlRow->addWidget(new QLabel(I18n::tr("tfc_mon_lam_unit"), s));
    mlRow->addSpacing(12);
    mlRow->addWidget(new QLabel(I18n::tr("tfc_mon_sig"), s));
    mlRow->addWidget(m_monSigma);
    mlRow->addWidget(new QLabel(I18n::tr("tfc_mon_sig_unit"), s));
    mlRow->addStretch(1);
    s->form()->addRow(I18n::tr("tfc_mon_lam"), mlRow);
    // 水晶振動子では使わない欄なので、選んでいる間は触れないようにする
    m_monLambda->setEnabled(false);
    m_monSigma->setEnabled(false);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_mon_note"), s));

    auto *mcRow = new QHBoxLayout();
    m_mcButton = new QPushButton(I18n::tr("tfc_run_mc"), s);
    m_mcButton->setDefault(true);                // q-btn primary
    mcRow->addWidget(m_mcButton);
    mcRow->addStretch(1);
    s->vbox()->addLayout(mcRow);

    auto *yRow = new QHBoxLayout();
    m_yieldBadge = makeBadge(I18n::tr("tfc_yield_pending"), "", s);
    m_yieldBadge->setWordWrap(true);   // 前提と注記が長いので折り返す
    yRow->addWidget(m_yieldBadge, 1);
    s->vbox()->addLayout(yRow);
    m_sensitiveLabel = hintLabel(I18n::tr("tfc_sens_na"), s);
    s->vbox()->addWidget(m_sensitiveLabel);
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_mc_note"), s));
    s->vbox()->addWidget(noteLabel(I18n::tr("tfc_mfg_unwired"), s));

    auto *btnRow = new QHBoxLayout();
    auto *recipeBtn = new QPushButton(I18n::tr("tfc_btn_recipe"), s);
    auto *sensBtn   = new QPushButton(I18n::tr("tfc_btn_sens"), s);
    connect(recipeBtn, &QPushButton::clicked, this, &ThinFilmTab::exportRecipe);
    connect(sensBtn,   &QPushButton::clicked, this, &ThinFilmTab::showSensitivity);
    btnRow->addWidget(recipeBtn);
    btnRow->addWidget(sensBtn);
    btnRow->addStretch(1);
    s->vbox()->addLayout(btnRow);
    v->addWidget(s);

    connect(m_mcButton, &QPushButton::clicked, this, &ThinFilmTab::runMonteCarlo);
    // 誤差設定を変えたら前回の歩留まりは無効 (実行結果でないものを残さない)
    const auto stale = [this] {
        m_yieldBadge->setText(I18n::tr("tfc_yield_pending"));
        m_yieldBadge->setStyleSheet(badgeCss(""));
    };
    for (QLineEdit *e : { m_thickErr, m_correlation, m_indexErr, m_monLambda, m_monSigma })
        connect(e, &QLineEdit::textEdited, this, stale);
    for (QCheckBox *c : { m_systematic, m_correlated, m_indexCommon })
        connect(c, &QCheckBox::toggled, this, stale);
    connect(m_monitoring, &QButtonGroup::idToggled, this,
            [this, stale](int id, bool on) {
        if (!on) return;
        m_monLambda->setEnabled(id != 0);
        m_monSigma->setEnabled(id != 0);
        stale();
    });

    v->addStretch(1);
    return page;
}

// ── 表 → データ ────────────────────────────────────────────────────────────
void ThinFilmTab::applyLayerTable()
{
    for (int r = 0; r < m_stack.size(); ++r) {
        if (QTableWidgetItem *it = m_layerTable->item(r, 0))
            m_stack[r].enabled = (it->checkState() == Qt::Checked);
        if (QTableWidgetItem *it = m_layerTable->item(r, 4)) {
            bool ok = false;
            const double v = it->text().trimmed().toDouble(&ok);
            if (ok && v >= 0.0) m_stack[r].k = v;
        }
        if (QTableWidgetItem *it = m_layerTable->item(r, 5)) {
            bool ok = false;
            const double v = it->text().trimmed().toDouble(&ok);
            if (ok && v >= 0.0) m_stack[r].d_nm = v;
        }
    }
}

void ThinFilmTab::applyTargetTable()
{
    for (int r = 0; r < m_targets.size(); ++r) {
        auto num = [this, r](int c, double &dst, double lo) {
            QTableWidgetItem *it = m_targetTable->item(r, c);
            if (!it) return;
            bool ok = false;
            const double v = it->text().trimmed().toDouble(&ok);
            if (ok && v >= lo) dst = v;
        };
        // λ 範囲は "450-650" 形式
        if (QTableWidgetItem *it = m_targetTable->item(r, 0)) {
            const QStringList parts = it->text().split(QLatin1Char('-'),
                                                       Qt::SkipEmptyParts);
            if (parts.size() == 2) {
                bool a = false, b = false;
                const double l0 = parts[0].trimmed().toDouble(&a);
                const double l1 = parts[1].trimmed().toDouble(&b);
                if (a && b && l0 > 0 && l1 > 0) {
                    m_targets[r].lam0 = std::min(l0, l1);
                    m_targets[r].lam1 = std::max(l0, l1);
                }
            }
        }
        if (QTableWidgetItem *it = m_targetTable->item(r, 1)) {
            const QString t = it->text().trimmed().toUpper();
            if (t == QLatin1String("R")) m_targets[r].quantity = 0;
            else if (t == QLatin1String("T")) m_targets[r].quantity = 1;
        }
        if (QTableWidgetItem *it = m_targetTable->item(r, 2)) {
            const QString t = it->text().trimmed().toLower();
            if (t == QLatin1String("s")) m_targets[r].pol = 1;
            else if (t == QLatin1String("p")) m_targets[r].pol = 2;
            else m_targets[r].pol = 0;
        }
        num(3, m_targets[r].goal, 0.0);
        num(4, m_targets[r].tol, 1e-9);
        num(5, m_targets[r].weight, 1e-9);
    }
}

// ── データ → 表 ────────────────────────────────────────────────────────────
void ThinFilmTab::rebuildLayerTable()
{
    const bool wasUpdating = m_updating;
    m_updating = true;

    m_layerTable->clearSpans();
    m_layerTable->setRowCount(0);
    m_layerTable->setRowCount(m_stack.size() + 1);

    const std::vector<optics::MaterialInfo> &mats = optics::materials();
    for (int r = 0; r < m_stack.size(); ++r) {
        const StackLayer &L = m_stack[r];
        auto *sel = new QTableWidgetItem();
        sel->setFlags(Qt::ItemIsUserCheckable | Qt::ItemIsEnabled);
        sel->setCheckState(L.enabled ? Qt::Checked : Qt::Unchecked);
        sel->setToolTip(I18n::tr("tfc_layer_enable"));
        m_layerTable->setItem(r, 0, sel);
        m_layerTable->setItem(r, 1, numItem(QString::number(r + 1)));

        auto *combo = new QComboBox(m_layerTable);
        int current = -1;
        for (size_t i = 0; i < mats.size(); ++i) {
            combo->addItem(QString::fromUtf8(mats[i].id));
            combo->setItemData(int(i), QString::fromUtf8(mats[i].label),
                               Qt::ToolTipRole);
            if (QString::fromUtf8(mats[i].id) == L.mat) current = int(i);
        }
        if (current >= 0) combo->setCurrentIndex(current);
        connect(combo, &QComboBox::currentTextChanged, this,
                [this, r](const QString &id) {
                    if (r < 0 || r >= m_stack.size()) return;
                    m_stack[r].mat = id;
                    recompute();     // 表の作り直しはしない (送信元を壊さない)
                });
        m_layerTable->setCellWidget(r, 2, combo);

        m_layerTable->setItem(r, 3, numItem(I18n::tr("tfc_na")));
        m_layerTable->setItem(r, 4, editNumItem(QString::number(L.k, 'f', 4)));
        m_layerTable->setItem(r, 5, editNumItem(QString::number(L.d_nm, 'f', 2)));
        m_layerTable->setItem(r, 6, numItem(I18n::tr("tfc_na")));
        m_layerTable->setItem(r, 7, textItem(QString()));
    }
    // 追加行 (チェック無し + 残り列を結合したイタリック行)
    const int addRow = m_stack.size();
    auto *addSel = new QTableWidgetItem();
    addSel->setFlags(Qt::ItemIsEnabled);
    m_layerTable->setItem(addRow, 0, addSel);
    auto *addIt = textItem(I18n::tr("tfc_layer_add"));
    QFont italic = addIt->font();
    italic.setItalic(true);
    addIt->setFont(italic);
    m_layerTable->setItem(addRow, 1, addIt);
    m_layerTable->setSpan(addRow, 1, 1, 7);

    m_layerBadge->setText(I18n::tr("tfc_layers_n").arg(m_stack.size()));
    m_updating = wasUpdating;
}

void ThinFilmTab::rebuildTargetTable()
{
    const bool wasUpdating = m_updating;
    m_updating = true;
    m_targetTable->setRowCount(m_targets.size());
    for (int r = 0; r < m_targets.size(); ++r) {
        const TargetRow &t = m_targets[r];
        m_targetTable->setItem(r, 0, monoItem(QString::number(t.lam0, 'g', 6) + "-" +
                                              QString::number(t.lam1, 'g', 6)));
        m_targetTable->item(r, 0)->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable |
                                            Qt::ItemIsEditable);
        m_targetTable->setItem(r, 1, new QTableWidgetItem(
            I18n::tr(t.quantity == 1 ? "tfc_q_t" : "tfc_q_r")));
        m_targetTable->setItem(r, 2, new QTableWidgetItem(
            t.pol == 1 ? I18n::tr("tfc_pol_s")
                       : t.pol == 2 ? I18n::tr("tfc_pol_p")
                                    : I18n::tr("tfc_pol_avg")));
        m_targetTable->setItem(r, 3, editNumItem(QString::number(t.goal, 'g', 6)));
        m_targetTable->setItem(r, 4, editNumItem(QString::number(t.tol, 'g', 6)));
        m_targetTable->setItem(r, 5, editNumItem(QString::number(t.weight, 'g', 6)));
    }
    m_updating = wasUpdating;
}

// ── 計算 ────────────────────────────────────────────────────────────────────
std::vector<optics::TargetBand> ThinFilmTab::targetBands() const
{
    std::vector<optics::TargetBand> out;
    for (const TargetRow &t : m_targets) {
        optics::TargetBand b;
        b.lam0_nm = t.lam0;
        b.lam1_nm = t.lam1;
        b.q   = (t.quantity == 1) ? optics::Quantity::T : optics::Quantity::R;
        b.pol = (t.pol == 1) ? optics::PolMode::S
              : (t.pol == 2) ? optics::PolMode::P : optics::PolMode::Average;
        b.goal   = t.goal / 100.0;
        b.tol    = (t.tol > 0.0) ? t.tol / 100.0 : 1e-9;
        b.weight = (t.weight > 0.0) ? t.weight : 1e-9;
        b.samples = std::max(1, t.samples);
        out.push_back(b);
    }
    return out;
}

// 現在の設定から λ [nm] の層構成を返すコールバックを作る。
// 材料データの有効範囲外では false を返す (外挿しない)。
void ThinFilmTab::refreshFieldProfile(const optics::StackAtLambda &fn,
                                      double lam0, double aoi)
{
    optics::StackSample st;
    if (!fn || !fn(lam0, st)) {
        m_fieldPlot->setSeries({});
        m_fieldNote->setText(I18n::tr("tfc_field_fail")
                                 .arg(QString::number(lam0, 'f', 1)));
        return;
    }
    // 入射側に λ₀/2 (定在波 1 周期分)、基板側に λ₀/4 を描く
    const double front = 0.5 * lam0 / st.n0;
    const double back  = 0.25 * lam0 / st.nsub;
    const optics::FieldProfile f = optics::fieldProfileS(
        st.n0, st.layers, st.nsub, st.ksub, lam0, aoi, 64, front, back);
    if (!f.valid) {
        m_fieldPlot->setSeries({});
        m_fieldNote->setText(I18n::tr("tfc_field_fail")
                                 .arg(QString::number(lam0, 'f', 1)));
        return;
    }
    const int N = int(st.layers.size());
    // 領域ごとに 1 本 (界面の点は両側の系列に入っているので線はつながる)
    QVector<MiniSeries> series;
    bool labeled[4] = { false, false, false, false };
    double peak = -1.0, peakZ = 0.0, surface = 0.0;
    int peakRegion = 0;
    int cur = -2;                                 // region の最小は −1
    for (const optics::FieldPoint &p : f.pts) {
        if (p.region != cur) {
            cur = p.region;
            MiniSeries ms;
            int kind;
            if (cur < 0)       { kind = 0; ms.color = QColor("#8A8886"); }
            else if (cur >= N) { kind = 3; ms.color = QColor("#107C10"); }
            else if (cur % 2)  { kind = 2; ms.color = QColor("#CA5010"); }
            else               { kind = 1; ms.color = QColor("#0078D4"); }
            static const char *const kLabel[4] = {
                "tfc_field_inc", "tfc_field_odd", "tfc_field_even", "tfc_field_sub" };
            if (!labeled[kind]) { ms.label = I18n::tr(kLabel[kind]); labeled[kind] = true; }
            series << ms;
        }
        series.last().pts.push_back({ p.z_nm, p.e2 });
        if (p.e2 > peak) { peak = p.e2; peakZ = p.z_nm; peakRegion = p.region; }
        if (p.z_nm == 0.0) surface = p.e2;
    }
    m_fieldPlot->setLabels(I18n::tr("tfc_field_x"), I18n::tr("tfc_field_y"));
    m_fieldPlot->setSeries(series);

    QString where;
    if (peakRegion < 0)       where = I18n::tr("tfc_field_where_inc");
    else if (peakRegion >= N) where = I18n::tr("tfc_field_where_sub");
    else                      where = I18n::tr("tfc_field_where_layer").arg(peakRegion + 1);
    where += QStringLiteral(", z = %1 nm").arg(QString::number(peakZ, 'f', 1));
    QString note = I18n::tr("tfc_field_note")
        .arg(QString::number(lam0, 'f', 1), QString::number(aoi, 'f', 0),
             QString::number(peak, 'f', 3), where,
             QString::number(surface, 'f', 3));
    double asum = 0.0;
    QStringList parts;
    for (int j = 0; j < N; ++j) {
        asum += f.layerA[j];
        if (st.layers[j].k > 0.0)
            parts << QStringLiteral("#%1 %2 %").arg(j + 1)
                         .arg(QString::number(pct(f.layerA[j]), 'f', 2));
    }
    note += QStringLiteral("\n");
    if (parts.isEmpty())
        note += I18n::tr("tfc_field_lossless");
    else
        note += I18n::tr("tfc_field_abs")
            .arg(parts.join(QStringLiteral(", ")),
                 QString::number(pct(asum), 'f', 2),
                 QString::number(pct(f.A), 'f', 2));
    m_fieldNote->setText(note);
}

optics::StackAtLambda ThinFilmTab::makeStackFn() const
{
    struct Setup {
        QString incId, subId;
        std::vector<std::pair<QString, double>> layers;   // 材料 id, 膜厚
        std::vector<double> k;
        double lam0;
        bool dispersion;
    };
    Setup st;
    st.incId = QString::fromUtf8(kIncidentIds[qBound(0, m_incident->currentIndex(), 1)]);
    st.subId = QString::fromUtf8(kSubstrateIds[qBound(0, m_substrate->currentIndex(), 4)]);
    st.lam0 = lambda0();
    st.dispersion = m_useDispersion->isChecked();
    const bool absorb = m_useAbsorption->isChecked();
    for (const StackLayer &L : m_stack) {
        if (!L.enabled) continue;
        st.layers.push_back({ L.mat, L.d_nm });
        st.k.push_back(absorb ? L.k : 0.0);
    }

    return [st](double lam_nm, optics::StackSample &out) {
        // 分散を切ったときは λ₀ の屈折率を全波長に使う (近似であることは
        // チェックボックスの表記そのもの)
        const double lref = st.dispersion ? lam_nm : st.lam0;
        double n0 = 0.0, ns = 0.0;
        if (!indexOf(st.incId, lref, n0)) return false;
        if (!indexOf(st.subId, lref, ns)) return false;
        out.n0 = n0;
        out.nsub = ns;
        out.ksub = 0.0;
        out.layers.clear();
        out.layers.reserve(st.layers.size());
        for (size_t i = 0; i < st.layers.size(); ++i) {
            double n = 0.0;
            if (!indexOf(st.layers[i].first, lref, n)) return false;
            optics::FilmLayer L;
            L.n = n;
            L.k = st.k[i];
            L.d_nm = st.layers[i].second;
            out.layers.push_back(L);
        }
        return true;
    };
}

void ThinFilmTab::recompute()
{
    if (m_updating) return;
    if (!m_specPlot || !m_specTable || !m_meritLabel) return;

    const double aoi = aoiDeg();
    const double lam0 = lambda0();
    const optics::StackAtLambda fn = makeStackFn();

    // ── n(λ₀) / 光学膜厚 / 役割の列を更新 ──
    updateDerivedCells();

    // ── スペクトル (図と指標表) ──
    bool aOk = false, bOk = false;
    double lo = m_lamMin->text().trimmed().toDouble(&aOk);
    double hi = m_lamMax->text().trimmed().toDouble(&bOk);
    if (!aOk || lo <= 0) lo = 400.0;
    if (!bOk || hi <= 0) hi = 800.0;
    if (hi < lo) std::swap(lo, hi);
    const int want = 121;
    const std::vector<optics::SpectrumPoint> sp =
        optics::spectrum(fn, lo, hi, want, aoi, true);

    // プロット (横軸は λ、角度スイープ時は入射角)。
    // R が小さい設計 (AR 等) では R と T を同じ軸に載せると R の起伏が
    // 潰れるので、R が 10 % 未満に収まっているときは R だけを描く。
    // どちらを描いたかは軸ラベルに出す (推測させない)。
    const bool split = m_splitSP->isChecked();
    const bool sweep = m_angleSweep->isChecked();
    std::vector<optics::AnglePoint> ap;
    if (sweep) ap = optics::angleSweep(fn, lam0, 0.0, 60.0, 61);

    double rPeak = 0.0;
    if (sweep) for (const optics::AnglePoint &p : ap)
                   rPeak = std::max(rPeak, std::max(p.Rs, p.Rp));
    else       for (const optics::SpectrumPoint &p : sp)
                   rPeak = std::max(rPeak, std::max(p.Rs, p.Rp));
    const bool rOnly = (rPeak < 0.10);

    MiniSeries rs, rp, ts, tp, as_, ap_;
    rs.color = QColor("#0078D4");  rp.color = QColor("#0078D4"); rp.dashed = true;
    ts.color = QColor("#107C10");  tp.color = QColor("#107C10"); tp.dashed = true;
    as_.color = QColor("#B4009E"); ap_.color = QColor("#B4009E"); ap_.dashed = true;
    // A は特性行列法が返す値をそのまま使う (A = 1 − R − T)。ここで別式を
    // 立てると図の 3 本が同じ前提の値でなくなる
    double aPeak[2] = { 0.0, 0.0 };
    auto addPoint = [&](double x, double Rs, double Rp, double Ts, double Tp,
                        double As, double Ap) {
        aPeak[0] = std::max(aPeak[0], As);
        aPeak[1] = std::max(aPeak[1], Ap);
        if (split) {
            rs.pts.push_back({ x, pct(Rs) });
            rp.pts.push_back({ x, pct(Rp) });
            ts.pts.push_back({ x, pct(Ts) });
            tp.pts.push_back({ x, pct(Tp) });
            as_.pts.push_back({ x, pct(As) });
            ap_.pts.push_back({ x, pct(Ap) });
        } else {
            rs.pts.push_back({ x, pct(0.5 * (Rs + Rp)) });
            ts.pts.push_back({ x, pct(0.5 * (Ts + Tp)) });
            as_.pts.push_back({ x, pct(0.5 * (As + Ap)) });
        }
    };
    if (sweep)
        for (const optics::AnglePoint &p : ap)
            addPoint(p.aoi_deg, p.Rs, p.Rp, p.Ts, p.Tp, p.As, p.Ap);
    else
        for (const optics::SpectrumPoint &p : sp)
            addPoint(p.lambda_nm, p.Rs, p.Rp, p.Ts, p.Tp, p.As, p.Ap);

    QVector<MiniSeries> series;
    series << rs;
    if (split) series << rp;
    if (!rOnly || m_showA) {          // A を出すときは T も出す (R+T+A=1)
        series << ts;
        if (split) series << tp;
    }
    if (m_showA) {
        series << as_;
        if (split) series << ap_;
    }
    m_specPlot->setLabels(I18n::tr(sweep ? "tfc_x_aoi" : "tfc_x_lam"),
                          I18n::tr(m_showA ? "tfc_y_rta"
                                           : (rOnly ? "tfc_y_r" : "tfc_y_rt")));
    m_specPlot->setSeries(series);
    // 角度-波長マップ (押されているときだけ計算する)
    if (m_map && m_mapNote) {
        m_map->setVisible(m_showMap);
        m_mapNote->setVisible(m_showMap);
        if (m_showMap) {
            const double aoiMax = 60.0;
            m_map->compute(fn, lo, hi, aoiMax, split, aoiDeg());
            m_mapNote->setText(I18n::tr("tfc_map_note")
                .arg(QString::number(lo, 'f', 0),
                     QString::number(hi, 'f', 0),
                     QString::number(aoiMax, 'f', 0))
                .arg(m_map->cols()).arg(m_map->rows())
                .arg(I18n::tr("tfc_map_r"),
                     I18n::tr(split ? "tfc_map_pol_s" : "tfc_map_pol_avg"),
                     QString::number(aoiDeg(), 'f', 0))
                .arg(QString::number(m_map->vmax() * 100.0, 'f', 2)));
        }
    }
    if (m_fieldPlot && m_fieldNote) {
        m_fieldPlot->setVisible(m_showField);
        m_fieldNote->setVisible(m_showField);
        if (m_showField) refreshFieldProfile(fn, lam0, aoi);
    }
    if (m_rtaNote) {
        m_rtaNote->setVisible(m_showA);
        m_rtaNote->setText(I18n::tr("tfc_rta_note")
            .arg(QString::number(pct(aPeak[0]), 'f', 2),
                 QString::number(pct(aPeak[1]), 'f', 2)));
    }

    // ── 指標表 ──
    const bool wasUpdating = m_updating;
    m_updating = true;
    if (sp.empty()) {
        for (int r = 0; r < 6; ++r)
            for (int c = 1; c < 4; ++c)
                m_specTable->item(r, c)->setText(I18n::tr("tfc_na"));
        m_specNote->setText(I18n::tr("tfc_spec_fail"));
    } else {
        double rAvg[2] = { 0, 0 }, rMax[2] = { 0, 0 }, rMin[2] = { 1, 1 };
        double tAvg[2] = { 0, 0 }, aMax[2] = { 0, 0 };
        double gdLo[2] = { 0, 0 }, gdHi[2] = { 0, 0 };
        bool gdAny = false;
        for (const optics::SpectrumPoint &p : sp) {
            const double R[2] = { p.Rs, p.Rp };
            const double T[2] = { p.Ts, p.Tp };
            const double A[2] = { p.As, p.Ap };
            const double G[2] = { p.gds_ps, p.gdp_ps };
            for (int i = 0; i < 2; ++i) {
                rAvg[i] += R[i]; tAvg[i] += T[i];
                rMax[i] = std::max(rMax[i], R[i]);
                rMin[i] = std::min(rMin[i], R[i]);
                aMax[i] = std::max(aMax[i], A[i]);
                if (p.gdValid) {
                    if (!gdAny) { gdLo[i] = gdHi[i] = G[i]; }
                    else { gdLo[i] = std::min(gdLo[i], G[i]);
                           gdHi[i] = std::max(gdHi[i], G[i]); }
                }
            }
            if (p.gdValid) gdAny = true;
        }
        const double npts = double(sp.size());
        for (int i = 0; i < 2; ++i) { rAvg[i] /= npts; tAvg[i] /= npts; }
        const QString cond = I18n::tr("tfc_cond_fmt")
                                 .arg(QString::number(sp.front().lambda_nm, 'f', 0),
                                      QString::number(sp.back().lambda_nm, 'f', 0),
                                      QString::number(aoi, 'f', 1));
        for (int i = 0; i < 2; ++i) {
            const int c = 1 + i;
            m_specTable->item(0, c)->setText(fmtPct(rAvg[i]));
            m_specTable->item(1, c)->setText(fmtPct(rMax[i]));
            m_specTable->item(2, c)->setText(fmtPct(rMin[i]));
            m_specTable->item(3, c)->setText(fmtPct(tAvg[i]));
            m_specTable->item(4, c)->setText(fmtPct(aMax[i]));
            m_specTable->item(5, c)->setText(
                gdAny ? QString::number(gdHi[i] - gdLo[i], 'f', 3) + " ps"
                      : I18n::tr("tfc_na"));
        }
        for (int r = 0; r < 6; ++r) m_specTable->item(r, 3)->setText(cond);
        QString note = I18n::tr("tfc_spec_note")
                           .arg(QString::number(sp.front().lambda_nm, 'f', 1),
                                QString::number(sp.back().lambda_nm, 'f', 1))
                           .arg(int(sp.size()));
        if (int(sp.size()) < want)
            note += I18n::tr("tfc_spec_skip").arg(want - int(sp.size()));
        m_specNote->setText(note);
    }
    m_updating = wasUpdating;

    // ── Merit (現在の層構成の評価値。最適化はしていない) ──
    const std::vector<optics::TargetBand> tb = targetBands();
    const optics::MeritResult mr = optics::merit(fn, tb, aoi);
    if (mr.valid)
        m_meritLabel->setText(I18n::tr("tfc_merit_fmt")
                                  .arg(QString::number(mr.merit, 'f', 4))
                                  .arg(mr.used));
    else
        m_meritLabel->setText(I18n::tr("tfc_merit_na"));

    // ── 膜厚感度 (最も敏感な層) ──
    const double delta = 0.5;              // 中心差分の片側摂動 [nm]
    const optics::SensitivityResult sr =
        optics::thicknessSensitivity(fn, tb, aoi, delta);
    // 感度の index は「有効な層」だけの並びなので、表の行番号へ戻す
    QVector<int> activeRows;
    for (int i = 0; i < m_stack.size(); ++i)
        if (m_stack[i].enabled) activeRows.push_back(i);
    if (sr.valid && sr.worst >= 0 && sr.worst < activeRows.size()) {
        const int row = activeRows[sr.worst];
        m_sensitiveLabel->setText(
            I18n::tr("tfc_sens_fmt")
                .arg(row + 1)
                .arg(matLabel(m_stack[row].mat),
                     QString::number(sr.dQ_pctPerNm[size_t(sr.worst)], 'f', 3),
                     QString::number(delta, 'f', 1)));
    } else {
        m_sensitiveLabel->setText(I18n::tr("tfc_sens_na"));
    }

    // 層構成が変わったら前回の歩留まりは無効 (実行結果でないものを残さない)
    m_yieldBadge->setText(I18n::tr("tfc_yield_pending"));
    m_yieldBadge->setStyleSheet(badgeCss(""));
}

// n(λ₀)・光学膜厚・役割の列だけ更新する (行構成やセルウィジェットは触らない)
void ThinFilmTab::updateDerivedCells()
{
    if (!m_layerTable) return;
    const bool wasUpdating = m_updating;
    m_updating = true;
    const double lam0 = lambda0();

    // 役割判定用に n の平均を取る
    double nSum = 0.0;
    int    nCnt = 0;
    std::vector<double> ns(size_t(m_stack.size()), 0.0);
    std::vector<char>   nOk(size_t(m_stack.size()), 0);
    for (int r = 0; r < m_stack.size(); ++r) {
        double n = 0.0;
        if (indexOf(m_stack[r].mat, lam0, n)) {
            ns[size_t(r)] = n; nOk[size_t(r)] = 1;
            nSum += n; ++nCnt;
        }
    }
    const double nMean = (nCnt > 0) ? nSum / nCnt : 0.0;

    for (int r = 0; r < m_stack.size(); ++r) {
        if (r >= m_layerTable->rowCount()) break;
        QTableWidgetItem *nIt = m_layerTable->item(r, 3);
        QTableWidgetItem *qIt = m_layerTable->item(r, 6);
        QTableWidgetItem *rIt = m_layerTable->item(r, 7);
        if (!nIt || !qIt || !rIt) continue;
        if (nOk[size_t(r)]) {
            const double n = ns[size_t(r)];
            nIt->setText(QString::number(n, 'f', 4));
            qIt->setText(lam0 > 0 ? QString::number(n * m_stack[r].d_nm / lam0,
                                                    'f', 3)
                                  : I18n::tr("tfc_na"));
            const char *role = (r == 0) ? "tfc_r_outer"
                             : (r == m_stack.size() - 1) ? "tfc_r_sub"
                             : (n >= nMean) ? "tfc_r_high" : "tfc_r_low";
            rIt->setText(I18n::tr(role));
        } else {
            nIt->setText(I18n::tr("tfc_na"));
            qIt->setText(I18n::tr("tfc_na"));
            rIt->setText(I18n::tr("tfc_na"));
        }
    }
    m_updating = wasUpdating;
}

// ── 周期記法の展開 ──────────────────────────────────────────────────────────
// `Air | (H L)^12 H | Sub  H=Si3N4 L=SiO2 @ 1550nm` を層構成へ展開する。
// 記号に材料が割り当てられていない / 材料が材料表に無い / その波長で屈折率が
// 得られない場合は **何も変更せず** 理由を出す (誤った層構成を作らない)。
void ThinFilmTab::expandPeriodic()
{
    const QString title = I18n::tr("tfc_expand_title");
    const optics::NotationResult r =
        optics::parseNotation(m_periodic->text().toStdString());
    if (!r.ok) {
        QMessageBox::warning(this, title,
                             I18n::tr("tfc_expand_bad")
                                 .arg(QString::fromStdString(r.error)));
        return;
    }

    // 設計波長: 記法に `@ …` があればそれを使う (先に決める — 屈折率の解決に要る)
    const double lam0 = (r.lambda0_nm > 0.0) ? r.lambda0_nm : lambda0();

    // 記号 → 材料 id。割当が無い記号があれば失敗させる。
    std::map<char, QString> mat;
    for (const optics::NotationLayer &L : r.layers) {
        if (mat.count(L.symbol)) continue;
        const auto it = r.assign.find(L.symbol);
        if (it == r.assign.end()) {
            QMessageBox::warning(this, title,
                                 I18n::tr("tfc_expand_nomat")
                                     .arg(QChar(L.symbol)));
            return;
        }
        const QString id = QString::fromStdString(it->second);
        double n = 0.0;
        if (!indexOf(id, lam0, n) || !(n > 0.0)) {
            QMessageBox::warning(this, title,
                                 I18n::tr("tfc_expand_badmat")
                                     .arg(id)
                                     .arg(QString::number(lam0, 'g', 6)));
            return;
        }
        mat[L.symbol] = id;
    }

    // 入射媒質 / 基板: 記法にあれば combo を合わせる (合わなければ現状維持)
    auto matchCombo = [](QComboBox *box, const char *const *ids, int count,
                         const std::string &name) {
        if (name.empty()) return;
        const QString want = QString::fromStdString(name).trimmed();
        for (int i = 0; i < count; ++i) {
            const QString id = QString::fromUtf8(ids[i]);
            if (id.compare(want, Qt::CaseInsensitive) == 0
                || matLabel(id).compare(want, Qt::CaseInsensitive) == 0) {
                box->setCurrentIndex(i);
                return;
            }
        }
    };

    const bool wasUpdating = m_updating;
    m_updating = true;
    matchCombo(m_incident,  kIncidentIds,  2, r.incident);
    matchCombo(m_substrate, kSubstrateIds, 5, r.substrate);
    if (r.lambda0_nm > 0.0) m_lambda0->setText(QString::number(lam0, 'g', 6));

    // 光学膜厚 (QWOT) → 物理膜厚 d = qwot·λ₀/(4·n(λ₀))
    m_stack.clear();
    for (const optics::NotationLayer &L : r.layers) {
        StackLayer sl;
        sl.mat = mat[L.symbol];
        sl.k = 0.0;
        double n = 0.0;
        indexOf(sl.mat, lam0, n);
        sl.d_nm = L.qwot * lam0 / (4.0 * n);
        sl.enabled = true;
        m_stack.push_back(sl);
    }
    m_updating = wasUpdating;

    rebuildLayerTable();
    recompute();
}

// ── 膜厚最適化 (シンプレックス法) ──────────────────────────────────────────
// 層数・材料は固定し、有効な層の**物理膜厚だけ**を動かしてメリット関数を
// 最小化する。層数を変えるニードル法と、材料の選び直しは runNeedle() が受け持つ。
// tunneling は未実装で、ボタン自体が無効化してある。
void ThinFilmTab::runOptimization()
{
    const QString title = I18n::tr("tfc_opt_title");
    if (!m_varThickness->isChecked()) {
        QMessageBox::information(this, title, I18n::tr("tfc_opt_novar"));
        return;
    }
    // 有効な層だけを最適化対象にする (makeStackFn が無効層を除くのと揃える)
    std::vector<int> idx;
    std::vector<double> d0;
    for (int i = 0; i < m_stack.size(); ++i)
        if (m_stack[i].enabled) { idx.push_back(i); d0.push_back(m_stack[i].d_nm); }
    if (d0.empty()) {
        QMessageBox::information(this, title, I18n::tr("tfc_opt_nolayer"));
        return;
    }
    const std::vector<optics::TargetBand> tb = targetBands();
    if (tb.empty()) {
        QMessageBox::information(this, title, I18n::tr("tfc_opt_notarget"));
        return;
    }

    if ((m_method && m_method->checkedId() == 1) || m_varMaterial->isChecked()) {
        runNeedle();
        return;
    }

    optics::OptimizeOptions o;      // 既定 (600 反復・膜厚 1〜5000 nm)
    const bool useGa = (m_method && m_method->checkedId() == 3);
    if (useGa) o.method = optics::OptimizeMethod::Genetic;
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const optics::OptimizeResult res =
        optics::optimizeThickness(makeStackFn(), tb, aoiDeg(), d0, o);
    QApplication::restoreOverrideCursor();

    if (!res.valid || res.d_nm.size() != idx.size()) {
        QMessageBox::warning(this, title, I18n::tr("tfc_opt_fail"));
        return;
    }
    // 改善しなかった場合も結果を書き戻さない (公称設計を壊さない)
    if (!(res.meritEnd < res.meritStart)) {
        QMessageBox::information(
            this, title,
            I18n::tr(useGa ? "tfc_opt_noimprove_ga" : "tfc_opt_noimprove")
                .arg(QString::number(res.meritStart, 'g', 4)));
        return;
    }

    const bool wasUpdating = m_updating;
    m_updating = true;
    for (size_t j = 0; j < idx.size(); ++j)
        m_stack[idx[j]].d_nm = res.d_nm[j];
    m_updating = wasUpdating;

    rebuildLayerTable();
    recompute();
    // GA は「反復・収束」ではなく「世代・種」で報告する。同じ欄に別の前提の
    // 数字を出さないため、文言ごと分ける。
    QMessageBox::information(
        this, title,
        useGa ? I18n::tr("tfc_opt_done_ga")
                    .arg(QString::number(res.meritStart, 'g', 4))
                    .arg(QString::number(res.meritEnd, 'g', 4))
                    .arg(res.iterations)
                    .arg(QString::number(qulonglong(o.seed)))
              : I18n::tr("tfc_opt_done")
                    .arg(QString::number(res.meritStart, 'g', 4))
                    .arg(QString::number(res.meritEnd, 'g', 4))
                    .arg(res.iterations)
                    .arg(I18n::tr(res.converged ? "tfc_opt_conv"
                                                : "tfc_opt_maxiter")));
}

// ── ニードル法 (層の挿入) と材料の選び直し ────────────────────────────────────────────────────
QString ThinFilmTab::needleInputKey() const
{
    QStringList k;
    auto num = [](double v) { return QString::number(v, 'g', 17); };
    k << QString::number(m_incident->currentIndex())
      << QString::number(m_substrate->currentIndex())
      << num(lambda0()) << num(aoiDeg())
      << QString::number(int(m_useDispersion->isChecked()))
      << QString::number(int(m_useAbsorption->isChecked()));
    for (const StackLayer &L : m_stack)
        k << L.mat << num(L.k) << num(L.d_nm) << QString::number(int(L.enabled));
    for (const optics::TargetBand &t : targetBands())
        k << num(t.lam0_nm) << num(t.lam1_nm) << QString::number(int(t.q))
          << QString::number(int(t.pol)) << num(t.goal) << num(t.tol)
          << num(t.weight) << QString::number(t.samples);
    k << QString::number(m_method->checkedId())
      << QString::number(int(m_varMaterial->isChecked()));
    for (const QCheckBox *c : m_matCandidates)
        k << QString::number(int(c->isChecked()));
    return k.join(QLatin1Char('|'));
}

void ThinFilmTab::runNeedle()
{
    if (m_needleBusy) return;
    const QString title = I18n::tr("tfc_opt_title");
    // 材料の一覧 (材料と k の組) は今の層構成から作る
    QVector<StackLayer> mats;
    std::vector<optics::NeedleLayer> start;
    for (const StackLayer &L : m_stack) {
        if (!L.enabled) {
            QMessageBox::information(this, title, I18n::tr("tfc_ndl_disabled"));
            return;
        }
        int m = 0;
        while (m < mats.size() && !(mats[m].mat == L.mat && mats[m].k == L.k)) ++m;
        if (m == mats.size()) mats.push_back(L);
        optics::NeedleLayer nl;
        nl.mat = m;
        nl.d_nm = L.d_nm;
        start.push_back(nl);
    }
    const bool needle = (m_method->checkedId() == 1);
    const bool swap = m_varMaterial->isChecked();

    // 材料データはここ (GUI スレッド) で全評価点ぶん読み切り、ワーカーへは
    // 数値だけを値で渡す
    const QString incId = QString::fromUtf8(kIncidentIds[qBound(0, m_incident->currentIndex(), 1)]);
    const QString subId = QString::fromUtf8(kSubstrateIds[qBound(0, m_substrate->currentIndex(), 4)]);
    const bool dispersion = m_useDispersion->isChecked();
    const bool absorb = m_useAbsorption->isChecked();
    const double lam0 = lambda0();
    const auto palette = [&](double lam_nm, optics::NeedlePalette &out) {
            const double lref = dispersion ? lam_nm : lam0;
            if (!indexOf(incId, lref, out.n0) || !indexOf(subId, lref, out.nsub))
                return false;
            out.ksub = 0.0;
            out.mats.clear();
            for (const StackLayer &m : mats) {
                optics::FilmLayer f;
                if (!indexOf(m.mat, lref, f.n)) return false;
                f.k = absorb ? m.k : 0.0;
                out.mats.push_back(f);
            }
            return true;
        };
    optics::NeedleProblem prob =
        optics::buildNeedleProblem(palette, targetBands(), aoiDeg());
    // 候補の材料を足す。データが評価点を 1 つでも覆わない材料を混ぜると、その
    // 波長が全体の評価から黙って抜けるので、先に外して名前を知らせる
    QStringList skipped;
    if (swap && prob.valid) {
        for (const QCheckBox *c : m_matCandidates) {
            if (!c->isChecked()) continue;
            StackLayer L;
            L.mat = c->text();
            bool have = false;
            for (const StackLayer &q : mats) have = have || (q.mat == L.mat);
            if (have) continue;
            bool covers = true;
            double n = 0.0;
            for (const optics::NeedleProblem::Point &pt : prob.points)
                covers = covers && indexOf(L.mat, dispersion ? pt.lambda_nm : lam0, n);
            if (covers) mats.push_back(L);
            else skipped << L.mat;
        }
        prob = optics::buildNeedleProblem(palette, targetBands(), aoiDeg());
    }
    const QString skipNote = skipped.isEmpty() ? QString()
        : QStringLiteral("\n") + I18n::tr("tfc_mat_skipped").arg(skipped.join(QStringLiteral(", ")));
    if (mats.size() < 2) {
        QMessageBox::information(this, title,
                                 I18n::tr(swap ? "tfc_mat_one" : "tfc_ndl_mats") + skipNote);
        return;
    }
    if (!prob.valid) {
        QMessageBox::warning(this, title, I18n::tr("tfc_opt_fail"));
        return;
    }

    const optics::NeedleOptions opt;
    const QString key = needleInputKey();
    auto out = std::make_shared<optics::NeedleResult>();
    auto sw = std::make_shared<optics::NeedleResult>();   // 材料の選び直し
    auto fault = std::make_shared<std::string>();
    m_needleBusy = true;
    m_optButton->setEnabled(false);
    const QString label = m_optButton->text();
    m_optButton->setText(I18n::tr("tfc_ndl_running"));
    // 例外をスレッド外へ漏らさない (QThread 内で投げると std::terminate)
    QThread *th = QThread::create([prob, start, opt, needle, swap, out, sw, fault] {
        try {
            if (swap) *sw = optics::materialOptimize(prob, start, opt);
            if (!needle) *out = *sw;
            else *out = optics::needleOptimize(prob, sw->valid ? sw->stack : start, opt);
        } catch (const std::exception &e) {
            *fault = e.what();
        } catch (...) {
            *fault = "unknown exception";
        }
    });
    connect(th, &QThread::finished, th, &QObject::deleteLater);
    connect(th, &QThread::finished, this,
            [this, title, label, key, mats, opt, start, needle, skipNote, out, sw, fault] {
        m_needleBusy = false;
        m_optButton->setEnabled(true);
        m_optButton->setText(label);
        optics::NeedleResult r = *out;
        // 材料の選び直しから続けたニードル法は、元の設計を出発点として報告する
        if (sw->valid && r.valid) {
            r.meritStart = sw->meritStart;
            r.meritRefined = sw->meritRefined;
        }
        QString why;
        switch (r.stop) {
        case optics::NeedleStop::Optimal: why = I18n::tr("tfc_ndl_s_opt"); break;
        case optics::NeedleStop::NoGain:  why = I18n::tr(needle ? "tfc_ndl_s_gain"
                                                             : "tfc_mat_s_gain"); break;
        case optics::NeedleStop::LayerLimit:
            why = I18n::tr("tfc_ndl_s_layers").arg(opt.maxLayers); break;
        case optics::NeedleStop::InsertionLimit:
            why = I18n::tr(needle ? "tfc_ndl_s_ins" : "tfc_mat_s_lim")
                      .arg(opt.maxInsertions); break;
        }
        QStringList names;
        if (!needle)
            for (const optics::NeedleLayer &nl : r.stack) names << matLabel(mats[nl.mat].mat);
        const QString ask = needle
            ? I18n::tr("tfc_ndl_apply")
                  .arg(QString::number(r.meritStart, 'g', 4),
                       QString::number(r.meritEnd, 'g', 4),
                       QString::number(start.size()),
                       QString::number(r.stack.size()),
                       QString::number(r.insertions),
                       QString::number(r.meritRefined, 'g', 4),
                       sw->valid ? why + QStringLiteral("\n") + I18n::tr("tfc_mat_swaps")
                                       .arg(sw->insertions)
                                       .arg(QString::number(sw->meritEnd, 'g', 4))
                                 : why)
            : I18n::tr("tfc_mat_apply")
                  .arg(QString::number(r.meritStart, 'g', 4),
                       QString::number(r.meritEnd, 'g', 4),
                       QString::number(r.insertions),
                       QString::number(start.size()),
                       QString::number(r.stack.size()),
                       QString::number(r.meritRefined, 'g', 4),
                       names.join(QStringLiteral(" / ")));
        if (!fault->empty()) {
            QMessageBox::warning(this, title, I18n::tr("tfc_ndl_internal")
                                     .arg(QString::fromStdString(*fault)));
        } else if (key != needleInputKey()) {
            // 実行中に設計が変わった — 古い設計への結果で上書きしない
            QMessageBox::information(this, title, I18n::tr("tfc_ndl_stale"));
        } else if (!r.valid) {
            QMessageBox::warning(this, title, I18n::tr("tfc_opt_fail"));
        } else if (!(r.meritEnd < r.meritStart)) {
            QMessageBox::information(this, title, I18n::tr("tfc_ndl_none")
                .arg(QString::number(r.meritStart, 'g', 4), why) + skipNote);
        } else if (QMessageBox::question(this, title, ask + skipNote) == QMessageBox::Yes) {
            // 層数が変わるので、膜厚だけの最適化と違って確認してから置き換える
            m_stack.clear();
            for (const optics::NeedleLayer &nl : r.stack) {
                StackLayer L = mats[nl.mat];
                L.d_nm = nl.d_nm;
                m_stack.push_back(L);
            }
            rebuildLayerTable();
            recompute();
        }
        emit needleFinished();
    });
    th->start();
}

// ── 成膜レシピの書き出し ────────────────────────────────────────────────────
// 実際に成膜するときに要るもの (層順・材料・物理膜厚・光学膜厚) と、その値が
// 何を前提にしているか (λ₀・入射角・分散/吸収の扱い) を 1 ファイルにまとめる。
void ThinFilmTab::exportRecipe()
{
    const double lam0 = lambda0();
    QString out;
    out += QStringLiteral("# OpenFDTD-X thin-film recipe\n");
    out += QStringLiteral("# lambda0[nm] = %1\n").arg(lam0, 0, 'g', 8);
    out += QStringLiteral("# aoi[deg] = %1\n").arg(aoiDeg(), 0, 'g', 6);
    out += QStringLiteral("# incident = %1\n")
               .arg(matLabel(QString::fromUtf8(
                   kIncidentIds[qBound(0, m_incident->currentIndex(), 1)])));
    out += QStringLiteral("# substrate = %1\n")
               .arg(matLabel(QString::fromUtf8(
                   kSubstrateIds[qBound(0, m_substrate->currentIndex(), 4)])));
    out += QStringLiteral("# dispersion = %1, absorption = %2\n")
               .arg(m_useDispersion->isChecked() ? "on" : "off")
               .arg(m_useAbsorption->isChecked() ? "on" : "off");
    out += QStringLiteral("# thickness tolerance 1sigma[%] = %1%2\n")
               .arg(m_thickErr->text().trimmed())
               .arg(m_systematic->isChecked() ? " (+ systematic drift)" : "");
    out += QStringLiteral("# deposition order: layer 1 is next to the incident "
                          "medium (deposit from the substrate side upward)\n");
    out += QStringLiteral("layer,material,n@lambda0,k,d_phys[nm],"
                          "optical_thickness[nd/lambda0],enabled\n");

    for (int i = 0; i < m_stack.size(); ++i) {
        const StackLayer &L = m_stack[i];
        double n = 0.0;
        const bool haveN = indexOf(L.mat, lam0, n) && n > 0.0;
        out += QStringLiteral("%1,%2,%3,%4,%5,%6,%7\n")
                   .arg(i + 1)
                   .arg(matLabel(L.mat))
                   .arg(haveN ? QString::number(n, 'f', 5)
                              : I18n::tr("tfc_na"))
                   .arg(L.k, 0, 'f', 5)
                   .arg(L.d_nm, 0, 'f', 3)
                   .arg(haveN ? QString::number(n * L.d_nm / lam0, 'f', 5)
                              : I18n::tr("tfc_na"))
                   .arg(L.enabled ? 1 : 0);
    }
    tabhelp::saveTextFile(this, I18n::tr("tfc_recipe_title"),
                          QStringLiteral("thinfilm_recipe.csv"),
                          I18n::tr("tfc_recipe_filter"), out);
}

// ── 膜厚感度の一覧 ──────────────────────────────────────────────────────────
// 「どの層をどれだけ精密に作る必要があるか」を層ごとに出す。まとめ行
// (最悪層) はタブ本体に出ているので、ここは全層の内訳を見せる。
void ThinFilmTab::showSensitivity()
{
    const QString title = I18n::tr("tfc_sens_title");
    const optics::SensitivityResult s =
        optics::thicknessSensitivity(makeStackFn(), targetBands(), aoiDeg(), 0.5);
    if (!s.valid || s.dQ_pctPerNm.empty()) {
        QMessageBox::warning(this, title, I18n::tr("tfc_sens_fail"));
        return;
    }
    // 感度は「有効な層」だけに対して返るので、対応する層番号を作る
    std::vector<int> idx;
    for (int i = 0; i < m_stack.size(); ++i)
        if (m_stack[i].enabled) idx.push_back(i);
    if (idx.size() != s.dQ_pctPerNm.size()) {
        QMessageBox::warning(this, title, I18n::tr("tfc_sens_fail"));
        return;
    }

    QDialog dlg(this);
    dlg.setWindowTitle(title);
    auto *v = new QVBoxLayout(&dlg);
    v->addWidget(new QLabel(I18n::tr("tfc_sens_head"), &dlg));

    auto *tbl = new QTableWidget(int(idx.size()), 4, &dlg);
    tbl->setHorizontalHeaderLabels({ I18n::tr("tfc_c_layer"),
                                     I18n::tr("tfc_c_mat"),
                                     I18n::tr("tfc_c_dphys"),
                                     I18n::tr("tfc_c_sens") });
    tbl->verticalHeader()->setVisible(false);
    tbl->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    tbl->setEditTriggers(QAbstractItemView::NoEditTriggers);
    for (size_t r = 0; r < idx.size(); ++r) {
        const StackLayer &L = m_stack[idx[r]];
        tbl->setItem(int(r), 0, numItem(QString::number(idx[r] + 1)));
        tbl->setItem(int(r), 1, textItem(matLabel(L.mat)));
        tbl->setItem(int(r), 2, numItem(QString::number(L.d_nm, 'f', 2)));
        tbl->setItem(int(r), 3,
                     numItem(QString::number(s.dQ_pctPerNm[r], 'f', 4)));
        if (int(r) == s.worst)
            for (int c = 0; c < 4; ++c) {
                QFont f = tbl->item(int(r), c)->font();
                f.setBold(true);
                tbl->item(int(r), c)->setFont(f);
            }
    }
    tbl->setMinimumSize(460, 260);
    v->addWidget(tbl);
    v->addWidget(new QLabel(I18n::tr("tfc_sens_note"), &dlg));

    auto *box = new QDialogButtonBox(QDialogButtonBox::Close, &dlg);
    connect(box, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    connect(box, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    v->addWidget(box);
    dlg.exec();
}

// ── 製造誤差モンテカルロ ────────────────────────────────────────────────────
void ThinFilmTab::runMonteCarlo()
{
    const optics::StackAtLambda fn = makeStackFn();
    const std::vector<optics::TargetBand> tb = targetBands();

    optics::ToleranceOptions o;
    o.trials = 1000;
    bool sOk = false;
    const double sigmaPct = m_thickErr->text().trimmed().toDouble(&sOk);
    o.sigmaRel = (sOk && sigmaPct >= 0.0) ? sigmaPct / 100.0 : 0.005;
    o.systematic = m_systematic->isChecked();
    if (m_correlated->isChecked()) {
        bool cOk = false;
        const double rho = m_correlation->text().trimmed().toDouble(&cOk);
        // 範囲外は 0..1 へ丸める (monteCarlo 側も丸めるが、画面に出す値と
        // 実際に使う値を一致させるためここでも同じ値にする)
        o.correlation = (cOk) ? std::min(std::max(rho, 0.0), 1.0) : 0.5;
    }

    bool ixOk = false;
    const QString ixText = m_indexErr->text().trimmed();
    const double ixPct = ixText.isEmpty() ? 0.0 : ixText.toDouble(&ixOk);
    if (!(ixText.isEmpty() || ixOk) || !(ixPct >= 0.0) || !std::isfinite(ixPct)) {
        m_yieldBadge->setText(I18n::tr("tfc_index_bad"));
        m_yieldBadge->setStyleSheet(badgeCss("err"));
        return;
    }
    o.sigmaIndex = ixPct / 100.0;
    if (m_indexCommon->isChecked()) {
        // 計算に入る層 (有効な層) と同じ並びの材料番号
        QStringList ids;
        for (const StackLayer &L : m_stack) {
            if (!L.enabled) continue;
            if (!ids.contains(L.mat)) ids << L.mat;
            o.indexGroup.push_back(int(ids.indexOf(L.mat)));
        }
    }

    o.monitor = optics::FilmMonitor(qBound(0, m_monitoring->checkedId(), 2));
    const bool optical = (o.monitor != optics::FilmMonitor::Quartz);
    if (optical) {
        const QString lt = m_monLambda->text().trimmed();
        bool lOk = true, nOk = false;
        o.monitorLambda_nm = lt.isEmpty() ? lambda0() : lt.toDouble(&lOk);
        o.sigmaSignal = m_monSigma->text().trimmed().toDouble(&nOk) / 100.0;
        if (!lOk || !nOk) o.sigmaSignal = -1.0;   // 不正な入力 → 計算しない
    }

    // 1000 試行 × 数十波長で数百 ms 程度 (43 層で実測 ~0.2 s)。
    // 進行中であることを砂時計カーソルで示す。
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const optics::ToleranceResult r = optics::monteCarlo(fn, tb, aoiDeg(), o);
    QApplication::restoreOverrideCursor();

    if (!r.valid) {
        m_yieldBadge->setText(I18n::tr(optical ? "tfc_mon_fail"
                                               : "tfc_yield_fail"));
        m_yieldBadge->setStyleSheet(badgeCss("err"));
        return;
    }
    // 歩留まりは σ・系統誤差・相関の 3 つの前提で変わる。数字だけ出すと
    // 別の前提で出した値と見分けが付かないので、必ず前提を併記する。
    QString model;
    if (optical)
        model = I18n::tr("tfc_yield_opt")
                    .arg(QString::number(o.monitorLambda_nm, 'g', 6),
                         QString::number(o.sigmaSignal * 100.0, 'g', 3),
                         QString::number(r.opticalLayers),
                         QString::number(r.quartzLayers),
                         QString::number(r.thickRms * 100.0, 'g', 3));
    // 膜厚で止めた層があるときだけ、その誤差の前提を書く
    if (!optical || r.quartzLayers > 0) {
        model += I18n::tr(optical ? "tfc_yield_qpart" : "tfc_yield_model")
                     .arg(QString::number(o.sigmaRel * 100.0, 'g', 3));
        if (o.systematic) model += I18n::tr("tfc_yield_sys");
        model += (o.correlation > 0.0)
                     ? I18n::tr("tfc_yield_corr")
                           .arg(QString::number(o.correlation, 'g', 3))
                     : I18n::tr("tfc_yield_indep");
    }
    if (o.sigmaIndex > 0.0)
        model += I18n::tr(o.indexGroup.empty() ? "tfc_yield_index_i"
                                               : "tfc_yield_index_c")
                     .arg(QString::number(ixPct, 'g', 3));
    if (r.blindLayers > 0)
        model += I18n::tr("tfc_yield_blind").arg(r.blindLayers);
    // 公称設計が許容内に入っていないなら、歩留まりが低い原因は製造誤差では
    // なく設計そのもの。σ を下げても上がらないので、そう書く
    // (「歩留まり 0%」だけだと製造の問題に見える)。
    if (!r.nominalPass)
        model += I18n::tr("tfc_yield_nominal_fail")
                     .arg(QString::number(r.meritNominal, 'g', 3));
    m_yieldBadge->setText(I18n::tr("tfc_yield_fmt")
                              .arg(QString::number(r.yield * 100.0, 'f', 1))
                              .arg(r.passed)
                              .arg(r.trials)
                          + QStringLiteral(" ") + model);
    m_yieldBadge->setStyleSheet(badgeCss(r.yield >= 0.9 ? "ok"
                                       : r.yield >= 0.5 ? "warn" : "err"));
}
