// TransmissionLineTab.cpp
#include "TransmissionLineTab.h"
#include "TabHelpers.h"
#include "../core/Project.h"
#include "../core/CoupledLines.h"
#include "../core/Discontinuity.h"
#include "../core/EyeDiagram.h"
#include "../core/TransmissionLine.h"
#include "../io/Touchstone.h"
#include "../widgets/MiniPlot.h"
#include "../widgets/SectionBox.h"
#include "../I18n.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QSpinBox>
#include <QStackedWidget>
#include <QTableWidget>
#include <QVBoxLayout>

#include <cmath>

using namespace ofd;

// ── タブ専用語彙 (file-local 登録, 接頭辞 tln_) ─────────────────────────────
namespace {
const bool s_i18n = [] {
    using ofd::I18n;
    I18n::reg("tln_title", "伝送線路特性 (OpenFDTD §2.14)",
              "Transmission line (OpenFDTD §2.14)");
    I18n::reg("tln_hint",
              "マイクロストリップ・ストリップライン・同軸・平行 2 線・"
              "コプレーナの準 TEM 解析。断面と材料から Z₀ / ε_eff / γ / S を"
              "閉形式で計算します。",
              "Quasi-TEM analysis of microstrip, stripline, coaxial, two-wire "
              "and coplanar lines. Z0 / eps_eff / gamma / S are computed in "
              "closed form from the cross-section and the materials.");

    // 断面
    I18n::reg("tln_geom", "断面と材料", "Cross-section and materials");
    I18n::reg("tln_kind", "線路種別", "Line type");
    I18n::reg("tln_k_ms",   "マイクロストリップ", "Microstrip");
    I18n::reg("tln_k_sl",   "ストリップライン", "Stripline");
    I18n::reg("tln_k_coax", "同軸", "Coaxial");
    I18n::reg("tln_k_2w",   "平行 2 線", "Two-wire");
    I18n::reg("tln_k_cpw",  "コプレーナ (CPW)", "Coplanar (CPW)");
    I18n::reg("tln_w", "線路幅 W [mm]", "Strip width W [mm]");
    I18n::reg("tln_h", "基板厚 h [mm]", "Substrate height h [mm]");
    I18n::reg("tln_b_sl", "地板間隔 b [mm]", "Ground spacing b [mm]");
    I18n::reg("tln_a", "内導体半径 a [mm]", "Inner radius a [mm]");
    I18n::reg("tln_b", "外導体内半径 b [mm]", "Outer radius b [mm]");
    I18n::reg("tln_d", "中心間隔 D [mm]", "Centre spacing D [mm]");
    I18n::reg("tln_dia", "線径 d [mm]", "Wire diameter d [mm]");
    I18n::reg("tln_s_cpw", "中心導体幅 S [mm]", "Centre conductor width S [mm]");
    I18n::reg("tln_slot", "スロット幅 W [mm]", "Slot width W [mm]");
    I18n::reg("tln_epsr", "比誘電率 εr", "Relative permittivity epsr");
    I18n::reg("tln_tand", "誘電正接 tanδ", "Loss tangent tan(delta)");
    I18n::reg("tln_sigma", "導体導電率 σ [MS/m]", "Conductivity sigma [MS/m]");
    I18n::reg("tln_length", "線路長 [mm]", "Line length [mm]");
    I18n::reg("tln_freq", "周波数 [GHz]", "Frequency [GHz]");
    I18n::reg("tln_z0ref", "基準インピーダンス [Ω]", "Reference impedance [ohm]");

    // 特性インピーダンス Z₀
    I18n::reg("tln_z0", "特性インピーダンス Z₀", "Characteristic impedance Z₀");
    I18n::reg("tln_z0_method", "抽出手法", "Extraction method");
    I18n::reg("tln_z0_vi", "V/I 法", "V/I method");
    I18n::reg("tln_z0_power", "電力定義", "Power definition");
    I18n::reg("tln_z0_static", "静電容量法", "Static capacitance method");
    I18n::reg("tln_z0_freqdep", "周波数依存 Z₀(f)", "Frequency-dependent Z₀(f)");
    I18n::reg("tln_z0_reim", "実部・虚部分離", "Separate real / imaginary parts");
    I18n::reg("tln_uw_method",
              "抽出手法の選択 — 準 TEM ではこの 3 定義は一致するので値は"
              "変わりません (差が出るのは非 TEM モード)",
              "the extraction method — the three definitions coincide in the "
              "quasi-TEM range, so the number does not change (they differ "
              "only for non-TEM modes)");

    // 伝搬定数 γ
    I18n::reg("tln_gamma", "伝搬定数 γ = α + jβ", "Propagation constant γ = α + jβ");
    I18n::reg("tln_g_beta", "伝搬定数 β(f)", "Phase constant β(f)");
    I18n::reg("tln_g_vp", "位相速度 v_p", "Phase velocity v_p");
    I18n::reg("tln_g_vg", "群速度 v_g", "Group velocity v_g");
    I18n::reg("tln_g_alpha", "減衰定数 α (dB/m)", "Attenuation constant α (dB/m)");
    I18n::reg("tln_g_eeff", "実効誘電率 ε_eff", "Effective permittivity ε_eff");

    // Sパラメータ
    I18n::reg("tln_spara", "Sパラメータ", "S-parameters");
    I18n::reg("tln_ports", "ポート数", "Port count");
    I18n::reg("tln_s_mag", "S11/S21 振幅・位相", "S11/S21 magnitude and phase");
    I18n::reg("tln_s_il", "挿入損失 IL", "Insertion loss IL");
    I18n::reg("tln_s_rl", "リターンロス RL", "Return loss RL");
    I18n::reg("tln_s_delay", "群遅延 τ_g(f)", "Group delay τ_g(f)");
    I18n::reg("tln_s_touchstone", "Touchstone .s2p 出力", "Touchstone .s2p output");
    I18n::reg("tln_s2p_btn", "💾 .s2p 書出 (周波数掃引)",
              "💾 Export .s2p (frequency sweep)");
    I18n::reg("tln_s2p_title", "Touchstone .s2p の書出",
              "Export a Touchstone .s2p file");
    I18n::reg("tln_s2p_filter", "Touchstone 2ポート (*.s2p);;すべてのファイル (*)",
              "Touchstone 2-port (*.s2p);;All files (*)");
    I18n::reg("tln_s2p_ok", "書き出しました: %1\n%2 点 (%3 〜 %4 GHz)",
              "Written: %1\n%2 points (%3 to %4 GHz)");
    I18n::reg("tln_s2p_ng", "書き出せませんでした: %1", "Could not write: %1");
    I18n::reg("tln_uw_ports",
              "ポート数 — 一様な線路 1 本は本質的に 2 ポートなので、"
              "3 ポート以上は回路網の定義が要ります (未実装)",
              "the port count — a single uniform line is inherently a 2-port, "
              "so more ports need a network definition (not implemented)");

    // 不連続部・整合
    I18n::reg("tln_disc", "不連続部・整合", "Discontinuities and matching");
    I18n::reg("tln_d_bend", "直角ベンドの反射", "Right-angle bend reflection");
    I18n::reg("tln_d_step", "ステップ不連続", "Step discontinuity");
    I18n::reg("tln_d_gap", "ギャップ (直列結合)", "Gap (series coupling)");
    // 不連続部 (core/Discontinuity — マイクロストリップのみ)
    I18n::reg("tln_dc_miter", "ベンドの形", "Bend shape");
    I18n::reg("tln_dc_sharp", "直角そのまま", "Plain right angle");
    I18n::reg("tln_dc_mitered", "50% 留め切り", "50% mitred");
    I18n::reg("tln_dc_w2", "ステップ先の線路幅 W2 [mm]", "Line width after the step W2 [mm]");
    I18n::reg("tln_dc_gs", "ギャップの間隔 s [mm]", "Gap spacing s [mm]");
    I18n::reg("tln_dc_kind",
              "▸ 不連続部の式はマイクロストリップのものです。断面種別をマイクロストリップに"
              "すると計算します。",
              "▸ The discontinuity formulas are for microstrip. Switch the cross-section to "
              "microstrip to compute them.");
    I18n::reg("tln_dc_note",
              "▸ 直列 L — 並列 C — 直列 L の等価回路です (無損失・導体厚ゼロ)。ベンドは両側とも"
              "この線路の Z₀、ステップは各側の線路の Z₀ を基準にした S なので、ステップの S11 は"
              "段差そのものの反射に寄生分を足したものです。ベンドの L が負になるのは細い線路で"
              "起きる基準面の補正で、誤りではありません。適用範囲外の値は参考値です。",
              "▸ Equivalent circuit of series L, shunt C, series L (lossless, zero conductor "
              "thickness). The bend's S uses this line's Z₀ on both sides and the step's uses "
              "each side's own Z₀, so the step's S11 is the reflection of the step itself plus "
              "the parasitics. A negative bend L on narrow lines is a reference-plane "
              "correction, not an error. Values outside the fitted range are for reference only.");
    I18n::reg("tln_dc_bad",
              "▸ ステップ: 幅の比が 1 に近すぎて式の外挿が破綻します (並列容量が負になる)。"
              "W2 をこの線路の幅から離してください。",
              "▸ Step: the width ratio is too close to 1 and the formula breaks down (the shunt "
              "capacitance comes out negative). Move W2 further from this line's width.");
    I18n::reg("tln_dc_bc", "ベンド: 並列容量 C", "Bend: shunt capacitance C");
    I18n::reg("tln_dc_bl", "ベンド: 腕ごとの直列 L", "Bend: series L per arm");
    I18n::reg("tln_dc_bs11", "ベンド: |S11| (この周波数)", "Bend: |S11| (this frequency)");
    I18n::reg("tln_dc_bs21", "ベンド: 挿入損失", "Bend: insertion loss");
    I18n::reg("tln_dc_z2", "ステップ: W2 側の Z₀", "Step: Z₀ on the W2 side");
    I18n::reg("tln_dc_ideal", "ステップ: 段差だけの反射 |Γ|", "Step: reflection of the step alone |Γ|");
    I18n::reg("tln_dc_sc", "ステップ: 並列容量 C", "Step: shunt capacitance C");
    I18n::reg("tln_dc_sl", "ステップ: 直列 L (この線路側 / W2 側)",
              "Step: series L (this side / W2 side)");
    I18n::reg("tln_dc_ss11", "ステップ: |S11| (この周波数)", "Step: |S11| (this frequency)");
    I18n::reg("tln_dc_kjk", "Kirschning, Jansen, Koster (1983) の実測合わせ式",
              "Kirschning, Jansen & Koster (1983), fitted to measurements");
    I18n::reg("tln_dc_gup", "Gupta, Garg, Bahl (1979) の近似式",
              "Gupta, Garg & Bahl (1979) approximation");
    I18n::reg("tln_dc_out", "参考値 — 適用範囲外 (%1)", "Reference only — outside the fitted range (%1)");
    I18n::reg("tln_dc_rb", "W/h 0.2〜6、εr 2.36〜10.4、f·h ≤ 12 GHz·mm",
              "W/h 0.2 to 6, εr 2.36 to 10.4, f·h ≤ 12 GHz·mm");
    I18n::reg("tln_dc_rs", "εr ≤ 10、幅の比 1.5〜3.5", "εr ≤ 10, width ratio 1.5 to 3.5");
    I18n::reg("tln_dc_gam", "Z₀ の段差 |Z₂ − Z₁| / (Z₂ + Z₁)", "Step in Z₀ |Z₂ − Z₁| / (Z₂ + Z₁)");
    I18n::reg("tln_dc_circ", "等価回路の S (ABCD から)", "S of the equivalent circuit (from ABCD)");
    I18n::reg("tln_dc_y", "|S11| [dB]", "|S11| [dB]");
    I18n::reg("tln_dc_lb", "ベンド", "Bend");
    I18n::reg("tln_dc_ls", "ステップ", "Step");
    // ギャップ・開放端 (π 形回路)
    I18n::reg("tln_dc_gcs", "ギャップ: 直列容量 C_S", "Gap: series capacitance C_S");
    I18n::reg("tln_dc_gcp", "ギャップ: 各端の並列容量 C_P", "Gap: shunt capacitance C_P at each end");
    I18n::reg("tln_dc_gend", "開放端: 容量 C_end / 延長長 Δl",
              "Open end: capacitance C_end / extension Δl");
    I18n::reg("tln_dc_gs21", "ギャップ: 通過 |S21| (この周波数)", "Gap: transmission |S21| (this frequency)");
    I18n::reg("tln_dc_gs11", "ギャップ: |S11| (この周波数)", "Gap: |S11| (this frequency)");
    I18n::reg("tln_dc_rg", "W/h 0.1〜3、εr 6〜13、s/h ≥ 0.2、0.2〜18 GHz",
              "W/h 0.1 to 3, εr 6 to 13, s/h ≥ 0.2, 0.2 to 18 GHz");
    I18n::reg("tln_dc_ham", "Hammerstad の式との差 %1 %", "differs from Hammerstad's formula by %1 %");
    I18n::reg("tln_dc_gpi", "π 形回路の S (ABCD から)", "S of the π circuit (from ABCD)");
    I18n::reg("tln_dc_lg", "ギャップ |S21|", "Gap |S21|");
    I18n::reg("tln_dc_gnote",
              "▸ ギャップは並列 C_P — 直列 C_S — 並列 C_P の π 形回路です (先の幅 W2 が"
              "「同じ幅」なら両側ともこの線路、幅を入れるとこの線路と幅 W2 の線路の間で、"
              "C_P は各側の開放端から決まり、S は各側の線路の Z₀ を基準にします)。"
              "図のギャップの線は |S11| ではなく通過 |S21| で、周波数とともに上がります。"
              "間隔を広げると C_S → 0、C_P → C_end となり、2 つの開放端に戻ります。幅が違うとき、間隔が"
              "s/h 0.2 より狭いと細い側の C_P が負になりますが、式の外挿による参考値です。",
              "▸ The gap is a π circuit of shunt C_P, series C_S and shunt C_P. With the far "
              "width W2 set to \"same width\" this line is on both sides; with a width entered, "
              "the gap sits between this line and a line of width W2, each C_P comes from that "
              "side's open end, and S uses each side's own Z₀. Its curve in the plot is the "
              "transmission |S21|, not |S11|, and it rises with frequency. Widening the gap "
              "sends C_S to 0 and C_P to C_end: two separate open ends. With different widths and a gap "
              "narrower than s/h = 0.2, the narrow side's C_P comes out negative: an "
              "extrapolation of the formula, for reference only.");
    I18n::reg("tln_dc_gw2", "ギャップの先の線路幅 W2 [mm]", "Line width beyond the gap W2 [mm]");
    I18n::reg("tln_dc_gw2same", "同じ幅", "same width");
    I18n::reg("tln_dc_gcp2", "ギャップ: 並列容量 C_P (この線路側 / W2 側)",
              "Gap: shunt capacitance C_P (this side / W2 side)");
    I18n::reg("tln_dc_rga", "W/h 0.1〜3、幅の比 ≤ 3、εr 6〜13、s/h ≥ 0.2、0.2〜18 GHz",
              "W/h 0.1 to 3, width ratio ≤ 3, εr 6 to 13, s/h ≥ 0.2, 0.2 to 18 GHz");
    // T 分岐 (3 ポート — Hammerstad 1981)
    I18n::reg("tln_d_tee", "T 分岐 (3 ポート)", "T-junction (3-port)");
    I18n::reg("tln_dc_tw3", "T 分岐の分岐側の幅 W3 [mm]", "T-junction branch width W3 [mm]");
    I18n::reg("tln_dc_twb", "T 分岐の主線路の反対側 (ポート 2) の幅 Wb [mm]",
              "T-junction main-line width on the far side (port 2) Wb [mm]");
    I18n::reg("tln_dc_tz3b", "T 分岐: 反対側 (Wb) / 分岐側 (W3) の Z₀",
              "T-junction: Z₀ of the far side (Wb) / the branch (W3)");
    I18n::reg("tln_dc_trefb", "T 分岐: 参照面の移動 この線路側 / Wb 側 / 分岐",
              "T-junction: reference-plane shift, this side / Wb side / branch");
    I18n::reg("tln_dc_ttab", "T 分岐: 主線路の変成比 n² (この線路側 / Wb 側)",
              "T-junction: main-line transformer ratio n² (this side / Wb side)");
    I18n::reg("tln_dc_tz3", "T 分岐: 分岐側 (W3) の Z₀", "T-junction: Z₀ of the branch (W3)");
    I18n::reg("tln_dc_tref", "T 分岐: 参照面の移動 主線路 / 分岐",
              "T-junction: reference-plane shift, main line / branch");
    I18n::reg("tln_dc_tta", "T 分岐: 主線路の変成比 n²", "T-junction: main-line transformer ratio n²");
    I18n::reg("tln_dc_tbt", "T 分岐: 接合点の並列サセプタンス B_T",
              "T-junction: shunt susceptance B_T at the junction");
    I18n::reg("tln_dc_ts11", "T 分岐: 主線路の反射 |S11|", "T-junction: main-line reflection |S11|");
    I18n::reg("tln_dc_ts21", "T 分岐: 主線路の通過 |S21|", "T-junction: main-line through |S21|");
    I18n::reg("tln_dc_ts31", "T 分岐: 分岐への結合 |S31|", "T-junction: coupling into the branch |S31|");
    I18n::reg("tln_dc_ts33", "T 分岐: 分岐側の反射 |S33|", "T-junction: branch reflection |S33|");
    I18n::reg("tln_dc_tham", "Hammerstad (1981) の等価回路", "Hammerstad (1981) equivalent circuit");
    I18n::reg("tln_dc_tideal", "理想の並列接続なら %1", "an ideal parallel connection gives %1");
    I18n::reg("tln_dc_rt", "最初の高次モードの遮断 f_p = %1 GHz より下",
              "below the first higher-order mode cutoff f_p = %1 GHz");
    I18n::reg("tln_dc_lt", "T 分岐 |S11|", "T-junction |S11|");
    I18n::reg("tln_dc_tnote",
              "▸ T 分岐は主線路 (ポート 1 側はこの線路、ポート 2 側は幅 Wb — 既定は同じ幅) に"
              "幅 W3 の分岐が付いた 3 ポートで、"
              "ポート 1・2 が主線路、3 が分岐です。各ポートの S はその腕の線路の Z₀ を基準にし、"
              "参照面 (主線路は分岐の中心から W3/2、分岐は主線路の中心から W/2 を表の移動だけ"
              "ずらした面。両側で幅が違うときの W は広い側) から見た接合部の値です。参照面までの線路は含みません。基準の列には、"
              "変成比 1・B_T = 0 の理想の並列接続で同じ値がいくつになるかを並べます。"
              "出典に適用範囲の明記は無いので、高次モードの遮断より下を目安にしています。",
              "▸ The T-junction is a 3-port: the main line runs straight through (this line on "
              "port 1's side and width Wb on port 2's side, the same width by default; "
              "ports 1 and 2) and a branch of width W3 leaves it (port 3). Each "
              "port's S uses that arm's own Z₀ and is the junction seen from its reference plane "
              "(W3/2 from the branch centre on the main line and W/2 from the main-line centre "
              "on the branch, W being the wider side when they differ, each moved by the shift "
              "in the table). The lines up to the "
              "reference planes are not included. The basis column shows what an ideal parallel "
              "connection (ratio 1, B_T = 0) would give. The source states no fitted range, so "
              "staying below the higher-order mode cutoff is used as the guide.");
    // クロス (4 ポート — Gupta ほか / Garg, Bahl)
    I18n::reg("tln_d_cross", "クロス (4 ポート)", "Cross junction (4-port)");
    I18n::reg("tln_dc_xw2", "クロスの交差する線路の幅 W2 [mm]", "Cross: width of the crossing line W2 [mm]");
    I18n::reg("tln_dc_xz2", "クロス: 交差する線路 (W2) の Z₀", "Cross: Z₀ of the crossing line (W2)");
    I18n::reg("tln_dc_xc", "クロス: 各ポートの並列 C (この線路 / W2 側)",
              "Cross: shunt C at each port (this line / W2 side)");
    I18n::reg("tln_dc_xl", "クロス: 各ポートの直列 L (この線路 / W2 側)",
              "Cross: series L at each port (this line / W2 side)");
    I18n::reg("tln_dc_xlc", "クロス: 中点の間の L_c", "Cross: centre inductance L_c");
    I18n::reg("tln_dc_xs11", "クロス: この線路の反射 |S11|", "Cross: reflection on this line |S11|");
    I18n::reg("tln_dc_xs31", "クロス: この線路の通過 |S31|", "Cross: through on this line |S31|");
    I18n::reg("tln_dc_xs21", "クロス: 交差する線路への結合 |S21|",
              "Cross: coupling into the crossing line |S21|");
    I18n::reg("tln_dc_xs22", "クロス: 交差する線路の反射 |S22|",
              "Cross: reflection on the crossing line |S22|");
    I18n::reg("tln_dc_xgup", "Gupta ほか (1996) / Garg, Bahl (1978) の近似式",
              "Gupta et al. (1996) / Garg & Bahl (1978) approximation");
    I18n::reg("tln_dc_rx", "C は W/h 0.3〜3、L は W/h 0.5〜2", "C: W/h 0.3 to 3; L: W/h 0.5 to 2");
    I18n::reg("tln_dc_lx", "クロス |S11|", "Cross |S11|");
    I18n::reg("tln_dc_xnote",
              "▸ クロスはこの線路 (ポート 1・3) と幅 W2 の線路 (ポート 2・4) が交差する 4 ポートで、"
              "各ポートに並列 C と、中点への直列 L、2 つの中点の間に L_c を置いた回路です。"
              "式は εr = 9.9 の基板で作られたもので、ほかの基板では C を線路の Z₀・εe の比で"
              "補正しています。C は線路として数えた分からの超過分なので幅の組み合わせで負にもなり、"
              "L_c はふつう負です (出典の注記どおり。外に線路をつないだ形でだけ意味を持ちます)。"
              "S は各線路の Z₀ を基準にし、基準の列には寄生分の無い 4 本の並列接続の値を並べます。",
              "▸ The cross is a 4-port where this line (ports 1 and 3) crosses a line of width W2 "
              "(ports 2 and 4). The circuit has a shunt C at each port, a series L from each port "
              "to a centre node, and L_c between the two centre nodes. The formulas were fitted "
              "on εr = 9.9, so on other substrates C is scaled by the ratio of the lines' Z₀ and "
              "εe. C is the excess over what the lines already count, so some width combinations "
              "make it negative, and L_c is normally negative (as the source notes; it only has "
              "meaning with lines attached). S uses each line's own Z₀, and the basis column "
              "shows the value for four lines joined in parallel with no parasitics.");
    I18n::reg("tln_d_xtalk", "近端/遠端クロストーク NEXT/FEXT",
              "Near/far-end crosstalk NEXT/FEXT");
    I18n::reg("tln_d_eye", "アイダイアグラム", "Eye diagram");
    I18n::reg("tln_uw_disc",
              "向かい合う腕で幅の違うクロス (出典の式は向かい合う腕が同じ幅の形だけ)",
              "crosses whose opposite arms differ in width (the source formulas cover only "
              "crosses whose opposite arms have the same width)");
    I18n::reg("tln_uw_disc_ok",
              "直角ベンド・幅のステップ・ギャップ (同じ幅 / 幅の違う 2 本) と開放端・T 分岐 "
              "(主線路の両側で同じ幅 / 違う幅)・"
              "クロス (マイクロストリップ)",
              "the right-angle bend, the width step, the gap (equal or different widths), the "
              "open end, the T-junction (the same or different widths on the two sides of the "
              "main line) and the cross (microstrip)");
    // クロストーク (実装済み)
    I18n::reg("tln_xt_show", "同じ線路をもう 1 本並べたときのクロストークを計算する",
              "Compute the crosstalk to a second identical line");
    I18n::reg("tln_xt_gap", "線路の間隔 S (縁から縁) [mm]", "Edge-to-edge gap S [mm]");
    I18n::reg("tln_xt_hint",
              "▸ 2 本とも、上の断面・線路長・基準インピーダンスを使います。両端とも基準"
              "インピーダンスで終端した値です。ポート 1 / 2 = 線路 A の手前 / 奥、"
              "3 / 4 = 線路 B の手前 / 奥。",
              "▸ Both lines use the cross-section, length and reference impedance above, with "
              "all four ends terminated in the reference impedance. Ports 1 / 2 are the near / "
              "far ends of line A, 3 / 4 those of line B.");
    I18n::reg("tln_xt_kind",
              "▸ クロストークはマイクロストリップとストリップラインだけに対応しています。",
              "▸ Crosstalk is available for microstrip and stripline only.");
    I18n::reg("tln_xt_bad",
              "▸ この寸法では解けません (間隔が 0、または幅が基板厚に比べて広すぎます)。",
              "▸ These dimensions cannot be solved (zero gap, or a strip far too wide for the "
              "substrate).");
    I18n::reg("tln_xt_ze", "偶モード Z₀e", "Even-mode Z₀e");
    I18n::reg("tln_xt_zo", "奇モード Z₀o", "Odd-mode Z₀o");
    I18n::reg("tln_xt_zd", "差動インピーダンス 2·Z₀o", "Differential impedance 2·Z₀o");
    I18n::reg("tln_xt_ee", "ε_eff (偶 / 奇)", "ε_eff (even / odd)");
    I18n::reg("tln_xt_dt", "偶・奇モードの到着時刻の差", "Even/odd arrival-time difference");
    I18n::reg("tln_xt_next", "近端クロストーク NEXT (S31)", "Near-end crosstalk NEXT (S31)");
    I18n::reg("tln_xt_fext", "遠端クロストーク FEXT (S41)", "Far-end crosstalk FEXT (S41)");
    I18n::reg("tln_xt_num", "電荷分布を数値で解いた値 (準 TEM、導体厚 0)",
              "Numerical charge solution (quasi-TEM, zero thickness)");
    I18n::reg("tln_xt_modes", "偶・奇モードの重ね合わせ", "Even/odd mode superposition");
    I18n::reg("tln_xt_f", "周波数 [GHz]", "Frequency [GHz]");
    I18n::reg("tln_xt_y", "クロストーク [dB]", "Crosstalk [dB]");
    I18n::reg("tln_xt_note",
              "▸ 導体厚は 0 とします。厚い導体では奇モードの Z₀ が下がり、結合はこれより"
              "強くなります。ストリップラインは 2 つのモードの速さが同じなので、遠端に出るのは"
              "終端の不整合の分だけです。",
              "▸ The conductor thickness is zero. Thick conductors lower the odd-mode Z₀ and "
              "couple more strongly. In stripline both modes travel at the same speed, so the "
              "far end only sees what the termination mismatch reflects.");
    I18n::reg("tln_s4p_btn", "💾 .s4p 書出 (周波数掃引)", "💾 Export .s4p (frequency sweep)");
    I18n::reg("tln_s4p_filter", "Touchstone 4ポート (*.s4p);;すべてのファイル (*)",
              "Touchstone 4-port (*.s4p);;All files (*)");
    // アイダイアグラム (実装済み)
    I18n::reg("tln_eye_show", "アイダイアグラムを描く", "Draw the eye diagram");
    I18n::reg("tln_eye_rate", "ビットレート [Gbps]", "Bit rate [Gbps]");
    I18n::reg("tln_eye_prbs", "PRBS 次数 (周期 2ⁿ−1)", "PRBS order (2^n-1)");
    I18n::reg("tln_eye_rise", "遷移時間 [ps]", "Transition time [ps]");
    I18n::reg("tln_eye_x", "時間 [ps]", "Time [ps]");
    I18n::reg("tln_eye_y", "受信電圧 [V]", "Received voltage [V]");
    I18n::reg("tln_eye_note",
              "開口 %1 V (送信振幅 2.000 V に対して) / 開口幅 %2 ps "
              "(1 UI = %3 ps) / データ依存ジッタ %4 ps。線路の S21(f) を掛けた"
              "受信波形を PRBS 1 周期の巡回畳み込みで求め、1 UI ごとに"
              "折り返しています。",
              "Opening %1 V (against a 2.000 V transmitted swing) / opening "
              "width %2 ps (1 UI = %3 ps) / data-dependent jitter %4 ps. The "
              "received waveform is the cyclic convolution of one PRBS period "
              "with the line's S21(f), folded every UI.");
    I18n::reg("tln_eye_shut",
              "アイは閉じています (開口 %1 V ≤ 0) — この線路長・ビットレート"
              "では判定できません。",
              "The eye is shut (opening %1 V <= 0) -- this length and bit rate "
              "cannot be sliced.");
    I18n::reg("tln_eye_alias",
              " ⚠ 1 UI あたりの標本数がチャネルを解像できていません "
              "(|S21| がナイキストで %1)。折り返しで開口が正しく出ないので、"
              "ビットレートを下げるか線路を長くしてください。",
              " [!] The sampling does not resolve the channel (|S21| at Nyquist "
              "is %1). Aliasing makes the opening unreliable -- lower the bit "
              "rate or lengthen the line.");

    // 結果表
    I18n::reg("tln_res", "計算結果", "Results");
    I18n::reg("tln_c_item", "項目", "Quantity");
    I18n::reg("tln_c_value", "値", "Value");
    I18n::reg("tln_c_basis", "根拠", "Basis");
    I18n::reg("tln_r_z0", "特性インピーダンス Z₀", "Characteristic impedance Z₀");
    I18n::reg("tln_r_z0c", "複素 Z₀ (損失込み)", "Complex Z₀ (with loss)");
    I18n::reg("tln_r_z0f", "Z₀ (%1 GHz)", "Z₀ (%1 GHz)");
    I18n::reg("tln_r_s11", "S11 (振幅 / 位相)", "S11 (magnitude / phase)");
    I18n::reg("tln_r_s21", "S21 (振幅 / 位相)", "S21 (magnitude / phase)");
    I18n::reg("tln_r_il", "挿入損失 IL", "Insertion loss IL");
    I18n::reg("tln_r_rl", "リターンロス RL", "Return loss RL");
    I18n::reg("tln_r_delay", "群遅延 (線路長ぶん)", "Group delay (over the length)");
    I18n::reg("tln_r_elec", "電気長", "Electrical length");
    I18n::reg("tln_b_exact", "断面の厳密解 (等角写像 / 閉形式)",
              "Exact for this cross-section (conformal mapping / closed form)");
    I18n::reg("tln_b_hj", "Hammerstad & Jensen (1980) の近似式 (数値解に 1% 級)",
              "Hammerstad & Jensen (1980) fit (about 1% against numerical "
              "solutions)");
    I18n::reg("tln_b_line", "分布定数線路の式 (γ と Z₀ から)",
              "Distributed-line formulas (from gamma and Z0)");
    I18n::reg("tln_b_lossexact", "表皮抵抗からの厳密式 (同軸)",
              "Exact from the surface resistance (coaxial)");
    I18n::reg("tln_b_lossapx",
              "広線路近似 — 細い線路では過小評価します",
              "Wide-strip approximation — it underestimates narrow lines");
    I18n::reg("tln_invalid",
              "▸ 断面の寸法が不正です (内外半径・線間隔・幅が正で、"
              "外側が内側より大きいこと)。",
              "▸ The cross-section is not valid (radii, spacings and widths "
              "must be positive, and the outer dimension larger than the "
              "inner one).");
    I18n::reg("tln_note",
              "▸ この表の値はすべて準 TEM の閉形式による計算結果です。導体厚 t の補正・"
              "高次モード・分散 (マイクロストリップの ε_eff(f)) は扱いません。"
              "任意断面は OpenFEM / OpenPEEC の領分です。",
              "▸ Every number in this table is a quasi-TEM closed-form result. Conductor "
              "thickness, higher-order modes and dispersion (the microstrip "
              "eps_eff(f)) are not covered. Arbitrary cross-sections belong to "
              "OpenFEM / OpenPEEC.");
    return true;
}();

QDoubleSpinBox *spin(QWidget *p, double lo, double hi, double val, int dec,
                     double step = 0.1)
{
    auto *s = new QDoubleSpinBox(p);
    s->setRange(lo, hi);
    s->setDecimals(dec);
    s->setSingleStep(step);
    s->setValue(val);
    s->setMaximumWidth(120);
    return s;
}

const char *const kGammaKeys[] = { "tln_g_beta", "tln_g_vp", "tln_g_vg",
                                   "tln_g_alpha", "tln_g_eeff" };
const char *const kSKeys[] = { "tln_s_mag", "tln_s_il", "tln_s_rl",
                               "tln_s_delay", "tln_s_touchstone" };
const char kAccEm[] = "#0078D4";     // Theme.cpp の既定 accent (--acc-em)

// 不連続部のチェック (アイダイアグラムとクロストークは別の節)
const char *const kDiscKeys[] = { "tln_d_bend", "tln_d_step", "tln_d_gap", "tln_d_tee",
                                  "tln_d_cross" };

// 書き出しと図の周波数: 指定周波数の 1 桁下から 1 桁上まで (対数等間隔)
double sweepFreq(double f0, int i, int n)
{
    return f0 * std::pow(10.0, -1.0 + 2.0 * i / (n - 1));
}

tline::Line lineOf(const TransmissionLineOpts &t)
{
    tline::Line L;
    L.kind = static_cast<tline::Kind>(qBound(0, t.kind, 4));
    L.w_mm = t.w_mm; L.h_mm = t.h_mm; L.a_mm = t.a_mm; L.b_mm = t.b_mm;
    L.d_mm = t.d_mm; L.dia_mm = t.dia_mm; L.slot_mm = t.slot_mm;
    L.epsr = t.epsr; L.tanD = t.tanD; L.sigma_Sm = t.sigma_Sm;
    L.length_mm = t.length_mm;
    return L;
}

QTableWidgetItem *cell(const QString &t)
{
    auto *it = new QTableWidgetItem(t);
    it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    return it;
}
} // namespace

TransmissionLineTab::TransmissionLineTab(Project *project, QWidget *parent)
    : QScrollArea(parent), m_p(project)
{
    auto *body = new QWidget(this);
    auto *v = new QVBoxLayout(body);
    v->setContentsMargins(8, 8, 8, 8);
    v->setSpacing(8);

    // ── 説明 ───────────────────────────────────────────────────────────────
    auto *sTop = new SectionBox(I18n::tr("tln_title"), body);
    auto *hint = new QLabel(I18n::tr("tln_hint"), sTop);
    hint->setWordWrap(true);
    sTop->vbox()->addWidget(hint);
    v->addWidget(sTop);

    // ── 断面と材料 ─────────────────────────────────────────────────────────
    auto *sG = new SectionBox(I18n::tr("tln_geom"), body);
    m_kind = new QComboBox(sG);
    m_kind->addItem(I18n::tr("tln_k_ms"));
    m_kind->addItem(I18n::tr("tln_k_sl"));
    m_kind->addItem(I18n::tr("tln_k_coax"));
    m_kind->addItem(I18n::tr("tln_k_2w"));
    m_kind->addItem(I18n::tr("tln_k_cpw"));
    sG->form()->addRow(I18n::tr("tln_kind"), m_kind);

    // 種別ごとに独立した入力欄を持つ (共有ウィジェットの付け替えはしない)。
    // ストリップラインとマイクロストリップは同じモデル欄 (w_mm / h_mm) を
    // 使うので、refresh() で両方へ同じ値を書き、apply() は現在のページから読む。
    m_geom = new QStackedWidget(sG);
    m_w    = spin(m_geom, 0.001, 1000.0, 3.0, 3);    // マイクロストリップ W
    m_h    = spin(m_geom, 0.001, 1000.0, 1.6, 3);    // 同 h
    m_slW  = spin(m_geom, 0.001, 1000.0, 3.0, 3);    // ストリップライン W
    m_slB  = spin(m_geom, 0.001, 1000.0, 1.6, 3);    // 同 b (地板間隔)
    m_a    = spin(m_geom, 0.001, 1000.0, 0.5, 3);
    m_b    = spin(m_geom, 0.001, 1000.0, 1.68, 3);
    m_d    = spin(m_geom, 0.001, 1000.0, 3.0, 3);
    m_dia  = spin(m_geom, 0.001, 1000.0, 1.0, 3);
    m_cpwS = spin(m_geom, 0.001, 1000.0, 3.0, 3);    // CPW 中心導体幅 S
    m_slot = spin(m_geom, 0.001, 1000.0, 0.3, 3);
    struct Page { const char *l1; QDoubleSpinBox *w1; const char *l2;
                  QDoubleSpinBox *w2; };
    const Page kPages[5] = {
        { "tln_w",     m_w,    "tln_h",    m_h   },
        { "tln_w",     m_slW,  "tln_b_sl", m_slB },
        { "tln_a",     m_a,    "tln_b",    m_b   },
        { "tln_d",     m_d,    "tln_dia",  m_dia },
        { "tln_s_cpw", m_cpwS, "tln_slot", m_slot },
    };
    for (const Page &pg : kPages) {
        auto *w = new QWidget(m_geom);
        auto *f = new QFormLayout(w);
        f->setContentsMargins(0, 0, 0, 0);
        f->addRow(I18n::tr(pg.l1), pg.w1);
        f->addRow(I18n::tr(pg.l2), pg.w2);
        m_geom->addWidget(w);
    }
    sG->form()->addRow(m_geom);

    m_epsr   = spin(sG, 1.0, 100.0, 4.4, 3, 0.1);
    m_tanD   = spin(sG, 0.0, 1.0, 0.02, 5, 0.001);
    m_sigma  = spin(sG, 0.0, 100.0, 58.0, 2, 1.0);   // MS/m
    m_length = spin(sG, 0.0, 100000.0, 50.0, 2, 1.0);
    m_freq   = spin(sG, 1.0e-6, 1000.0, 1.0, 4, 0.1);
    m_z0Ref  = spin(sG, 0.1, 10000.0, 50.0, 2, 1.0);
    sG->form()->addRow(I18n::tr("tln_epsr"), m_epsr);
    sG->form()->addRow(I18n::tr("tln_tand"), m_tanD);
    sG->form()->addRow(I18n::tr("tln_sigma"), m_sigma);
    sG->form()->addRow(I18n::tr("tln_length"), m_length);
    sG->form()->addRow(I18n::tr("tln_freq"), m_freq);
    sG->form()->addRow(I18n::tr("tln_z0ref"), m_z0Ref);
    v->addWidget(sG);

    // ── 特性インピーダンス Z₀ ──────────────────────────────────────────────
    auto *sZ = new SectionBox(I18n::tr("tln_z0"), body);
    m_z0Method = new QComboBox(sZ);
    m_z0Method->addItem(I18n::tr("tln_z0_vi"));
    m_z0Method->addItem(I18n::tr("tln_z0_power"));
    m_z0Method->addItem(I18n::tr("tln_z0_static"));
    // 準 TEM ではこの 3 定義は一致する — 選べるように見せない (絶対規則 5)
    m_z0Method->setEnabled(false);
    sZ->form()->addRow(I18n::tr("tln_z0_method"), m_z0Method);
    m_z0FreqDep = new QCheckBox(I18n::tr("tln_z0_freqdep"), sZ);
    sZ->form()->addRow(m_z0FreqDep);
    m_z0ReIm = new QCheckBox(I18n::tr("tln_z0_reim"), sZ);
    sZ->form()->addRow(m_z0ReIm);
    sZ->vbox()->addWidget(tabhelp::unwiredNote(sZ, I18n::tr("tln_uw_method")));
    v->addWidget(sZ);

    // ── 伝搬定数 γ ─────────────────────────────────────────────────────────
    auto *sGa = new SectionBox(I18n::tr("tln_gamma"), body);
    for (const char *k : kGammaKeys) {
        auto *ck = new QCheckBox(I18n::tr(k), sGa);
        sGa->vbox()->addWidget(ck);
        m_gamma.push_back(ck);
    }
    v->addWidget(sGa);

    // ── S パラメータ ───────────────────────────────────────────────────────
    auto *sS = new SectionBox(I18n::tr("tln_spara"), body);
    m_ports = new QSpinBox(sS);
    m_ports->setRange(1, 32);
    m_ports->setMaximumWidth(80);
    sS->form()->addRow(I18n::tr("tln_ports"), m_ports);
    for (const char *k : kSKeys) {
        auto *ck = new QCheckBox(I18n::tr(k), sS);
        sS->form()->addRow(ck);
        m_spara.push_back(ck);
    }
    m_s2pBtn = new QPushButton(I18n::tr("tln_s2p_btn"), sS);
    connect(m_s2pBtn, &QPushButton::clicked,
            this, &TransmissionLineTab::exportTouchstone);
    auto *bRow = new QHBoxLayout();
    bRow->addWidget(m_s2pBtn);
    bRow->addStretch(1);
    sS->vbox()->addLayout(bRow);
    sS->vbox()->addWidget(tabhelp::unwiredNote(sS, I18n::tr("tln_uw_ports")));
    v->addWidget(sS);

    // ── 不連続部 (core/Discontinuity — マイクロストリップのみ) ─────────────
    auto *sD = new SectionBox(I18n::tr("tln_disc"), body);
    for (const char *k : kDiscKeys) {
        auto *ck = new QCheckBox(I18n::tr(k), sD);
        sD->vbox()->addWidget(ck);
        m_disc.push_back(ck);
    }
    auto *dForm = new QFormLayout();
    m_discMiter = new QComboBox(sD);
    m_discMiter->addItem(I18n::tr("tln_dc_sharp"));
    m_discMiter->addItem(I18n::tr("tln_dc_mitered"));
    m_discMiter->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_discMiter->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    dForm->addRow(I18n::tr("tln_dc_miter"), m_discMiter);
    m_discW2 = spin(sD, 0.001, 1000.0, 1.0, 3);
    dForm->addRow(I18n::tr("tln_dc_w2"), m_discW2);
    m_discGapS = spin(sD, 0.001, 100.0, 0.2, 3);
    dForm->addRow(I18n::tr("tln_dc_gs"), m_discGapS);
    m_discGapW2 = spin(sD, 0.0, 1000.0, 0.0, 3);
    m_discGapW2->setSpecialValueText(I18n::tr("tln_dc_gw2same"));
    dForm->addRow(I18n::tr("tln_dc_gw2"), m_discGapW2);
    m_discTeeW3 = spin(sD, 0.001, 1000.0, 1.0, 3);
    dForm->addRow(I18n::tr("tln_dc_tw3"), m_discTeeW3);
    m_discTeeWb = spin(sD, 0.0, 1000.0, 0.0, 3);
    m_discTeeWb->setSpecialValueText(I18n::tr("tln_dc_gw2same"));
    dForm->addRow(I18n::tr("tln_dc_twb"), m_discTeeWb);
    m_discCrossW2 = spin(sD, 0.001, 1000.0, 1.0, 3);
    dForm->addRow(I18n::tr("tln_dc_xw2"), m_discCrossW2);
    sD->vbox()->addLayout(dForm);
    m_discTable = new QTableWidget(0, 3, sD);
    m_discTable->setHorizontalHeaderLabels({ I18n::tr("tln_c_item"), I18n::tr("tln_c_value"),
                                             I18n::tr("tln_c_basis") });
    m_discTable->verticalHeader()->setVisible(false);
    m_discTable->verticalHeader()->setDefaultSectionSize(24);
    m_discTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_discTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_discTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_discTable->setMinimumHeight(260);
    sD->vbox()->addWidget(m_discTable);
    m_discPlot = new MiniPlot(sD);
    m_discPlot->setMinimumHeight(190);
    m_discPlot->setXTickPow10(true);
    m_discPlot->setLabels(I18n::tr("tln_xt_f"), I18n::tr("tln_dc_y"));
    sD->vbox()->addWidget(m_discPlot);
    m_discNote = new QLabel(sD);
    m_discNote->setWordWrap(true);
    sD->vbox()->addWidget(m_discNote);
    sD->vbox()->addWidget(tabhelp::unwiredNote(sD, I18n::tr("tln_uw_disc"),
                                               I18n::tr("tln_uw_disc_ok")));
    v->addWidget(sD);
    for (QCheckBox *c : m_disc)
        connect(c, &QCheckBox::toggled, this, [this](bool) { onEdited(); });
    connect(m_discMiter, &QComboBox::currentIndexChanged, this, [this](int) { onEdited(); });
    connect(m_discW2, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });
    connect(m_discGapS, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });
    connect(m_discGapW2, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });
    connect(m_discTeeW3, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });
    connect(m_discTeeWb, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });
    connect(m_discCrossW2, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });

    // ── クロストーク ───────────────────────────────────────────────────────
    auto *sX = new SectionBox(I18n::tr("tln_d_xtalk"), body);
    m_xtShow = new QCheckBox(I18n::tr("tln_xt_show"), sX);
    sX->vbox()->addWidget(m_xtShow);
    m_xtGap = spin(sX, 0.001, 1000.0, 3.0, 3);
    sX->form()->addRow(I18n::tr("tln_xt_gap"), m_xtGap);
    auto *xHint = new QLabel(I18n::tr("tln_xt_hint"), sX);
    xHint->setWordWrap(true);
    sX->vbox()->addWidget(xHint);
    m_xtTable = new QTableWidget(0, 3, sX);
    m_xtTable->setHorizontalHeaderLabels({ I18n::tr("tln_c_item"), I18n::tr("tln_c_value"),
                                           I18n::tr("tln_c_basis") });
    m_xtTable->verticalHeader()->setVisible(false);
    m_xtTable->verticalHeader()->setDefaultSectionSize(24);
    m_xtTable->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_xtTable->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_xtTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_xtTable->setMinimumHeight(205);
    sX->vbox()->addWidget(m_xtTable);
    m_xtPlot = new MiniPlot(sX);
    m_xtPlot->setMinimumHeight(190);
    m_xtPlot->setXTickPow10(true);
    m_xtPlot->setLabels(I18n::tr("tln_xt_f"), I18n::tr("tln_xt_y"));
    sX->vbox()->addWidget(m_xtPlot);
    m_xtNote = new QLabel(sX);
    m_xtNote->setWordWrap(true);
    sX->vbox()->addWidget(m_xtNote);
    m_s4pBtn = new QPushButton(I18n::tr("tln_s4p_btn"), sX);
    connect(m_s4pBtn, &QPushButton::clicked, this, [this] {
        const QString path = QFileDialog::getSaveFileName(
            this, I18n::tr("tln_s4p_btn"), QStringLiteral("coupled.s4p"),
            I18n::tr("tln_s4p_filter"));
        if (path.isEmpty()) return;
        QString err;
        const int n = writeCoupledTouchstone(path, &err);
        const double f0 = m_p->tline().freq_GHz;
        if (n > 0)
            QMessageBox::information(this, I18n::tr("tln_s4p_btn"),
                I18n::tr("tln_s2p_ok").arg(path, QString::number(n),
                                           QString::number(0.1 * f0, 'g', 4),
                                           QString::number(10.0 * f0, 'g', 4)));
        else
            QMessageBox::warning(this, I18n::tr("tln_s4p_btn"),
                                 I18n::tr("tln_s2p_ng").arg(err));
    });
    auto *xRow = new QHBoxLayout();
    xRow->addWidget(m_s4pBtn);
    xRow->addStretch(1);
    sX->vbox()->addLayout(xRow);
    v->addWidget(sX);
    connect(m_xtShow, &QCheckBox::toggled, this, [this](bool) { onEdited(); });
    connect(m_xtGap, &QDoubleSpinBox::valueChanged, this, [this](double) { onEdited(); });

    // ── アイダイアグラム (実装済み — 上の 2 項目とは別扱い) ───────────────
    auto *sE = new SectionBox(I18n::tr("tln_d_eye"), body);
    m_eyeShow = new QCheckBox(I18n::tr("tln_eye_show"), sE);
    sE->vbox()->addWidget(m_eyeShow);
    auto *eForm = new QFormLayout();
    m_eyeRate = new QDoubleSpinBox(sE);
    m_eyeRate->setRange(0.001, 400.0);
    m_eyeRate->setDecimals(3);
    m_eyeRate->setSuffix(" Gbps");
    m_eyePrbs = new QSpinBox(sE);
    m_eyePrbs->setRange(3, 11);
    m_eyeRise = new QDoubleSpinBox(sE);
    m_eyeRise->setRange(0.0, 1000.0);
    m_eyeRise->setDecimals(1);
    m_eyeRise->setSuffix(" ps");
    eForm->addRow(I18n::tr("tln_eye_rate"), m_eyeRate);
    eForm->addRow(I18n::tr("tln_eye_prbs"), m_eyePrbs);
    eForm->addRow(I18n::tr("tln_eye_rise"), m_eyeRise);
    sE->vbox()->addLayout(eForm);
    m_eyePlot = new MiniPlot(sE);
    m_eyePlot->setMinimumHeight(190);
    m_eyePlot->setLabels(I18n::tr("tln_eye_x"), I18n::tr("tln_eye_y"));
    sE->vbox()->addWidget(m_eyePlot);
    m_eyeNote = new QLabel(sE);
    m_eyeNote->setWordWrap(true);
    sE->vbox()->addWidget(m_eyeNote);
    v->addWidget(sE);
    connect(m_eyeShow, &QCheckBox::toggled, this, &TransmissionLineTab::apply);
    connect(m_eyeRate, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TransmissionLineTab::apply);
    connect(m_eyePrbs, QOverload<int>::of(&QSpinBox::valueChanged),
            this, &TransmissionLineTab::apply);
    connect(m_eyeRise, QOverload<double>::of(&QDoubleSpinBox::valueChanged),
            this, &TransmissionLineTab::apply);

    // ── 結果 ───────────────────────────────────────────────────────────────
    auto *sR = new SectionBox(I18n::tr("tln_res"), body);
    m_table = new QTableWidget(0, 3, sR);
    m_table->setHorizontalHeaderLabels({ I18n::tr("tln_c_item"),
                                         I18n::tr("tln_c_value"),
                                         I18n::tr("tln_c_basis") });
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(24);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setMinimumHeight(300);
    sR->vbox()->addWidget(m_table);
    m_note = new QLabel(sR);
    m_note->setWordWrap(true);
    sR->vbox()->addWidget(m_note);
    auto *foot = new QLabel(I18n::tr("tln_note"), sR);
    foot->setWordWrap(true);
    foot->setStyleSheet(QStringLiteral("color:#888888;"));
    sR->vbox()->addWidget(foot);
    v->addWidget(sR);

    v->addStretch(1);
    setWidget(body);
    setWidgetResizable(true);
    setFrameShape(QFrame::NoFrame);

    // ── 配線 ───────────────────────────────────────────────────────────────
    for (QDoubleSpinBox *s : { m_w, m_h, m_slW, m_slB, m_a, m_b, m_d, m_dia,
                               m_cpwS, m_slot, m_epsr, m_tanD, m_sigma,
                               m_length, m_freq, m_z0Ref })
        connect(s, &QDoubleSpinBox::valueChanged, this,
                [this](double) { onEdited(); });
    connect(m_kind, &QComboBox::currentIndexChanged, this,
            [this](int) { onEdited(); });
    connect(m_ports, &QSpinBox::valueChanged, this, [this](int) { onEdited(); });
    for (QCheckBox *c : m_gamma)
        connect(c, &QCheckBox::toggled, this, [this](bool) { onEdited(); });
    for (QCheckBox *c : m_spara)
        connect(c, &QCheckBox::toggled, this, [this](bool) { onEdited(); });
    for (QCheckBox *c : { m_z0FreqDep, m_z0ReIm })
        connect(c, &QCheckBox::toggled, this, [this](bool) { onEdited(); });
    connect(project, &Project::loaded, this, &TransmissionLineTab::refresh);

    refresh();
}

void TransmissionLineTab::apply()
{
    if (m_updating) return;
    TransmissionLineOpts &t = m_p->tline();
    t.kind = qBound(0, m_kind->currentIndex(), 4);
    // 幅と厚みはページごとに別の入力欄なので、現在の種別のものを読む
    switch (t.kind) {
    case 1: t.w_mm = m_slW->value();  t.h_mm = m_slB->value(); break;
    case 4: t.w_mm = m_cpwS->value(); break;
    default: t.w_mm = m_w->value();   t.h_mm = m_h->value();   break;
    }
    t.a_mm = m_a->value();
    t.b_mm = m_b->value();
    t.d_mm = m_d->value();
    t.dia_mm = m_dia->value();
    t.slot_mm = m_slot->value();
    t.epsr = m_epsr->value();
    t.tanD = m_tanD->value();
    t.sigma_Sm = m_sigma->value() * 1.0e6;      // MS/m → S/m
    t.length_mm = m_length->value();
    t.freq_GHz = m_freq->value();
    t.z0Ref_ohm = m_z0Ref->value();
    t.ports = m_ports->value();
    t.showBeta   = m_gamma[0]->isChecked();
    t.showVp     = m_gamma[1]->isChecked();
    t.showVg     = m_gamma[2]->isChecked();
    t.showAlpha  = m_gamma[3]->isChecked();
    t.showEpsEff = m_gamma[4]->isChecked();
    t.showSmag       = m_spara[0]->isChecked();
    t.showIL         = m_spara[1]->isChecked();
    t.showRL         = m_spara[2]->isChecked();
    t.showDelay      = m_spara[3]->isChecked();
    t.showTouchstone = m_spara[4]->isChecked();
    t.z0FreqDep = m_z0FreqDep->isChecked();
    t.z0ReIm = m_z0ReIm->isChecked();
    t.eyeShow = m_eyeShow->isChecked();
    t.eyeBitRate_Gbps = m_eyeRate->value();
    t.eyePrbsOrder = m_eyePrbs->value();
    t.eyeRise_ps = m_eyeRise->value();
    t.xtalkShow = m_xtShow->isChecked();
    t.xtalkGap_mm = m_xtGap->value();
    t.discBend = m_disc[0]->isChecked();
    t.discStep = m_disc[1]->isChecked();
    t.discBendMiter = m_discMiter->currentIndex() == 1;
    t.discStepW2_mm = m_discW2->value();
    t.discGap = m_disc[2]->isChecked();
    t.discTee = m_disc[3]->isChecked();
    t.discTeeW3_mm = m_discTeeW3->value();
    t.discTeeWb_mm = m_discTeeWb->value();
    t.discCross = m_disc[4]->isChecked();
    t.discCrossW2_mm = m_discCrossW2->value();
    t.discGapS_mm = m_discGapS->value();
    t.discGapW2_mm = m_discGapW2->value();
    m_p->touch();
}

void TransmissionLineTab::refresh()
{
    m_updating = true;
    const TransmissionLineOpts &t = m_p->tline();
    m_kind->setCurrentIndex(qBound(0, t.kind, 4));
    m_w->setValue(t.w_mm);
    m_h->setValue(t.h_mm);
    m_slW->setValue(t.w_mm);
    m_slB->setValue(t.h_mm);
    m_cpwS->setValue(t.w_mm);
    m_a->setValue(t.a_mm);
    m_b->setValue(t.b_mm);
    m_d->setValue(t.d_mm);
    m_dia->setValue(t.dia_mm);
    m_slot->setValue(t.slot_mm);
    m_epsr->setValue(t.epsr);
    m_tanD->setValue(t.tanD);
    m_sigma->setValue(t.sigma_Sm / 1.0e6);
    m_length->setValue(t.length_mm);
    m_freq->setValue(t.freq_GHz);
    m_z0Ref->setValue(t.z0Ref_ohm);
    m_ports->setValue(t.ports);
    m_eyeShow->setChecked(t.eyeShow);
    m_eyeRate->setValue(t.eyeBitRate_Gbps);
    m_eyePrbs->setValue(qBound(3, t.eyePrbsOrder, 11));
    m_eyeRise->setValue(t.eyeRise_ps);
    m_xtShow->setChecked(t.xtalkShow);
    m_xtGap->setValue(t.xtalkGap_mm);
    m_disc[0]->setChecked(t.discBend);
    m_disc[1]->setChecked(t.discStep);
    m_discMiter->setCurrentIndex(t.discBendMiter ? 1 : 0);
    m_discW2->setValue(t.discStepW2_mm);
    m_disc[2]->setChecked(t.discGap);
    m_disc[3]->setChecked(t.discTee);
    m_discTeeW3->setValue(t.discTeeW3_mm);
    m_discTeeWb->setValue(qMax(0.0, t.discTeeWb_mm));
    m_disc[4]->setChecked(t.discCross);
    m_discCrossW2->setValue(t.discCrossW2_mm);
    m_discGapS->setValue(t.discGapS_mm);
    m_discGapW2->setValue(qMax(0.0, t.discGapW2_mm));
    m_gamma[0]->setChecked(t.showBeta);
    m_gamma[1]->setChecked(t.showVp);
    m_gamma[2]->setChecked(t.showVg);
    m_gamma[3]->setChecked(t.showAlpha);
    m_gamma[4]->setChecked(t.showEpsEff);
    m_spara[0]->setChecked(t.showSmag);
    m_spara[1]->setChecked(t.showIL);
    m_spara[2]->setChecked(t.showRL);
    m_spara[3]->setChecked(t.showDelay);
    m_spara[4]->setChecked(t.showTouchstone);
    m_z0FreqDep->setChecked(t.z0FreqDep);
    m_z0ReIm->setChecked(t.z0ReIm);
    m_updating = false;
    recompute();
}

void TransmissionLineTab::onEdited()
{
    if (m_updating) return;
    apply();
    recompute();
}

void TransmissionLineTab::recompute()
{
    const TransmissionLineOpts &t = m_p->tline();
    m_geom->setCurrentIndex(qBound(0, t.kind, 4));

    const tline::Line L = lineOf(t);
    const double f = t.freq_GHz * 1.0e9;
    const tline::Result r = tline::analyze(L, f);

    updateCrosstalk();
    updateDiscontinuity();
    m_s2pBtn->setEnabled(r.valid && t.showTouchstone);
    m_table->clearContents();
    if (!r.valid) {
        m_table->setRowCount(0);
        m_note->setText(I18n::tr("tln_invalid"));
        return;
    }
    m_note->clear();

    const bool exact = (t.kind != 0);
    const QString basisZ = I18n::tr(exact ? "tln_b_exact" : "tln_b_hj");

    struct Row { QString item, value, basis; };
    QVector<Row> rows;
    auto num = [](double v, int d) { return QString::number(v, 'f', d); };

    rows.push_back({ I18n::tr("tln_r_z0"),
                     num(r.z0_ohm, 2) + QStringLiteral(" Ω"), basisZ });
    if (t.showEpsEff)
        rows.push_back({ I18n::tr("tln_g_eeff"), num(r.epsEff, 4), basisZ });
    if (t.z0ReIm)
        rows.push_back({ I18n::tr("tln_r_z0c"),
                         num(r.z0Complex.real(), 3) + QStringLiteral(" ")
                             + (r.z0Complex.imag() < 0 ? QStringLiteral("−")
                                                       : QStringLiteral("+"))
                             + QStringLiteral(" j")
                             + num(std::fabs(r.z0Complex.imag()), 3)
                             + QStringLiteral(" Ω"),
                         I18n::tr("tln_b_line") });
    if (t.z0FreqDep) {
        for (double mul : { 0.1, 10.0 }) {
            const tline::Result q = tline::analyze(L, f * mul);
            if (!q.valid) continue;
            rows.push_back({ I18n::tr("tln_r_z0f").arg(num(t.freq_GHz * mul, 4)),
                             num(q.z0Complex.real(), 3) + QStringLiteral(" Ω"),
                             I18n::tr("tln_b_line") });
        }
    }
    if (t.showBeta)
        rows.push_back({ I18n::tr("tln_g_beta"),
                         num(r.beta_radm, 3) + QStringLiteral(" rad/m"), basisZ });
    if (t.showVp)
        rows.push_back({ I18n::tr("tln_g_vp"),
                         num(r.vp_mps / 1.0e6, 3) + QStringLiteral(" ×10⁶ m/s"),
                         basisZ });
    if (t.showVg)
        // 分散を扱っていないので群速度は位相速度に等しい (その旨を根拠に書く)
        rows.push_back({ I18n::tr("tln_g_vg"),
                         num(r.vp_mps / 1.0e6, 3) + QStringLiteral(" ×10⁶ m/s"),
                         I18n::tr("tln_b_line") });
    if (t.showAlpha)
        rows.push_back({ I18n::tr("tln_g_alpha"),
                         num(r.alpha_dBm, 4) + QStringLiteral(" dB/m"),
                         I18n::tr(r.alphaCApprox ? "tln_b_lossapx"
                                                 : "tln_b_lossexact") });

    const tline::SParam s = tline::sParameters(r, t.length_mm, t.z0Ref_ohm);
    if (s.valid) {
        const double m11 = std::abs(s.s11), m21 = std::abs(s.s21);
        if (t.showSmag) {
            rows.push_back({ I18n::tr("tln_r_s11"),
                             num(m11, 5) + QStringLiteral(" / ")
                                 + num(std::arg(s.s11) * 180.0 / 3.14159265358979,
                                       2) + QStringLiteral("°"),
                             I18n::tr("tln_b_line") });
            rows.push_back({ I18n::tr("tln_r_s21"),
                             num(m21, 5) + QStringLiteral(" / ")
                                 + num(std::arg(s.s21) * 180.0 / 3.14159265358979,
                                       2) + QStringLiteral("°"),
                             I18n::tr("tln_b_line") });
        }
        if (t.showIL)
            rows.push_back({ I18n::tr("tln_r_il"),
                             (m21 > 0.0 ? num(-20.0 * std::log10(m21), 4)
                                        : QStringLiteral("∞"))
                                 + QStringLiteral(" dB"),
                             I18n::tr("tln_b_line") });
        if (t.showRL)
            rows.push_back({ I18n::tr("tln_r_rl"),
                             (m11 > 0.0 ? num(-20.0 * std::log10(m11), 2)
                                        : QStringLiteral("∞"))
                                 + QStringLiteral(" dB"),
                             I18n::tr("tln_b_line") });
    }
    if (t.showDelay) {
        rows.push_back({ I18n::tr("tln_r_delay"),
                         num(r.delay_s * 1.0e12, 2) + QStringLiteral(" ps"),
                         I18n::tr("tln_b_line") });
        rows.push_back({ I18n::tr("tln_r_elec"),
                         num(r.beta_radm * t.length_mm * 1.0e-3 * 180.0
                                 / 3.14159265358979, 2) + QStringLiteral("°"),
                         I18n::tr("tln_b_line") });
    }

    m_table->setRowCount(rows.size());
    for (int i = 0; i < rows.size(); ++i) {
        m_table->setItem(i, 0, cell(rows[i].item));
        m_table->setItem(i, 1, cell(rows[i].value));
        m_table->setItem(i, 2, cell(rows[i].basis));
    }

    updateEye();
}

// クロストーク — 断面は 1 回だけ解き、周波数の掃引は 2 つのモードの重ね合わせで行う
void TransmissionLineTab::updateCrosstalk()
{
    const TransmissionLineOpts &t = m_p->tline();
    const bool kindOk = t.kind == 0 || t.kind == 1;
    m_xtShow->setEnabled(kindOk);
    m_xtGap->setEnabled(kindOk && t.xtalkShow);
    const tline::Line L = lineOf(t);
    tline::CoupledStatic st;
    if (t.xtalkShow && kindOk) st = tline::coupledStatic(L, t.xtalkGap_mm);
    m_xtTable->setVisible(st.valid);
    m_xtPlot->setVisible(st.valid);
    m_s4pBtn->setVisible(st.valid);
    m_xtTable->setRowCount(0);
    m_xtPlot->setSeries({});
    m_xtNote->setVisible(!kindOk || t.xtalkShow);
    m_xtNote->setText(I18n::tr(!kindOk ? "tln_xt_kind" : st.valid ? "tln_xt_note" : "tln_xt_bad"));
    if (!st.valid) return;

    const QString basis = I18n::tr(t.kind == 1 ? "tln_b_exact" : "tln_xt_num");
    const QString modes = I18n::tr("tln_xt_modes");
    auto db = [](const std::complex<double> &z) {
        const double m = std::abs(z);
        return m > 1e-10 ? QString::number(20.0 * std::log10(m), 'f', 2) + QStringLiteral(" dB")
                         : QStringLiteral("< −200 dB");
    };
    auto num = [](double v, int d) { return QString::number(v, 'f', d); };
    const double f0 = t.freq_GHz * 1.0e9;
    const tline::CoupledSParam s = tline::coupledSParameters(L, st, f0, t.z0Ref_ohm);
    const double dt = t.length_mm * 1.0e-3 / 299792458.0
                      * (std::sqrt(st.epsEven) - std::sqrt(st.epsOdd));
    const QString rows[][3] = {
        { I18n::tr("tln_xt_ze"), num(st.zEven_ohm, 2) + QStringLiteral(" Ω"), basis },
        { I18n::tr("tln_xt_zo"), num(st.zOdd_ohm, 2) + QStringLiteral(" Ω"), basis },
        { I18n::tr("tln_xt_zd"), num(2.0 * st.zOdd_ohm, 2) + QStringLiteral(" Ω"), basis },
        { I18n::tr("tln_xt_ee"), num(st.epsEven, 4) + QStringLiteral(" / ") + num(st.epsOdd, 4),
          basis },
        { I18n::tr("tln_xt_dt"), num(dt * 1.0e12, 2) + QStringLiteral(" ps"), modes },
        { I18n::tr("tln_xt_next"), db(s.s31), modes },
        { I18n::tr("tln_xt_fext"), db(s.s41), modes },
    };
    for (const auto &row : rows) {
        const int k = m_xtTable->rowCount();
        m_xtTable->insertRow(k);
        for (int c = 0; c < 3; ++c) m_xtTable->setItem(k, c, cell(row[c]));
    }

    MiniSeries next, fext;
    next.color = QColor(kAccEm);
    next.label = QStringLiteral("NEXT");
    fext.color = QColor("#D83B01");
    fext.label = QStringLiteral("FEXT");
    double top = -200.0;
    for (int i = 0; i < 401; ++i) {
        const double fx = sweepFreq(f0, i, 401);
        const tline::CoupledSParam q = tline::coupledSParameters(L, st, fx, t.z0Ref_ohm);
        if (!q.valid) continue;
        const double x = std::log10(fx * 1.0e-9);
        // 節では −∞ になるので図の下限で止める
        const double a = 20.0 * std::log10(std::max(std::abs(q.s31), 1e-10));
        const double b = 20.0 * std::log10(std::max(std::abs(q.s41), 1e-10));
        next.pts << QPointF(x, a);
        fext.pts << QPointF(x, b);
        top = std::max({ top, a, b });
    }
    const double hi = 10.0 * std::ceil(top / 10.0) + 10.0, lo = hi - 80.0;
    for (MiniSeries *q : { &next, &fext })
        for (QPointF &pt : q->pts) pt.setY(std::max(pt.y(), lo));
    m_xtPlot->setYRange(lo, hi);
    m_xtPlot->setSeries({ next, fext });
}

// 不連続部 — ベンドはこの線路の Z₀ を両側の基準に、ステップは各側の線路の
// Z₀ を基準にした S (core/Discontinuity のヘッダ参照)
void TransmissionLineTab::updateDiscontinuity()
{
    const TransmissionLineOpts &t = m_p->tline();
    const bool kindOk = t.kind == 0;
    for (QCheckBox *c : m_disc) c->setEnabled(kindOk);
    m_discMiter->setEnabled(kindOk && t.discBend);
    m_discW2->setEnabled(kindOk && t.discStep);
    m_discGapS->setEnabled(kindOk && t.discGap);
    m_discGapW2->setEnabled(kindOk && t.discGap);
    m_discTeeW3->setEnabled(kindOk && t.discTee);
    m_discTeeWb->setEnabled(kindOk && t.discTee);
    m_discCrossW2->setEnabled(kindOk && t.discCross);
    m_discTable->setRowCount(0);
    m_discPlot->setSeries({});

    const bool any = t.discBend || t.discStep || t.discGap || t.discTee || t.discCross;
    const tline::Line L = lineOf(t);
    const double f0 = t.freq_GHz * 1.0e9;
    const tline::Result r1 = tline::analyze(L, f0);
    tline::Line L2 = L;
    L2.w_mm = t.discStepW2_mm;
    const tline::Result r2 = tline::analyze(L2, f0);
    tline::DiscEquiv bend, step;
    if (kindOk && r1.valid && t.discBend)
        bend = tline::bendEquiv(t.epsr, t.w_mm, t.h_mm, t.discBendMiter, f0);
    if (kindOk && r1.valid && r2.valid && t.discStep)
        step = tline::stepEquiv(t.epsr, t.w_mm, t.discStepW2_mm, t.h_mm,
                                r1.z0_ohm, r1.epsEff, r2.z0_ohm, r2.epsEff);
    // ギャップ: 先の幅 W2 が 0 なら同じ幅の対称ギャップ、正なら幅の違う 2 本の間
    const bool gapAsym = t.discGapW2_mm > 0.0;
    tline::Line Lg = L;
    if (gapAsym) Lg.w_mm = t.discGapW2_mm;
    const tline::Result rg = gapAsym ? tline::analyze(Lg, f0) : r1;
    tline::GapEquiv gap;
    if (kindOk && r1.valid && rg.valid && t.discGap)
        gap = gapAsym ? tline::gapEquivAsym(t.epsr, t.w_mm, t.discGapW2_mm, t.h_mm,
                                            t.discGapS_mm, r1.z0_ohm, r1.epsEff,
                                            rg.z0_ohm, rg.epsEff, f0)
                      : tline::gapEquiv(t.epsr, t.w_mm, t.h_mm, t.discGapS_mm,
                                        r1.z0_ohm, r1.epsEff, f0);
    auto gapS = [&](double fx) {
        return gapAsym ? tline::gapSParametersAsym(gap, fx, r1.z0_ohm, rg.z0_ohm)
                       : tline::gapSParameters(gap, fx, r1.z0_ohm);
    };
    // T 分岐: 主線路のポート 1 側はこの線路、ポート 2 側は幅 Wb (0 = 同じ幅)、分岐は
    // 幅 W3。各腕の Z_L・εe は周波数ごとに同じ tline::analyze で出す (表の Z₀ と食い違わない)
    struct TeeAt {
        tline::TeeEquiv e;
        double zRef[3] = { 0.0, 0.0, 0.0 };
    };
    const bool teeAsym = t.discTeeWb_mm > 0.0;
    const double teeWb = teeAsym ? t.discTeeWb_mm : t.w_mm;
    tline::Line L3 = L;
    L3.w_mm = t.discTeeW3_mm;
    tline::Line Lb = L;
    Lb.w_mm = teeWb;
    auto teeAt = [&](double fx) {
        TeeAt out;
        const tline::Result ra = tline::analyze(L, fx);
        const tline::Result rb = teeAsym ? tline::analyze(Lb, fx) : ra;
        const tline::Result r3 = tline::analyze(L3, fx);
        if (!ra.valid || !rb.valid || !r3.valid) return out;
        out.e = tline::teeEquiv(t.epsr, t.h_mm, t.w_mm, teeWb, t.discTeeW3_mm,
                                ra.z0_ohm, ra.epsEff, rb.z0_ohm, rb.epsEff,
                                r3.z0_ohm, r3.epsEff, fx);
        out.zRef[0] = ra.z0_ohm;
        out.zRef[1] = rb.z0_ohm;
        out.zRef[2] = r3.z0_ohm;
        return out;
    };
    TeeAt tee;
    if (kindOk && r1.valid && t.discTee) tee = teeAt(f0);
    // クロス: 式は εr = 9.9 の値なので、各幅の線路を εr = 9.9 と実際の εr で解いた
    // Z_L・εe から容量の補正を出す (出典どおり周波数ごと)
    struct CrossAt {
        tline::CrossEquiv e;
        double z1 = 0.0, z2 = 0.0;
    };
    tline::Line Lx = L;
    Lx.w_mm = t.discCrossW2_mm;
    auto crossAt = [&](double fx) {
        CrossAt out;
        tline::Line L9 = L, Lx9 = Lx;
        L9.epsr = Lx9.epsr = 9.9;
        const tline::Result a = tline::analyze(L, fx), b = tline::analyze(Lx, fx);
        const tline::Result a9 = tline::analyze(L9, fx), b9 = tline::analyze(Lx9, fx);
        if (!a.valid || !b.valid || !a9.valid || !b9.valid) return out;
        const double c1 = a9.z0_ohm / a.z0_ohm * std::sqrt(a.epsEff / a9.epsEff);
        const double c2 = b9.z0_ohm / b.z0_ohm * std::sqrt(b.epsEff / b9.epsEff);
        out.e = tline::crossEquiv(t.h_mm, t.w_mm, t.discCrossW2_mm, c1, c2);
        out.z1 = a.z0_ohm;
        out.z2 = b.z0_ohm;
        return out;
    };
    CrossAt cross;
    if (kindOk && r1.valid && t.discCross) cross = crossAt(f0);
    const bool stepBad = kindOk && t.discStep && r1.valid && r2.valid && !step.valid;
    const bool shown = bend.valid || step.valid || gap.valid || tee.e.valid || cross.e.valid;
    m_discTable->setVisible(shown);
    m_discPlot->setVisible(shown);
    m_discNote->setVisible(!kindOk ? any : (shown || stepBad));
    QString note = !kindOk ? I18n::tr("tln_dc_kind")
                 : stepBad ? I18n::tr("tln_dc_bad")
                           : I18n::tr("tln_dc_note");
    if (kindOk && gap.valid) note += QLatin1Char('\n') + I18n::tr("tln_dc_gnote");
    if (kindOk && tee.e.valid) note += QLatin1Char('\n') + I18n::tr("tln_dc_tnote");
    if (kindOk && cross.e.valid) note += QLatin1Char('\n') + I18n::tr("tln_dc_xnote");
    m_discNote->setText(note);
    if (!shown) return;

    auto db = [](double m) {
        return m > 1e-10 ? QString::number(20.0 * std::log10(m), 'f', 2) + QStringLiteral(" dB")
                         : QStringLiteral("< −200 dB");
    };
    auto num = [](double v, int d) { return QString::number(v, 'f', d); };
    auto basis = [](const tline::DiscEquiv &e, const char *src, const char *range) {
        return e.inRange ? I18n::tr(src) : I18n::tr("tln_dc_out").arg(I18n::tr(range));
    };
    auto basis2 = [](bool inRange, const char *src, const char *range) {
        return inRange ? I18n::tr(src) : I18n::tr("tln_dc_out").arg(I18n::tr(range));
    };
    auto add = [this](const QString &a, const QString &b, const QString &c) {
        const int k = m_discTable->rowCount();
        m_discTable->insertRow(k);
        m_discTable->setItem(k, 0, cell(a));
        m_discTable->setItem(k, 1, cell(b));
        m_discTable->setItem(k, 2, cell(c));
    };
    const QString circ = I18n::tr("tln_dc_circ");
    if (bend.valid) {
        const QString b = basis(bend, "tln_dc_kjk", "tln_dc_rb");
        const tline::DiscSParam s = tline::discSParameters(bend, f0, r1.z0_ohm, r1.z0_ohm);
        add(I18n::tr("tln_dc_bc"), num(bend.c_pF * 1.0e3, 2) + QStringLiteral(" fF"), b);
        add(I18n::tr("tln_dc_bl"), num(bend.l1_nH * 1.0e3, 2) + QStringLiteral(" pH"), b);
        add(I18n::tr("tln_dc_bs11"), db(std::abs(s.s11)), circ);
        add(I18n::tr("tln_dc_bs21"), num(-20.0 * std::log10(std::abs(s.s21)), 4)
                                         + QStringLiteral(" dB"), circ);
    }
    if (step.valid) {
        const QString b = basis(step, "tln_dc_gup", "tln_dc_rs");
        const tline::DiscSParam s = tline::discSParameters(step, f0, r1.z0_ohm, r2.z0_ohm);
        const double gam = std::fabs(r2.z0_ohm - r1.z0_ohm) / (r2.z0_ohm + r1.z0_ohm);
        add(I18n::tr("tln_dc_z2"), num(r2.z0_ohm, 2) + QStringLiteral(" Ω"),
            I18n::tr("tln_b_hj"));
        add(I18n::tr("tln_dc_ideal"), num(gam, 4) + QStringLiteral(" (") + db(gam)
                                          + QStringLiteral(")"), I18n::tr("tln_dc_gam"));
        add(I18n::tr("tln_dc_sc"), num(step.c_pF * 1.0e3, 2) + QStringLiteral(" fF"), b);
        add(I18n::tr("tln_dc_sl"), num(step.l1_nH * 1.0e3, 2) + QStringLiteral(" / ")
                                       + num(step.l2_nH * 1.0e3, 2) + QStringLiteral(" pH"), b);
        add(I18n::tr("tln_dc_ss11"), db(std::abs(s.s11)), circ);
    }
    if (gap.valid) {
        const QString b = basis2(gap.inRange, "tln_dc_kjk", gapAsym ? "tln_dc_rga" : "tln_dc_rg");
        const tline::DiscSParam s = gapS(f0);
        // 開放端の Δl は独立に作られた Hammerstad の式と並べ、差を出す
        const double ham = tline::openEndDlHammerstad_mm(t.epsr, t.w_mm, t.h_mm);
        const QString hamTxt = ham > 0.0
            ? I18n::tr("tln_dc_ham").arg(QString::number(100.0 * (gap.dl_mm / ham - 1.0), 'f', 1))
            : QString();
        add(I18n::tr("tln_dc_gcs"), num(gap.cs_pF * 1.0e3, 2) + QStringLiteral(" fF"), b);
        if (gapAsym)
            add(I18n::tr("tln_dc_gcp2"), num(gap.cp_pF * 1.0e3, 2) + QStringLiteral(" / ")
                                             + num(gap.cp2_pF * 1.0e3, 2) + QStringLiteral(" fF"), b);
        else
            add(I18n::tr("tln_dc_gcp"), num(gap.cp_pF * 1.0e3, 2) + QStringLiteral(" fF"), b);
        add(I18n::tr("tln_dc_gend"), num(gap.cend_pF * 1.0e3, 2) + QStringLiteral(" fF / ")
                                         + num(gap.dl_mm * 1.0e3, 1) + QStringLiteral(" µm"),
            hamTxt);
        add(I18n::tr("tln_dc_gs21"), db(std::abs(s.s21)), I18n::tr("tln_dc_gpi"));
        add(I18n::tr("tln_dc_gs11"), db(std::abs(s.s11)), I18n::tr("tln_dc_gpi"));
    }
    if (tee.e.valid) {
        const tline::TeeEquiv &e = tee.e;
        const QString b = e.inRange
            ? I18n::tr("tln_dc_tham")
            : I18n::tr("tln_dc_out").arg(I18n::tr("tln_dc_rt")
                                             .arg(num(std::min(e.fpa_GHz, e.fpb_GHz), 1)));
        const tline::TeeSParam s = tline::teeSParameters(e, tee.zRef);
        // 理想の並列接続 (変成比 1・B_T = 0) — 同じ基準インピーダンスで見た値
        tline::TeeEquiv id = e;
        id.ta2 = id.tb2 = 1.0;
        id.bt_S = 0.0;
        const tline::TeeSParam si = tline::teeSParameters(id, tee.zRef);
        auto ideal = [&](int j, int k) {
            return I18n::tr("tln_dc_tideal").arg(db(std::abs(si.s[j][k])));
        };
        const QString sl = QStringLiteral(" / ");
        if (teeAsym) {
            // 主線路の両側で幅が違うと、Z₀・参照面の移動・変成比が両側で別の値になる
            add(I18n::tr("tln_dc_tz3b"), num(tee.zRef[1], 2) + sl + num(tee.zRef[2], 2)
                                             + QStringLiteral(" Ω"), I18n::tr("tln_b_hj"));
            add(I18n::tr("tln_dc_trefb"), num(e.da_mm * 1.0e3, 1) + sl + num(e.db_mm * 1.0e3, 1)
                                              + sl + num(e.d2_mm * 1.0e3, 1)
                                              + QStringLiteral(" µm"), b);
            add(I18n::tr("tln_dc_ttab"), num(e.ta2, 4) + sl + num(e.tb2, 4), b);
        } else {
            add(I18n::tr("tln_dc_tz3"), num(tee.zRef[2], 2) + QStringLiteral(" Ω"),
                I18n::tr("tln_b_hj"));
            add(I18n::tr("tln_dc_tref"), num(e.da_mm * 1.0e3, 1) + sl
                                             + num(e.d2_mm * 1.0e3, 1) + QStringLiteral(" µm"), b);
            add(I18n::tr("tln_dc_tta"), num(e.ta2, 4), b);
        }
        add(I18n::tr("tln_dc_tbt"), num(e.bt_S * 1.0e3, 3) + QStringLiteral(" mS"), b);
        if (s.valid) {
            add(I18n::tr("tln_dc_ts11"), db(std::abs(s.s[0][0])), ideal(0, 0));
            add(I18n::tr("tln_dc_ts21"), db(std::abs(s.s[1][0])), ideal(1, 0));
            add(I18n::tr("tln_dc_ts31"), db(std::abs(s.s[2][0])), ideal(2, 0));
            add(I18n::tr("tln_dc_ts33"), db(std::abs(s.s[2][2])), ideal(2, 2));
        }
    }

    if (cross.e.valid) {
        const tline::CrossEquiv &e = cross.e;
        const QString b = basis2(e.inRange, "tln_dc_xgup", "tln_dc_rx");
        const tline::CrossSParam s = tline::crossSParameters(e, f0, cross.z1, cross.z2);
        // 理想の 4 本の並列接続 (寄生分なし) — 同じ基準インピーダンスで見た値
        const double g1 = 1.0 / cross.z1, g2 = 1.0 / cross.z2, sg = 2.0 * (g1 + g2);
        auto ideal = [&](double v) {
            return I18n::tr("tln_dc_tideal").arg(db(std::fabs(v)));
        };
        add(I18n::tr("tln_dc_xz2"), num(cross.z2, 2) + QStringLiteral(" Ω"), I18n::tr("tln_b_hj"));
        add(I18n::tr("tln_dc_xc"), num(e.c1_pF * 1.0e3, 2) + QStringLiteral(" / ")
                                       + num(e.c2_pF * 1.0e3, 2) + QStringLiteral(" fF"), b);
        add(I18n::tr("tln_dc_xl"), num(e.l1_nH * 1.0e3, 2) + QStringLiteral(" / ")
                                       + num(e.l2_nH * 1.0e3, 2) + QStringLiteral(" pH"), b);
        add(I18n::tr("tln_dc_xlc"), num(e.lc_nH * 1.0e3, 2) + QStringLiteral(" pH"), b);
        if (s.valid) {
            add(I18n::tr("tln_dc_xs11"), db(std::abs(s.s[0][0])), ideal(-1.0 + 2.0 * g1 / sg));
            add(I18n::tr("tln_dc_xs31"), db(std::abs(s.s[2][0])), ideal(2.0 * g1 / sg));
            add(I18n::tr("tln_dc_xs21"), db(std::abs(s.s[1][0])),
                ideal(2.0 * std::sqrt(g1 * g2) / sg));
            add(I18n::tr("tln_dc_xs22"), db(std::abs(s.s[1][1])), ideal(-1.0 + 2.0 * g2 / sg));
        }
    }

    // 行が増えても表の中でスクロールさせない (全部選ぶと 30 行)
    m_discTable->setMinimumHeight(qMax(260, m_discTable->rowCount() * 24 + 32));

    MiniSeries sb, ss, sg;
    sg.color = QColor("#107C10");
    sg.label = I18n::tr("tln_dc_lg");
    sb.color = QColor(kAccEm);
    sb.label = I18n::tr("tln_dc_lb");
    ss.color = QColor("#D83B01");
    ss.label = I18n::tr("tln_dc_ls");
    MiniSeries st;
    st.color = QColor("#8764B8");
    st.label = I18n::tr("tln_dc_lt");
    MiniSeries sx;
    sx.color = QColor("#B4009E");
    sx.label = I18n::tr("tln_dc_lx");
    double top = -200.0;
    for (int i = 0; i < 401; ++i) {
        const double fx = sweepFreq(f0, i, 401);
        const double x = std::log10(fx * 1.0e-9);
        if (bend.valid) {
            const tline::DiscSParam s = tline::discSParameters(bend, fx, r1.z0_ohm, r1.z0_ohm);
            const double y = 20.0 * std::log10(std::max(std::abs(s.s11), 1e-10));
            sb.pts << QPointF(x, y);
            top = std::max(top, y);
        }
        if (step.valid) {
            const tline::DiscSParam s = tline::discSParameters(step, fx, r1.z0_ohm, r2.z0_ohm);
            const double y = 20.0 * std::log10(std::max(std::abs(s.s11), 1e-10));
            ss.pts << QPointF(x, y);
            top = std::max(top, y);
        }
        if (gap.valid) {
            const tline::DiscSParam s = gapS(fx);
            const double y = 20.0 * std::log10(std::max(std::abs(s.s21), 1e-10));
            sg.pts << QPointF(x, y);
            top = std::max(top, y);
        }
        if (tee.e.valid) {
            const TeeAt tx = teeAt(fx);
            const tline::TeeSParam s = tline::teeSParameters(tx.e, tx.zRef);
            if (s.valid) {
                const double y = 20.0 * std::log10(std::max(std::abs(s.s[0][0]), 1e-10));
                st.pts << QPointF(x, y);
                top = std::max(top, y);
            }
        }
        if (cross.e.valid) {
            const CrossAt cx = crossAt(fx);
            const tline::CrossSParam s = tline::crossSParameters(cx.e, fx, cx.z1, cx.z2);
            if (s.valid) {
                const double y = 20.0 * std::log10(std::max(std::abs(s.s[0][0]), 1e-10));
                sx.pts << QPointF(x, y);
                top = std::max(top, y);
            }
        }
    }
    const double hi = 10.0 * std::ceil(top / 10.0) + 10.0, lo = hi - 80.0;
    QVector<MiniSeries> out;
    for (MiniSeries *q : { &sb, &ss, &sg, &st, &sx }) {
        if (q->pts.isEmpty()) continue;
        for (QPointF &pt : q->pts) pt.setY(std::max(pt.y(), lo));
        out << *q;
    }
    m_discPlot->setYRange(lo, hi);
    m_discPlot->setSeries(out);
}

int TransmissionLineTab::writeCoupledTouchstone(const QString &path, QString *err)
{
    const TransmissionLineOpts &t = m_p->tline();
    const tline::Line L = lineOf(t);
    const tline::CoupledStatic st = tline::coupledStatic(L, t.xtalkGap_mm);
    TouchstoneData d;
    d.ports = 4;
    d.z0 = t.z0Ref_ohm;
    for (int i = 0; i < 201; ++i) {
        const double fx = sweepFreq(t.freq_GHz * 1.0e9, i, 201);
        const tline::CoupledSParam s = tline::coupledSParameters(L, st, fx, t.z0Ref_ohm);
        if (!s.valid) continue;
        // 1-2 が線路 A、3-4 が線路 B。左右・手前と奥の対称で 4 つの値だけになる
        const std::complex<double> v[4] = { s.s11, s.s21, s.s31, s.s41 };
        QVector<std::complex<double>> m(16);
        for (int r = 0; r < 4; ++r)
            for (int c = 0; c < 4; ++c) m[r * 4 + c] = v[r ^ c];
        d.freqHz << fx;
        d.s << m;
    }
    if (d.isEmpty()) {
        if (err) *err = I18n::tr("tln_xt_bad");
        return 0;
    }
    return Touchstone::writeSnp(path, d, err) ? int(d.freqHz.size()) : 0;
}

// アイダイアグラム — 線路の S21(f) をそのまま伝達関数に使う。
// **表示している Z₀ / γ と同じ `tline::` の式**から作るので、結果表の数値と
// 図が食い違うことはない。
void TransmissionLineTab::updateEye()
{
    if (!m_eyePlot || !m_eyeNote) return;
    const TransmissionLineOpts &t = m_p->tline();
    const bool on = t.eyeShow;
    m_eyePlot->setVisible(on);
    m_eyeNote->setVisible(on);
    m_eyeRate->setEnabled(on);
    m_eyePrbs->setEnabled(on);
    m_eyeRise->setEnabled(on);
    if (!on) { m_eyePlot->setSeries({}); m_eyeNote->clear(); return; }

    const tline::Line L = lineOf(t);
    const double z0Ref = t.z0Ref_ohm;

    eye::Config c;
    c.bitRate_bps = t.eyeBitRate_Gbps * 1.0e9;
    c.prbsOrder = qBound(3, t.eyePrbsOrder, 11);
    c.samplesPerBit = 32;
    c.amplitude_V = 1.0;
    c.riseTime_s = t.eyeRise_ps * 1.0e-12;

    // H(f) = S21(f)。直流は損失が消えるので S21 → 1 (連続な極限)。
    const eye::Transfer H = [&](double f) -> std::complex<double> {
        if (f <= 0.0) return std::complex<double>(1.0, 0.0);
        const tline::Result rr = tline::analyze(L, f);
        if (!rr.valid) return std::complex<double>(0.0, 0.0);
        return tline::sParameters(rr, L.length_mm, z0Ref).s21;
    };
    const eye::Result e = eye::build(c, H);
    if (!e.ok()) { m_eyePlot->setSeries({}); m_eyeNote->clear(); return; }

    QVector<MiniSeries> series;
    series.reserve(int(e.traces.size()));
    double vmax = 0.0;
    for (const std::vector<double> &tr : e.traces) {
        MiniSeries s;
        s.color = QColor(kAccEm);
        s.color.setAlpha(60);          // 重ね描きなので薄く
        for (std::size_t k = 0; k < tr.size(); ++k) {
            s.pts.push_back(QPointF(double(k) * e.dt_s * 1.0e12, tr[k]));
            vmax = std::max(vmax, std::fabs(tr[k]));
        }
        series.push_back(s);
    }
    m_eyePlot->setYRange(-1.05 * vmax, 1.05 * vmax);
    m_eyePlot->setSeries(series);

    const double ui_ps = 1.0e12 / c.bitRate_bps;
    QString note;
    if (e.height_V <= 0.0) {
        note = I18n::tr("tln_eye_shut")
                   .arg(QString::number(e.height_V, 'f', 3));
    } else {
        note = I18n::tr("tln_eye_note")
                   .arg(QString::number(e.height_V, 'f', 3),
                        QString::number(e.width_s * 1.0e12, 'f', 1),
                        QString::number(ui_ps, 'f', 1),
                        QString::number(e.jitter_s * 1.0e12, 'f', 1));
    }
    // 標本化がチャネルを解像できていないときは**必ず断る** (折り返しで
    // 開口が正しく出ないため — 黙って数字だけ出さない)
    if (e.nyquistMag > 0.1)
        note += I18n::tr("tln_eye_alias")
                    .arg(QString::number(e.nyquistMag, 'f', 3));
    m_eyeNote->setText(note);
}


void TransmissionLineTab::exportTouchstone()
{
    const TransmissionLineOpts &t = m_p->tline();
    const tline::Line L = lineOf(t);

    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("tln_s2p_title"), QStringLiteral("line.s2p"),
        I18n::tr("tln_s2p_filter"));
    if (path.isEmpty()) return;

    // 指定周波数を中心に 1 桁下から 1 桁上まで 201 点 (対数等間隔)
    const int n = 201;
    const double f0 = t.freq_GHz * 1.0e9;
    QVector<double> freq;
    QVector<std::complex<double>> s11, s21;
    for (int i = 0; i < n; ++i) {
        const double fx = sweepFreq(f0, i, n);
        const tline::Result r = tline::analyze(L, fx);
        const tline::SParam s = tline::sParameters(r, t.length_mm, t.z0Ref_ohm);
        if (!s.valid) continue;
        freq.push_back(fx);
        s11.push_back(s.s11);
        s21.push_back(s.s21);
    }
    if (freq.isEmpty()) {
        QMessageBox::warning(this, I18n::tr("tln_s2p_title"),
                             I18n::tr("tln_invalid"));
        return;
    }
    QString err;
    // 相反・対称な 2 ポートなので S12 = S21, S22 = S11
    if (!Touchstone::writeS2p(path, freq, s11, s21, s21, s11, &err)) {
        QMessageBox::warning(this, I18n::tr("tln_s2p_title"),
                             I18n::tr("tln_s2p_ng").arg(err));
        return;
    }
    QMessageBox::information(
        this, I18n::tr("tln_s2p_title"),
        I18n::tr("tln_s2p_ok").arg(path, QString::number(freq.size()),
                                   QString::number(freq.first() / 1e9, 'g', 4),
                                   QString::number(freq.last() / 1e9, 'g', 4)));
}
