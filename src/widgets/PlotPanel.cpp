// PlotPanel.cpp
#include "PlotPanel.h"
#include "../core/Project.h"
#include "../core/WaveformSpectrum.h"
#include "../em/Reflection.h"
#include "../I18n.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QPainter>
#include <QPainterPath>
#include <QSettings>
#include <QTextStream>
#include <QToolButton>
#include <QVBoxLayout>
#include <algorithm>
#include <cmath>

using namespace ofd;

namespace {
const bool s_i18n = [] {
    ofd::I18n::reg("ppb_csv_tip", "表示中のデータを CSV 保存",
                   "Save the displayed data as CSV");
    ofd::I18n::reg("ppb_png_tip", "プロットを PNG 保存",
                   "Save the plot as PNG");
    ofd::I18n::reg("ppb_mode_wave", "波形", "Waveform");
    ofd::I18n::reg("ppb_mode_conv", "収束", "Convergence");
    ofd::I18n::reg("ppb_mode_freq", "周波数特性", "Frequency");
    ofd::I18n::reg("ppb_mode_smith", "スミスチャート", "Smith chart");
    ofd::I18n::reg("ppb_mode_far", "放射パターン", "Pattern");
    ofd::I18n::reg("ppb_mode_post", "ポスト表", "Post tables");
    ofd::I18n::reg("ppb_post_none_tip",
        "ポスト処理のテキスト表がまだありません "
        "(ポスト(1)/(2) の項目を有効にして実行すると feed.log / point.log / "
        "far0d.log / near1d.log が出ます)",
        "No post-processing tables yet (enable items on Post-Proc (1)/(2) and "
        "run to produce feed.log / point.log / far0d.log / near1d.log)");
    ofd::I18n::reg("ppb_post_logy", "対数 Y 軸", "Log Y axis");
    ofd::I18n::reg("ppb_post_spec", "スペクトル", "Spectrum");
    ofd::I18n::reg("ppb_post_spec_tip",
                   "時間波形 (feed.log / point.log) を窓関数つき DFT で"
                   "周波数領域へ移して表示します。縦軸は最大を 0 dB とした"
                   "相対値です (校正が無いため絶対値は出しません)。",
                   "Transforms the time waveform (feed.log / point.log) with a "
                   "windowed DFT. The vertical axis is relative to the maximum "
                   "(no absolute level is shown — there is no calibration).");
    ofd::I18n::reg("ppb_post_apod_off",   "端の処理なし", "No end taper");
    ofd::I18n::reg("ppb_post_apod_start", "開始をテーパ", "Taper the start");
    ofd::I18n::reg("ppb_post_apod_end",   "終了をテーパ", "Taper the end");
    ofd::I18n::reg("ppb_post_apod_both",  "両端をテーパ", "Taper both ends");
    ofd::I18n::reg("pp_spec_title", "%1 のスペクトル", "Spectrum of %1");
    ofd::I18n::reg("pp_spec_nodata",
                   "スペクトルを作れません (時間列が等間隔でないか、"
                   "波形が全て 0 です)",
                   "No spectrum can be made (the time column is not uniform, "
                   "or the waveform is all zeros)");
    ofd::I18n::reg("pp_spec_decimated",
                   "※ 読込時に %1 行を %2 点へ間引いたため、折返し周波数は "
                   "%3 まで下がっています (これより上は見えません)",
                   "* %1 rows were decimated to %2 points on load, so the "
                   "Nyquist frequency is only %3 - nothing above that is "
                   "visible");
    ofd::I18n::reg("pp_spec_info",
                   "標本 %1 点 → FFT %2 点、分解能 %3、等価雑音帯域幅 %4 bin",
                   "%1 samples -> %2-point FFT, resolution %3, equivalent "
                   "noise bandwidth %4 bins");
    ofd::I18n::reg("pp_post_decimated",
                   "※ %1 行を %2 点へ等間隔に間引いて読み込みました",
                   "* decimated on load: %1 rows -> %2 points (uniform)");
    ofd::I18n::reg("pp_post_title", "ポスト処理の表 (%1)",
                   "Post-processing table (%1)");
    ofd::I18n::reg("pp_post_hint",
        "ev2d / ev3d を使わず、ofd_post が出したテキスト表をそのまま描いています。"
        "列の意味はカーネルの出力どおりです。",
        "Drawn directly from the text tables written by ofd_post - no ev2d or "
        "ev3d involved. The columns are exactly as the kernel wrote them.");
    ofd::I18n::reg("ppb_smith_none_tip",
        "計算を実行すると <kernel>.log の給電点表から Γ = (Z−Z0)/(Z+Z0) を"
        "描きます",
        "Run the solver to plot Γ = (Z−Z0)/(Z+Z0) from the feed table in "
        "<kernel>.log");
    ofd::I18n::reg("pp_smith",
                   "スミスチャート / S11 (実行結果 <kernel>.log)",
                   "Smith chart / S11 (run result <kernel>.log)");
    // 1 給電点 = 1 ポートなので S11 = Γ。多ポートの S21 等はカーネルが
    // 出さない (ofd は給電点ごとの Zin しか書かない) — 誤解を招かないよう明示
    ofd::I18n::reg("pp_smith_note",
        "※ 給電点 1 個 = 1 ポートのため S11 = Γ です。S21 等の伝達項は "
        "<kernel>.log に含まれません",
        "* One feed = one port, so S11 = Γ. Transfer terms such as S21 are "
        "not present in <kernel>.log");
    ofd::I18n::reg("pp_smith_range", "f: %1 … %2 Hz  (%3 点)",
                   "f: %1 … %2 Hz  (%3 points)");
    ofd::I18n::reg("pp_smith_best", "最良整合 f = %1 Hz",
                   "Best match at f = %1 Hz");
    ofd::I18n::reg("pp_smith_perfect", "−∞ (完全整合)",
                   "−∞ (perfect match)");
    ofd::I18n::reg("pp_smith_total", "∞ (全反射)", "∞ (total reflection)");
    ofd::I18n::reg("pp_smith_marks", "○ = f 最小 / ● = f 最大",
                   "○ = lowest f / ● = highest f");
    // 目盛の数値は Z0 正規化値。Ω と読み違えないよう Z0 倍した値も併記する
    ofd::I18n::reg("pp_smith_norm", "目盛は Z0 正規化値 (1 = %1 Ω)",
                   "Grid values are normalized to Z0 (1 = %1 Ω)");
    // 目盛の種類。アドミタンス面はチャートを 180° 回したものなので、両方
    // 出すと「イミッタンスチャート」になり、直列 (Z) と並列 (Y) の素子を
    // 1 枚で追える
    ofd::I18n::reg("ppb_smith_z",  "インピーダンス", "Impedance");
    ofd::I18n::reg("ppb_smith_y",  "アドミタンス",   "Admittance");
    ofd::I18n::reg("ppb_smith_zy", "両方 (イミッタンス)", "Both (immittance)");
    ofd::I18n::reg("ppb_smith_grid_tip",
        "目盛の種類。直列素子はインピーダンス面 (赤) の等抵抗円に沿って、"
        "並列素子はアドミタンス面 (青) の等コンダクタンス円に沿って動きます。"
        "軌跡そのものは目盛によらず同じです。",
        "Grid type. Series elements move along the constant-resistance "
        "circles of the impedance grid (red), shunt elements along the "
        "constant-conductance circles of the admittance grid (blue). "
        "The locus itself does not depend on this setting.");
    ofd::I18n::reg("pp_smith_grid_legend",
                   "目盛: 赤 = インピーダンス / 青 = アドミタンス",
                   "Grid: red = impedance / blue = admittance");
    ofd::I18n::reg("ppb_freq_none_tip",
        "計算を実行すると <kernel>.log の給電点表がここに表示されます",
        "Run the solver to show the feed table from <kernel>.log here");
    ofd::I18n::reg("ppb_far_none_tip",
        "ポスト処理 (plotfar1d) を実行すると far1d.log がここに表示されます",
        "Run post processing (plotfar1d) to show far1d.log here");
    ofd::I18n::reg("pp_freqchar", "給電点特性 (実行結果 <kernel>.log)",
                   "Feed-point response (run result <kernel>.log)");
    ofd::I18n::reg("pp_farpattern", "遠方界パターン (実行結果 far1d.log)",
                   "Far-field pattern (run result far1d.log)");
    // 室内音響: ソルバ励振はガウシアンパルス (インパルス応答の計測)。
    // 音源リストの WAV はソルバへは入らず、可聴化で RIR と畳み込まれる —
    // 「スピーカーなら音声ファイルの波形になるのでは」という誤解への注記
    ofd::I18n::reg("ppb_wave_ac_note",
        "※ ソルバ励振はガウシアンパルス (インパルス応答の計測)。音源リストの"
        "音声ファイルは可聴化タブで RIR と畳み込まれます",
        "* The solver is excited with a Gaussian pulse (impulse-response "
        "measurement). Source-list audio files are convolved with the RIR "
        "in the Auralization tab");
    // 室内音響の収束表示: 実行カーネルは ofd (電磁 FDTD) の波動アナロジーで、
    // ⟨p⟩/⟨v⟩ は定量的な音響量ではない (ADR-0004 — 絶対規則 5)
    ofd::I18n::reg("ppb_conv_ac_note",
        "※ 波動アナロジー (電磁 FDTD) — 定量的な音響量ではありません",
        "* Wave analogy (electromagnetic FDTD) — not quantitative "
        "acoustic quantities");
    return true;
}();
} // namespace

PlotPanel::PlotPanel(Project *project, QWidget *parent)
    : QWidget(parent), m_project(project)
{
    setObjectName("PlotPanel");
    setMinimumSize(320, 200);
    connect(project, &Project::changed, this, qOverload<>(&QWidget::update));

    // 左上のモード切替 + 右上の CSV / PNG 保存ボタン
    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 2, 6, 0);
    auto *btnRow = new QHBoxLayout();
    btnRow->addSpacing(6);
    auto modeBtn = [this](const char *key) {
        auto *b = new QToolButton(this);
        b->setText(I18n::tr(key));
        b->setCheckable(true);
        b->setAutoRaise(true);
        return b;
    };
    m_btnWave = modeBtn("ppb_mode_wave");
    m_btnConv = modeBtn("ppb_mode_conv");
    m_btnFreq  = modeBtn("ppb_mode_freq");
    m_btnSmith = modeBtn("ppb_mode_smith");
    m_btnFar   = modeBtn("ppb_mode_far");
    m_btnPost  = modeBtn("ppb_mode_post");
    btnRow->addWidget(m_btnWave);
    btnRow->addWidget(m_btnConv);
    btnRow->addWidget(m_btnFreq);
    btnRow->addWidget(m_btnSmith);
    btnRow->addWidget(m_btnFar);
    btnRow->addWidget(m_btnPost);
    // ポスト表モードの表選択と対数軸 (このモードのときだけ出す)
    // スミスチャートの目盛の切り替え (既定はインピーダンスのみ = 従来の見た目)
    m_smithGrid = new QComboBox(this);
    m_smithGrid->addItem(I18n::tr("ppb_smith_z"));    // 0: インピーダンス
    m_smithGrid->addItem(I18n::tr("ppb_smith_y"));    // 1: アドミタンス
    m_smithGrid->addItem(I18n::tr("ppb_smith_zy"));   // 2: 両方 (イミッタンス)
    m_smithGrid->setObjectName(QStringLiteral("smithGrid"));   // テストから引く
    m_smithGrid->setToolTip(I18n::tr("ppb_smith_grid_tip"));
    m_smithGrid->setVisible(false);
    btnRow->addWidget(m_smithGrid);
    connect(m_smithGrid, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { update(); });

    m_tableSel = new QComboBox(this);
    m_tableSel->setMinimumWidth(200);
    // 項目は計算結果の表の名前 → 幅を中身に追従させる
    m_tableSel->setSizeAdjustPolicy(QComboBox::AdjustToContents);
    m_tableSel->setVisible(false);
    m_logY = new QCheckBox(I18n::tr("ppb_post_logy"), this);
    m_logY->setVisible(false);
    // 時間波形 → スペクトル (窓関数つき)
    m_spectrum = new QCheckBox(I18n::tr("ppb_post_spec"), this);
    m_spectrum->setVisible(false);
    m_spectrum->setToolTip(I18n::tr("ppb_post_spec_tip"));
    m_winSel = new QComboBox(this);
    {
        const bool en = I18n::instance().lang() == QStringLiteral("en");
        for (const audioedit::WindowInfo &wi : audioedit::windowInfos())
            m_winSel->addItem(QString::fromUtf8(en ? wi.nameEn : wi.nameJa));
    }
    // 既定は Hann (漏れ抑制と分解能のバランスが取れた定番)
    m_winSel->setCurrentIndex(1);
    m_winSel->setVisible(false);
    m_apodSel = new QComboBox(this);
    m_apodSel->addItem(I18n::tr("ppb_post_apod_off"));
    m_apodSel->addItem(I18n::tr("ppb_post_apod_start"));
    m_apodSel->addItem(I18n::tr("ppb_post_apod_end"));
    m_apodSel->addItem(I18n::tr("ppb_post_apod_both"));
    m_apodSel->setCurrentIndex(
        QSettings().value(QStringLiteral("post/apodization"), 0).toInt());
    m_apodSel->setVisible(false);
    btnRow->addWidget(m_tableSel);
    btnRow->addWidget(m_logY);
    btnRow->addWidget(m_spectrum);
    btnRow->addWidget(m_winSel);
    btnRow->addWidget(m_apodSel);
    connect(m_spectrum, &QCheckBox::toggled, this, [this](bool) {
        updateModeButtons();
        update();
    });
    connect(m_winSel, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int) { update(); });
    connect(m_apodSel, QOverload<int>::of(&QComboBox::currentIndexChanged),
            this, [this](int i) {
                // モニタータブの apodization と同じ設定を共有する
                QSettings().setValue(QStringLiteral("post/apodization"), i);
                update();
            });
    btnRow->addStretch(1);
    m_csvBtn = new QToolButton(this);
    m_csvBtn->setText(QStringLiteral("CSV"));
    m_csvBtn->setToolTip(I18n::tr("ppb_csv_tip"));
    m_pngBtn = new QToolButton(this);
    m_pngBtn->setText(QStringLiteral("PNG"));
    m_pngBtn->setToolTip(I18n::tr("ppb_png_tip"));
    btnRow->addWidget(m_csvBtn);
    btnRow->addWidget(m_pngBtn);
    outer->addLayout(btnRow);
    outer->addStretch(1);

    connect(m_btnWave, &QToolButton::clicked, this, &PlotPanel::showWaveform);
    connect(m_btnConv, &QToolButton::clicked, this,
            &PlotPanel::showConvergence);
    connect(m_btnFreq, &QToolButton::clicked, this, &PlotPanel::showFreqChar);
    connect(m_btnSmith, &QToolButton::clicked, this, &PlotPanel::showSmith);
    connect(m_btnFar, &QToolButton::clicked, this, &PlotPanel::showFarPattern);
    connect(m_btnPost, &QToolButton::clicked, this, &PlotPanel::showPostTable);
    connect(m_tableSel, &QComboBox::currentIndexChanged, this,
            [this] { update(); });
    connect(m_logY, &QCheckBox::toggled, this, [this] { update(); });
    connect(m_csvBtn, &QToolButton::clicked, this, &PlotPanel::saveCsvDialog);
    connect(m_pngBtn, &QToolButton::clicked, this, &PlotPanel::savePngDialog);
    updateModeButtons();

    // ドメイン切替でモードボタンの出し分けを更新 (初回は下で直接反映)
    connect(project, &Project::domainChanged, this,
            [this] { setDomain(m_project->activeDomain()); });
    setDomain(project->activeDomain());
}

void PlotPanel::setDomain(Domain d)
{
    m_domain = d;
    updateDomainVisibility();
    update();
}

// 現在のドメインで意味を持つモードか (ドメイン監査の結果に基づく出し分け)
bool PlotPanel::modeAllowed(Mode m) const
{
    switch (m) {
    case Waveform:
        // ガウシアン励振の時間波形 — BELLHOP (水中音響) は周波数領域で
        // 時間波形励振が無い
        return m_domain != Domain::Underwater;
    case FreqChar:
    case Smith:
        // 給電点 Rin/Xin/Ref と、そこから作る Γ — EM 専用
        return m_domain == Domain::EM;
    case Pattern:
        // far1d.log の放射パターン — 音響/水中には無い
        return m_domain == Domain::EM || m_domain == Domain::Optical;
    case PostLog:
        // ofd_post のテキスト表 — 出るかどうかは結果次第でドメインを問わない
        return true;
    case Convergence:
    default:
        return true;    // 収束履歴は全ドメイン共通
    }
}

// ドメインで意味を持たないモードのボタンを隠す (削除はしない)。
// 結果が無い間の無効化は従来どおり updateModeButtons() が行う。
void PlotPanel::updateDomainVisibility()
{
    m_btnWave->setVisible(modeAllowed(Waveform));
    m_btnFreq->setVisible(modeAllowed(FreqChar));
    m_btnSmith->setVisible(modeAllowed(Smith));
    m_btnFar->setVisible(modeAllowed(Pattern));
    m_btnPost->setVisible(modeAllowed(PostLog));
    // 隠したモードが選択中だった場合は表示可能なモードへフォールバック
    if (!modeAllowed(m_mode))
        m_mode = modeAllowed(Waveform) ? Waveform : Convergence;
    updateModeButtons();
}

void PlotPanel::setMode(Mode m)
{
    m_mode = m;
    updateModeButtons();
    update();
}

void PlotPanel::showWaveform()    { setMode(Waveform); }
void PlotPanel::showConvergence() { setMode(Convergence); }

void PlotPanel::showFreqChar()
{
    if (hasFreqChar()) setMode(FreqChar);
    else updateModeButtons();
}

void PlotPanel::showSmith()
{
    if (hasFreqChar()) setMode(Smith);
    else updateModeButtons();
}

void PlotPanel::showFarPattern()
{
    if (hasFarPattern()) setMode(Pattern);
    else updateModeButtons();
}

void PlotPanel::showPostTable()
{
    if (hasPostTables()) setMode(PostLog);
    else updateModeButtons();
}

void PlotPanel::updateModeButtons()
{
    m_btnWave->setChecked(m_mode == Waveform);
    m_btnConv->setChecked(m_mode == Convergence);
    m_btnFreq->setChecked(m_mode == FreqChar);
    m_btnSmith->setChecked(m_mode == Smith);
    m_btnFar->setChecked(m_mode == Pattern);
    m_btnPost->setChecked(m_mode == PostLog);
    // 結果系モードはデータが届くまで無効 (未実装ではなく「まだ結果が無い」)
    m_btnFreq->setEnabled(hasFreqChar());
    m_btnFreq->setToolTip(hasFreqChar() ? QString()
                                        : I18n::tr("ppb_freq_none_tip"));
    m_btnSmith->setEnabled(hasFreqChar());   // 素データは給電点表と同じ
    m_btnSmith->setToolTip(hasFreqChar() ? QString()
                                         : I18n::tr("ppb_smith_none_tip"));
    m_btnFar->setEnabled(hasFarPattern());
    m_btnFar->setToolTip(hasFarPattern() ? QString()
                                         : I18n::tr("ppb_far_none_tip"));
    m_btnPost->setEnabled(hasPostTables());
    m_btnPost->setToolTip(hasPostTables() ? QString()
                                          : I18n::tr("ppb_post_none_tip"));
    // 目盛の切り替えはスミスチャートのときだけ意味がある
    m_smithGrid->setVisible((m_mode == Smith) && hasFreqChar());
    // 表選択と対数軸はポスト表モードのときだけ意味がある
    const bool post = (m_mode == PostLog) && hasPostTables();
    m_tableSel->setVisible(post);
    // 時間波形の表ならスペクトルへ切り替えられる。スペクトル表示中は
    // 対数 Y (線形量むけ) を出さない — 縦軸は既に dB なので意味が無い
    const bool timeTable = post && currentTableIsTime();
    m_spectrum->setVisible(timeTable);
    const bool spec = timeTable && m_spectrum->isChecked();
    m_winSel->setVisible(spec);
    m_apodSel->setVisible(spec);
    m_logY->setVisible(post && !spec);
}

void PlotPanel::setRunResults(const QVector<FeedSweep> &sweeps,
                              const QVector<FarPattern> &patterns)
{
    m_sweeps = sweeps;
    m_patterns = patterns;
    // 新しい結果が届いたら周波数特性を前面に (無ければパターン)。
    // ただし現在のドメインで非表示のモードには切り替えない
    if (hasFreqChar() && modeAllowed(FreqChar)) m_mode = FreqChar;
    else if (hasFarPattern() && modeAllowed(Pattern)) m_mode = Pattern;
    updateModeButtons();
    update();
}

// ofd_post のテキスト表を受け取る。ev.ev2 の有無とは無関係 — こちらは
// 「作図が無くても結果が見える」ための経路なので、表があれば必ず出す。
void PlotPanel::setPostTables(const QVector<PostTable> &tables)
{
    m_tables = tables;
    m_tableSel->blockSignals(true);
    m_tableSel->clear();
    for (const PostTable &t : m_tables) {
        QString label = t.sourceFile;
        if (!t.title.isEmpty())
            label += QStringLiteral(" — ") + t.title;
        m_tableSel->addItem(label);
    }
    m_tableSel->setCurrentIndex(m_tables.isEmpty() ? -1 : 0);
    m_tableSel->blockSignals(false);
    updateModeButtons();
    update();
}

void PlotPanel::clearRunResults()
{
    m_sweeps.clear();
    m_patterns.clear();
    setPostTables(QVector<PostTable>());
    if (m_mode == FreqChar || m_mode == Smith || m_mode == Pattern
        || m_mode == PostLog)
        m_mode = Convergence;    // 実行中は収束を見せる
    updateModeButtons();
    update();
}

void PlotPanel::saveCsvDialog()
{
    const char *suggest =
        m_mode == FreqChar ? "feed_response.csv" :
        m_mode == Smith ? "reflection.csv" :
        m_mode == Pattern ? "far_pattern.csv" :
        m_mode == PostLog ? "post_table.csv" : "convergence.csv";
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("ppb_csv_tip"), QString::fromLatin1(suggest),
        "CSV (*.csv)");
    if (!path.isEmpty()) exportCsv(path);
}

void PlotPanel::savePngDialog()
{
    const QString path = QFileDialog::getSaveFileName(
        this, I18n::tr("ppb_png_tip"), "plot.png", "PNG (*.png)");
    if (path.isEmpty()) return;
    // ボタンを写し込まないため一時的に隠して grab する
    // (モードボタンはドメインで出し分けているので元の可視状態へ戻す)
    QToolButton *btns[] = { m_csvBtn, m_pngBtn, m_btnWave, m_btnConv,
                            m_btnFreq, m_btnSmith, m_btnFar, m_btnPost };
    const int n = int(sizeof(btns) / sizeof(btns[0]));
    QVector<bool> vis(n);
    for (int i = 0; i < n; ++i) {
        vis[i] = btns[i]->isVisible();
        btns[i]->setVisible(false);
    }
    grab().save(path);
    for (int i = 0; i < n; ++i) btns[i]->setVisible(vis[i]);
}

void PlotPanel::clearConvergence()
{
    m_steps.clear(); m_eAvg.clear(); m_hAvg.clear();
    update();
}

void PlotPanel::addConvergencePoint(int step, double e, double h)
{
    m_steps.push_back(step);
    m_eAvg.push_back(e);
    m_hAvg.push_back(h);
    if (m_mode == Convergence) update();
}

bool PlotPanel::exportCsv(const QString &path) const
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) return false;
    QTextStream out(&f);
    if (m_mode == FreqChar && !m_sweeps.isEmpty()) {
        out << "feed,frequency_Hz,Rin_ohm,Xin_ohm,Ref_dB,VSWR\n";
        for (const FeedSweep &s : m_sweeps)
            for (const FeedSweepPoint &pt : s.points)
                out << s.feedIndex << ',' << pt.freqHz << ',' << pt.rin << ','
                    << pt.xin << ',' << pt.refDb << ',' << pt.vswr << '\n';
    } else if (m_mode == Smith && !m_sweeps.isEmpty()) {
        // Γ は Rin/Xin/Z0 から求めた値 (em/Reflection)。∞ になる列
        // (完全整合の S11[dB]、全反射の VSWR) は空欄にする — 丸めた有限値を
        // 書くと「整合していないのに整合して見える」ため
        out << "feed,frequency_Hz,Rin_ohm,Xin_ohm,Z0_ohm,"
               "Gamma_re,Gamma_im,Gamma_abs,Gamma_deg,S11_dB,VSWR\n";
        for (const FeedSweep &s : m_sweeps) {
            for (const FeedSweepPoint &pt : s.points) {
                const em::Reflection r =
                    em::reflectionFromZ(pt.rin, pt.xin, s.z0);
                if (!r.valid) continue;
                out << s.feedIndex << ',' << pt.freqHz << ',' << pt.rin << ','
                    << pt.xin << ',' << s.z0 << ',' << r.gammaRe << ','
                    << r.gammaIm << ',' << r.magnitude << ',' << r.phaseDeg
                    << ',';
                if (std::isfinite(r.s11Db)) out << r.s11Db;
                out << ',';
                if (std::isfinite(r.vswr)) out << r.vswr;
                out << '\n';
            }
        }
    } else if (m_mode == Pattern && !m_patterns.isEmpty()) {
        out << "plane,frequency_Hz,deg,Eabs_dB\n";
        for (const FarPattern &pat : m_patterns)
            for (int i = 0; i < pat.deg.size(); ++i)
                out << pat.plane << ',' << pat.freqHz << ',' << pat.deg[i]
                    << ',' << pat.eAbsDb[i] << '\n';
    } else if (m_mode == PostLog && !m_tables.isEmpty()) {
        // 表示中の表をそのまま出す。列名はカーネルの出力どおり
        const int i = qBound(0, m_tableSel->currentIndex(),
                             int(m_tables.size()) - 1);
        const PostTable &t = m_tables[i];
        out << t.xName;
        for (const QString &n : t.yNames) out << ',' << n;
        out << '\n';
        for (int r = 0; r < t.x.size(); ++r) {
            out << t.x[r];
            for (const QVector<double> &c : t.y) out << ',' << c[r];
            out << '\n';
        }
    } else {
        // 音響/水中は電磁界 (E/H) ではなく音圧/粒子速度 (p/v) の平均
        const bool acoustic = (m_domain == Domain::Acoustic
                               || m_domain == Domain::Underwater);
        out << (acoustic ? "step,pavg,vavg\n" : "step,Eavg,Havg\n");
        for (int i = 0; i < m_steps.size(); ++i)
            out << m_steps[i] << ',' << m_eAvg[i] << ',' << m_hAvg[i] << '\n';
    }
    return true;
}

// ── 給電点特性 (Rin / Xin / Ref[dB]) ────────────────────────────────────────
void PlotPanel::paintFreqChar(QPainter &p, const QRectF &plot,
                              const QColor &accent)
{
    p.drawText(QPointF(plot.left(), plot.top() - 8), I18n::tr("pp_freqchar"));
    const FeedSweep &s = m_sweeps.first();
    const QVector<FeedSweepPoint> &pts = s.points;
    if (pts.isEmpty()) return;

    double fmin = pts.first().freqHz, fmax = pts.last().freqHz;
    if (fmax <= fmin) fmax = fmin + 1;
    double zmin = 0, zmax = -1e300;
    double rmin = 0, rmax = -1e300;
    for (const FeedSweepPoint &pt : pts) {
        zmin = std::min({ zmin, pt.rin, pt.xin });
        zmax = std::max({ zmax, pt.rin, pt.xin });
        rmin = std::min(rmin, pt.refDb);
        rmax = std::max(rmax, pt.refDb);
    }
    if (zmax <= zmin) zmax = zmin + 1;
    if (rmax <= rmin) rmax = rmin + 1;

    auto xAt = [&](double f) {
        return plot.left() + plot.width() * (f - fmin) / (fmax - fmin);
    };
    auto series = [&](auto get, double lo, double hi, const QPen &pen) {
        QPainterPath path;
        for (int i = 0; i < pts.size(); ++i) {
            const double y = plot.bottom()
                - plot.height() * (get(pts[i]) - lo) / (hi - lo) * 0.92;
            const double x = xAt(pts[i].freqHz);
            if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
        }
        p.setPen(pen);
        p.drawPath(path);
    };
    series([](const FeedSweepPoint &q) { return q.rin; }, zmin, zmax,
           QPen(accent, 2));
    series([](const FeedSweepPoint &q) { return q.xin; }, zmin, zmax,
           QPen(accent, 2, Qt::DashLine));
    series([](const FeedSweepPoint &q) { return q.refDb; }, rmin, rmax,
           QPen(QColor("#888888"), 2));

    p.setPen(accent);
    p.drawText(QPointF(plot.right() - 190, plot.top() + 16), "Rin");
    p.drawText(QPointF(plot.right() - 150, plot.top() + 16), "Xin(--)");
    p.setPen(QColor("#888888"));
    p.drawText(QPointF(plot.right() - 80, plot.top() + 16), "Ref[dB]");
    p.setPen(palette().text().color());
    p.drawText(QPointF(plot.left(), plot.bottom() + 16),
        QStringLiteral("f: %1 … %2 Hz   Z: %3 … %4 Ω   Ref: %5 … %6 dB"
                       "   (feed #%7, Z0=%8Ω)")
            .arg(QString::number(fmin, 'g', 4),
                 QString::number(fmax, 'g', 4),
                 QString::number(zmin, 'g', 3),
                 QString::number(zmax, 'g', 3),
                 QString::number(rmin, 'g', 3),
                 QString::number(rmax, 'g', 3))
            .arg(s.feedIndex)
            .arg(s.z0));
}

// ── スミスチャート (Γ = (Z−Z0)/(Z+Z0) の軌跡) ──────────────────────────────
// 素データは給電点特性と同じ <kernel>.log の給電点表。Γ・S11・VSWR の式と
// 目盛円の幾何は src/em/Reflection (Qt 非依存・selftest 済み) にある。
void PlotPanel::paintSmith(QPainter &p, const QRectF &plot,
                           const QColor &accent)
{
    p.drawText(QPointF(plot.left(), plot.top() - 8), I18n::tr("pp_smith"));
    const FeedSweep &s = m_sweeps.first();
    const QVector<FeedSweepPoint> &pts = s.points;
    if (pts.isEmpty()) return;

    // 右側は読み取り値の欄に使い、左側の正方形にチャートを描く
    const qreal readout = qMin<qreal>(260.0, plot.width() * 0.42);
    const qreal side = qMin(plot.width() - readout - 12.0, plot.height()) - 8.0;
    if (side < 40.0) return;                  // 小さすぎるときは描かない
    const QPointF c(plot.left() + 6.0 + side / 2.0,
                    plot.top() + (plot.height() - side) / 2.0 + side / 2.0);
    const qreal R = side / 2.0;
    auto at = [&](double gre, double gim) {   // Γ → 画面座標 (虚部は上向き)
        return QPointF(c.x() + gre * R, c.y() - gim * R);
    };
    const QRectF unit(c.x() - R, c.y() - R, 2 * R, 2 * R);

    // ── 目盛 (単位円の内側だけ) — 円弧のはみ出しはクリップで落とす ────────
    // 目盛値は市販のスミスチャートに合わせた 2 段階。主目盛 (太め・ラベル
    // 付き) と副目盛 (細め) を分けないと、線を増やしたときに軌跡が埋もれる。
    // 色は palette().midlight() ではなく **文字色 + α** から作る。midlight は
    // 明色テーマで #cacaca (地色 #fafafa との差が僅か) しかなく、チャートを
    // 小さく描いたときに目盛が消えて「線が無い」ように見える。文字色基準なら
    // 明暗どちらのテーマでも同じ濃さの差が出る。
    static const double kMajor[] = { 0.2, 0.5, 1.0, 2.0, 5.0 };
    // 副目盛は r と x で別にする。等リアクタンス円弧は Γ = +1 へ集まるので、
    // x の大きいものまで引くと右端が真っ黒な扇になって軌跡が読めなくなる
    // (等抵抗円は大きい r ほど右端の小円になるので詰まり方が緩い)
    static const double kMinorR[] = { 0.1, 0.3, 0.4, 0.6, 0.8,
                                      1.5, 3.0, 4.0, 10.0, 20.0 };
    static const double kMinorX[] = { 0.1, 0.3, 0.4, 0.6, 0.8,
                                      1.5, 3.0, 4.0 };
    QColor gMinor = palette().text().color(); gMinor.setAlpha(50);
    QColor gMajor = palette().text().color(); gMajor.setAlpha(105);

    // ── どの目盛を描くか (インピーダンス / アドミタンス / 両方) ────────────
    // アドミタンス面は Γ_Y = −Γ_Z、つまり**チャートを中心まわりに 180° 回した
    // もの**。円の中心を反転するだけで同じ式が使える (半径は変わらない)。
    const int gridMode = m_smithGrid ? m_smithGrid->currentIndex() : 0;
    const bool showZ = (gridMode != 1);
    const bool showY = (gridMode != 0);
    // Z だけ (既定) のときは従来どおり無彩色。Y を出すときは見分けが要るので
    // 暖色 (Z) / 寒色 (Y) に分ける。市販のイミッタンスチャートと同じ配色で、
    // 明暗どちらのテーマでも読める濃さにしてある。
    QColor zMinor = gMinor, zMajor = gMajor;
    QColor yMinor(60, 110, 200), yMajor(60, 110, 200);
    if (gridMode != 0) {
        zMinor = QColor(200, 70, 70);  zMinor.setAlpha(70);
        zMajor = QColor(200, 70, 70);  zMajor.setAlpha(150);
        yMinor.setAlpha(70);
        yMajor.setAlpha(150);
    }

    QPainterPath clip;
    clip.addEllipse(unit);
    p.save();
    p.setClipPath(clip);
    // 等抵抗円 (r 一定) は Γ = +1 で、等リアクタンス円弧 (x 一定) も Γ = +1 で
    // 互いに接する。副目盛 → 主目盛の順に描いて主目盛を上に出す。
    // mirror = true でアドミタンス側 (Γ → −Γ)。
    auto arc = [&](const em::SmithCircle &g, bool mirror) {
        if (!g.valid) return;
        const double gx = mirror ? -g.cx : g.cx;
        const double gy = mirror ? -g.cy : g.cy;
        p.drawEllipse(QPointF(c.x() + gx * R, c.y() - gy * R),
                      g.radius * R, g.radius * R);
    };
    auto drawGrid = [&](bool mirror, const QColor &minor, const QColor &major) {
        for (int pass = 0; pass < 2; ++pass) {
            p.setPen(QPen(pass ? major : minor, 1));
            const double *rv = pass ? kMajor : kMinorR;
            const int nr = pass ? int(sizeof(kMajor) / sizeof(*kMajor))
                                : int(sizeof(kMinorR) / sizeof(*kMinorR));
            for (int i = 0; i < nr; ++i)
                arc(em::constantResistanceCircle(rv[i]), mirror);
            const double *xv = pass ? kMajor : kMinorX;
            const int nx = pass ? int(sizeof(kMajor) / sizeof(*kMajor))
                                : int(sizeof(kMinorX) / sizeof(*kMinorX));
            for (int i = 0; i < nx; ++i)
                for (double sgn : { 1.0, -1.0 })
                    arc(em::constantReactanceCircle(sgn * xv[i]), mirror);
        }
    };
    if (showZ) drawGrid(false, zMinor, zMajor);
    if (showY) drawGrid(true,  yMinor, yMajor);
    p.setPen(QPen(showZ ? zMajor : yMajor, 1));
    p.drawLine(at(-1.0, 0.0), at(1.0, 0.0));  // 実軸 (x = 0 かつ b = 0)
    p.restore();

    // ── 主目盛のラベル ────────────────────────────────────────────────────
    // 数値が無いと「線がある」だけで読み取れない。r は実軸上 (Γ = (r−1)/(r+1))、
    // x は単位円との交点 (r = 0 のとき Γ = ((x²−1) + 2jx)/(1 + x²)) の少し外側。
    // 正規化値なので Z0 倍すると Ω になる旨は読み取り欄の Z0 表記で分かる。
    {
        QFont lf = p.font();
        const QFont keepLf = lf;
        lf.setPointSizeF(qMax(6.0, lf.pointSizeF() - 2.0));
        p.setFont(lf);
        const QFontMetricsF lm(lf);
        // mirror = アドミタンス側。両方出すときは実軸上のラベル (r と g) が
        // 同じ位置に来て重なるので、Z を軸の下・Y を軸の上へ振り分ける。
        auto labels = [&](bool mirror, const QColor &col, double axisDy) {
            p.setPen(col);
            const double sg = mirror ? -1.0 : 1.0;
            for (double r : kMajor) {
                const QPointF q = at(sg * (r - 1.0) / (r + 1.0), 0.0);
                const QString t = QString::number(r, 'g', 2);
                p.drawText(QPointF(q.x() - lm.horizontalAdvance(t) / 2.0,
                                   q.y() + axisDy), t);
            }
            for (double x : kMajor) {
                for (double sgn : { 1.0, -1.0 }) {
                    const double xv = sgn * x;
                    const double den = 1.0 + xv * xv;
                    const double gre = (xv * xv - 1.0) / den;
                    const double gim = 2.0 * xv / den;
                    // 円の**内側**へ 13 px 入れる。外へ出すと右側の読み取り欄
                    // (readout) と重なる幅のときがある (side は幅で決まるため)
                    const double k = 1.0 - 13.0 / R;
                    const QPointF q = at(sg * gre * k, sg * gim * k);
                    const QString t = (sgn > 0 ? QStringLiteral("j")
                                               : QStringLiteral("−j"))
                                      + QString::number(x, 'g', 2);
                    p.drawText(QPointF(q.x() - lm.horizontalAdvance(t) / 2.0,
                                       q.y() + lm.height() / 3.0), t);
                }
            }
        };
        // ラベルは**不透明**にする。目盛線と同じ半透明色を使うと、線の上に
        // 重なったときに読めない (目盛線は薄くてよいが数字は読めないと困る)。
        const QColor zLab = (gridMode == 0) ? palette().mid().color()
                                            : QColor(170, 40, 40);
        const QColor yLab = QColor(40, 80, 170);
        if (showZ) labels(false, zLab, showY ? lm.height() : lm.height());
        if (showY) labels(true,  yLab, showZ ? -4.0 : lm.height());
        p.setFont(keepLf);
    }

    // 単位円 (|Γ| = 1) と中心 (整合点 Z = Z0)
    p.setPen(QPen(palette().mid().color(), 1));
    p.drawEllipse(unit);
    p.drawLine(QPointF(c.x() - 3, c.y()), QPointF(c.x() + 3, c.y()));
    p.drawLine(QPointF(c.x(), c.y() - 3), QPointF(c.x(), c.y() + 3));

    // Γ の軌跡 (周波数の昇順)。最良整合点 (|Γ| 最小) を控えておく
    QPainterPath locus;
    bool started = false;
    int best = -1;
    double bestMag = 1e300;
    QPointF firstPt, lastPt;
    for (int i = 0; i < pts.size(); ++i) {
        const em::Reflection r = em::reflectionFromZ(pts[i].rin, pts[i].xin,
                                                     s.z0);
        if (!r.valid) continue;
        const QPointF q = at(r.gammaRe, r.gammaIm);
        if (!started) { locus.moveTo(q); firstPt = q; started = true; }
        else locus.lineTo(q);
        lastPt = q;
        if (r.magnitude < bestMag) { bestMag = r.magnitude; best = i; }
    }
    if (!started) return;
    // アドミタンス目盛を出すと目盛線が青系になり、accent (ドメイン色) の軌跡と
    // 見分けにくい。下に地色の縁取りを敷いてから描く (色は変えずに浮かせる)。
    if (showY) {
        QPen halo(palette().base().color(), 5);
        halo.setCapStyle(Qt::RoundCap);
        halo.setJoinStyle(Qt::RoundJoin);
        p.setPen(halo);
        p.drawPath(locus);
    }
    p.setPen(QPen(accent, 2));
    p.drawPath(locus);
    // 始点 (○) と終点 (●) — 掃引の向きが分かるように区別する
    p.setBrush(Qt::NoBrush);
    p.drawEllipse(firstPt, 4.0, 4.0);
    p.setBrush(accent);
    p.drawEllipse(lastPt, 3.5, 3.5);
    p.setBrush(Qt::NoBrush);

    // 読み取り値
    const qreal tx = plot.right() - readout + 6.0;
    qreal ty = plot.top() + 14.0;
    auto line = [&](const QString &t) {
        p.drawText(QPointF(tx, ty), t);
        ty += 16.0;
    };
    p.setPen(palette().text().color());
    line(QStringLiteral("feed #%1   Z0 = %2 Ω").arg(s.feedIndex)
             .arg(QString::number(s.z0, 'g', 4)));
    line(I18n::tr("pp_smith_range")
             .arg(QString::number(pts.first().freqHz, 'g', 4),
                  QString::number(pts.last().freqHz, 'g', 4))
             .arg(pts.size()));
    ty += 4.0;
    if (best >= 0) {
        const em::Reflection r =
            em::reflectionFromZ(pts[best].rin, pts[best].xin, s.z0);
        p.setPen(accent);
        line(I18n::tr("pp_smith_best")
                 .arg(QString::number(pts[best].freqHz, 'g', 5)));
        p.setPen(palette().text().color());
        line(QStringLiteral("  Z = %1 %2 j%3 Ω")
                 .arg(QString::number(pts[best].rin, 'f', 2),
                      pts[best].xin < 0 ? QStringLiteral("−")
                                        : QStringLiteral("+"),
                      QString::number(std::fabs(pts[best].xin), 'f', 2)));
        // アドミタンス目盛を出しているときは Y も数値で添える (並列素子の
        // 検討では G / B を直接読みたい)。Y = 1/Z なので Z = 0 では出さない。
        if (showY) {
            const double rr = pts[best].rin, xx = pts[best].xin;
            const double den = rr * rr + xx * xx;
            if (den > 0.0) {
                const double gS = rr / den, bS = -xx / den;
                line(QStringLiteral("  Y = %1 %2 j%3 mS")
                         .arg(QString::number(gS * 1e3, 'f', 3),
                              bS < 0 ? QStringLiteral("−") : QStringLiteral("+"),
                              QString::number(std::fabs(bS) * 1e3, 'f', 3)));
            }
        }
        line(QStringLiteral("  |Γ| = %1  ∠%2°")
                 .arg(QString::number(r.magnitude, 'f', 4),
                      QString::number(r.phaseDeg, 'f', 1)));
        // ∞ は数値にせずそのまま出す (丸めた有限値を出さない)
        line(QStringLiteral("  S11 = %1 dB")
                 .arg(std::isfinite(r.s11Db)
                          ? QString::number(r.s11Db, 'f', 2)
                          : I18n::tr("pp_smith_perfect")));
        line(QStringLiteral("  VSWR = %1")
                 .arg(std::isfinite(r.vswr) ? QString::number(r.vswr, 'f', 3)
                                            : I18n::tr("pp_smith_total")));
    }
    ty += 4.0;
    p.setPen(palette().mid().color());
    line(I18n::tr("pp_smith_marks"));
    line(I18n::tr("pp_smith_norm").arg(QString::number(s.z0, 'g', 4)));
    // 2 色を出しているときだけ、どちらがどちらかを添える
    if (showZ && showY) line(I18n::tr("pp_smith_grid_legend"));

    // 1 給電点 = 1 ポートである旨 (S21 が無いことの説明)
    QFont f = p.font();
    const QFont keep = f;
    f.setPointSizeF(qMax(6.0, f.pointSizeF() - 1.0));
    p.setFont(f);
    p.setPen(palette().mid().color());
    p.drawText(QRectF(plot.left(), plot.bottom() + 2, plot.width(), 30),
               Qt::AlignLeft | Qt::TextWordWrap, I18n::tr("pp_smith_note"));
    p.setFont(keep);
}

// ── 遠方界パターン (面ごとの E-abs[dB]) ─────────────────────────────────────
void PlotPanel::paintFarPattern(QPainter &p, const QRectF &plot,
                                const QColor &accent)
{
    p.drawText(QPointF(plot.left(), plot.top() - 8),
               I18n::tr("pp_farpattern"));
    double dbMax = -1e300;
    for (const FarPattern &pat : m_patterns)
        for (double v : pat.eAbsDb) dbMax = std::max(dbMax, v);
    if (dbMax < -1e299) return;
    // -240 dB のヌル床で潰れないよう表示レンジは最大から 60 dB
    const double dbMin = dbMax - 60.0;

    const QColor colors[3] = { accent, QColor("#C08030"), QColor("#3C8CD0") };
    int ci = 0;
    double legendX = plot.right() - 240;
    for (const FarPattern &pat : m_patterns) {
        const QColor c = colors[ci % 3];
        QPainterPath path;
        for (int i = 0; i < pat.deg.size(); ++i) {
            const double x = plot.left()
                + plot.width() * pat.deg[i] / 360.0;
            const double v =
                std::max(dbMin, std::min(dbMax, pat.eAbsDb[i]));
            const double y = plot.bottom()
                - plot.height() * (v - dbMin) / (dbMax - dbMin) * 0.92;
            if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
        }
        p.setPen(QPen(c, 2));
        p.drawPath(path);
        p.drawText(QPointF(legendX, plot.top() + 16), pat.plane);
        legendX += 80;
        ++ci;
    }
    p.setPen(palette().text().color());
    p.drawText(QPointF(plot.left(), plot.bottom() + 16),
        QStringLiteral("deg: 0 … 360   E-abs: %1 … %2 dB   f=%3 Hz")
            .arg(QString::number(dbMin, 'f', 0),
                 QString::number(dbMax, 'f', 1),
                 QString::number(m_patterns.first().freqHz, 'g', 4)));
}

// ── ofd_post のテキスト表をそのまま描く (ev2d / ev3d を介さない経路) ────────
//
// 列の意味はカーネルが決めたものなので、GUI は解釈を足さずに列名を凡例に
// 出すだけにする。単位の違う列 (V[V] と I[A]、E-abs[dB] と degree など) が
// 同じ表に並ぶので、**縦軸は列ごとに自分の最小最大へ正規化**して重ねる。
// 共通の縦軸に押し込むと桁の小さい列が潰れて「出ていない」ように見える。
// 各列のレンジは凡例に数値で書くので、読み取りに必要な情報は失われない。
// 周波数を読みやすい単位で書く (Hz / kHz / MHz / GHz)
static QString freqLabel(double hz)
{
    const double a = std::fabs(hz);
    if (a >= 1e9) return QString::number(hz / 1e9, 'g', 4) + QStringLiteral(" GHz");
    if (a >= 1e6) return QString::number(hz / 1e6, 'g', 4) + QStringLiteral(" MHz");
    if (a >= 1e3) return QString::number(hz / 1e3, 'g', 4) + QStringLiteral(" kHz");
    return QString::number(hz, 'g', 4) + QStringLiteral(" Hz");
}

// 時間波形の表を窓関数つきスペクトルとして描く。
// 縦軸は最大 0 dB の相対値 (校正が無いので絶対値は出さない)。
void PlotPanel::paintPostSpectrum(QPainter &p, const QRectF &plot,
                                  const PostTable &t)
{
    const std::vector<double> tv(t.x.begin(), t.x.end());
    const std::vector<audioedit::WindowInfo> &infos = audioedit::windowInfos();
    const int wi = qBound(0, m_winSel->currentIndex(), int(infos.size()) - 1);
    const audioedit::WindowKind win = infos[std::size_t(wi)].kind;
    const wavespec::Apodization apod =
        static_cast<wavespec::Apodization>(qBound(0, m_apodSel->currentIndex(), 3));

    // 全列を変換してから描く (共通の周波数軸を使う)
    QVector<wavespec::Result> specs;
    double fmax = 0.0;
    for (int c = 0; c < t.y.size(); ++c) {
        const std::vector<double> yv(t.y[c].begin(), t.y[c].end());
        const wavespec::Result r =
            wavespec::waveformSpectrum(tv, yv, win, apod, 0.1);
        specs.push_back(r);
        if (r.valid) fmax = std::max(fmax, r.freqHz.back());
    }
    bool any = false;
    for (const wavespec::Result &r : specs) any = any || r.valid;
    if (!any || fmax <= 0.0) {
        p.drawText(plot, Qt::AlignCenter, I18n::tr("pp_spec_nodata"));
        return;
    }

    QString head = I18n::tr("pp_spec_title").arg(t.sourceFile);
    if (!t.title.isEmpty()) head += QStringLiteral("  ") + t.title;
    p.drawText(QPointF(plot.left(), plot.top() - 8), head);

    const double dbLo = -80.0, dbHi = 3.0;
    auto toX = [&](double f) { return plot.left() + plot.width() * f / fmax; };
    auto toY = [&](double db) {
        const double v = qBound(dbLo, db, dbHi);
        return plot.bottom() - plot.height() * (v - dbLo) / (dbHi - dbLo);
    };

    // 目盛 (縦: 20 dB ごと)
    p.setPen(QPen(QColor(0, 0, 0, 40), 1, Qt::DotLine));
    for (double db = dbHi - 20.0; db > dbLo; db -= 20.0)
        p.drawLine(QPointF(plot.left(), toY(db)), QPointF(plot.right(), toY(db)));

    const QColor colors[6] = { QColor("#C42B1C"), QColor("#0078D4"),
                               QColor("#2E8B57"), QColor("#C08030"),
                               QColor("#8A2BE2"), QColor("#008080") };
    qreal legendY = plot.top() + 16;
    for (int c = 0; c < specs.size(); ++c) {
        const wavespec::Result &r = specs[c];
        if (!r.valid) continue;
        const QColor cc = colors[c % 6];
        p.setPen(QPen(cc, 2));
        QPainterPath path;
        // 画素より点が多いときは 1 画素ごとの最大値を使う
        // (スペクトルの山を間引きで消さない)
        const int px = qMax(1, int(plot.width()));
        const int n = int(r.db.size());
        int i = 0;
        bool first = true;
        for (int b = 0; b < px && i < n; ++b) {
            const int end = qMax(i + 1, int(qint64(n) * (b + 1) / px));
            double best = -1e300;
            for (int k = i; k < end && k < n; ++k) best = std::max(best, r.db[std::size_t(k)]);
            const double x = plot.left() + plot.width() * b / double(px);
            const QPointF pt(x, toY(best));
            if (first) { path.moveTo(pt); first = false; }
            else path.lineTo(pt);
            i = end;
        }
        p.drawPath(path);
        // 凡例 + ピーク周波数
        p.setPen(cc);
        QString name = (c < t.yNames.size()) ? t.yNames[c]
                                             : QStringLiteral("y%1").arg(c + 1);
        if (r.hasPeak)
            name += QStringLiteral("  (peak ") + freqLabel(r.peakFreqHz)
                    + QStringLiteral(")");
        p.drawText(QPointF(plot.left() + 8, legendY), name);
        legendY += 14;
    }

    // 軸ラベル: 周波数範囲と、窓の効き具合 (ENBW) を出す
    p.setPen(palette().text().color());
    p.drawText(QPointF(plot.left(), plot.bottom() + 16),
               QStringLiteral("0 … %1").arg(freqLabel(fmax)));
    const wavespec::Result *ref = nullptr;
    for (const wavespec::Result &r : specs) if (r.valid) { ref = &r; break; }
    if (ref) {
        const QString info =
            I18n::tr("pp_spec_info")
                .arg(QString::number(ref->nUsed), QString::number(ref->nFft),
                     freqLabel(ref->dfHz),
                     QString::number(ref->enbwBins, 'f', 2));
        p.drawText(QPointF(plot.left(), plot.bottom() + 30), info);
    }
    // 読み込み時に間引いていたら、標本化周波数 (= ナイキスト) がその分
    // 下がっていることを言う。黙って折り返した結果を見せない
    if (t.decimated()) {
        p.setPen(QColor("#B45309"));
        p.drawText(QPointF(plot.left(), plot.bottom() + 44),
                   I18n::tr("pp_spec_decimated")
                       .arg(QString::number(t.totalRows),
                            QString::number(t.x.size()),
                            freqLabel(fmax)));
    }
}

// 選択中の表の x 列が時間か。ofd_post は "time[sec]" と書く (feed.log /
// point.log)。周波数掃引の表 (far0d.log 等) は "frequency[Hz]"。
bool PlotPanel::currentTableIsTime() const
{
    if (m_tables.isEmpty() || !m_tableSel) return false;
    const int idx = qBound(0, m_tableSel->currentIndex(),
                           int(m_tables.size()) - 1);
    const PostTable &t = m_tables[idx];
    if (!t.isValid() || t.x.size() < 8) return false;
    const QString x = t.xName.toLower();
    return x.contains(QStringLiteral("time")) || x.contains(QStringLiteral("[sec]"));
}

bool PlotPanel::spectrumActive() const
{
    return m_spectrum && m_spectrum->isChecked() && currentTableIsTime();
}

void PlotPanel::paintPostTable(QPainter &p, const QRectF &plot)
{
    const int idx = qBound(0, m_tableSel->currentIndex(),
                           int(m_tables.size()) - 1);
    const PostTable &t = m_tables[idx];
    if (!t.isValid()) return;

    // ── 時間波形 → スペクトル ────────────────────────────────────────────
    if (spectrumActive()) {
        paintPostSpectrum(p, plot, t);
        return;
    }

    QString head = I18n::tr("pp_post_title").arg(t.sourceFile);
    if (!t.title.isEmpty()) head += QStringLiteral("  ") + t.title;
    if (!t.fixed.isEmpty()) head += QStringLiteral("  [") + t.fixed
                                  + QStringLiteral("]");
    p.drawText(QPointF(plot.left(), plot.top() - 8), head);

    double xmin = t.x.first(), xmax = t.x.first();
    for (double v : t.x) { xmin = std::min(xmin, v); xmax = std::max(xmax, v); }
    if (xmax <= xmin) xmax = xmin + 1.0;

    const bool logY = m_logY->isChecked();
    const QColor colors[6] = { QColor("#C42B1C"), QColor("#0078D4"),
                               QColor("#2E8B57"), QColor("#C08030"),
                               QColor("#8A2BE2"), QColor("#008080") };
    qreal legendY = plot.top() + 16;
    for (int c = 0; c < t.y.size(); ++c) {
        const QVector<double> &col = t.y[c];
        // 対数軸は正の値だけ (0 や負を含む列は線形のまま — 落とさない)
        bool allPositive = true;
        for (double v : col) if (v <= 0) { allPositive = false; break; }
        const bool lg = logY && allPositive;

        double lo = 1e300, hi = -1e300;
        for (double v : col) {
            const double w = lg ? std::log10(v) : v;
            lo = std::min(lo, w); hi = std::max(hi, w);
        }
        if (hi <= lo) hi = lo + 1.0;

        const QColor cc = colors[c % 6];
        p.setPen(QPen(cc, 2));
        auto toY = [&](double v) {
            const double w = lg ? std::log10(v) : v;
            return plot.bottom() - plot.height() * (w - lo) / (hi - lo) * 0.92;
        };
        if (col.size() > int(plot.width())) {
            // 点数が横方向の画素数より多い: 1 画素ごとの最小/最大を縦線で描く。
            // 単純に間引くと振動波形の山谷が消えて「小さくなった」ように
            // 見えるので、包絡線として正しく残す
            const int px = qMax(1, int(plot.width()));
            int i = 0;
            for (int b = 0; b < px; ++b) {
                const int end = int(qint64(col.size()) * (b + 1) / px);
                if (end <= i) continue;
                double vlo = col[i], vhi = col[i];
                for (int k = i; k < end; ++k) {
                    vlo = std::min(vlo, col[k]);
                    vhi = std::max(vhi, col[k]);
                }
                const double x = plot.left() + plot.width() * b / double(px);
                p.drawLine(QPointF(x, toY(vlo)), QPointF(x, toY(vhi)));
                i = end;
            }
        } else {
            QPainterPath path;
            for (int i = 0; i < col.size(); ++i) {
                const double x = plot.left()
                    + plot.width() * (t.x[i] - xmin) / (xmax - xmin);
                if (i == 0) path.moveTo(x, toY(col[i]));
                else        path.lineTo(x, toY(col[i]));
            }
            p.drawPath(path);
        }
        p.drawText(QPointF(plot.right() - 250, legendY),
                   QStringLiteral("%1: %2 … %3%4")
                       .arg(t.yNames.value(c))
                       .arg(QString::number(lg ? std::pow(10.0, lo) : lo,
                                            'g', 4))
                       .arg(QString::number(lg ? std::pow(10.0, hi) : hi,
                                            'g', 4))
                       .arg(lg ? QStringLiteral(" (log)") : QString()));
        legendY += 15;
    }

    p.setPen(palette().text().color());
    QString axis = QStringLiteral("%1: %2 … %3   (%4 点)")
                       .arg(t.xName,
                            QString::number(xmin, 'g', 4),
                            QString::number(xmax, 'g', 4))
                       .arg(t.x.size());
    // 読み込み時に間引いたなら黙って隠さない (元の行数を必ず出す)
    if (t.decimated())
        axis += QStringLiteral("  ") + I18n::tr("pp_post_decimated")
                                           .arg(t.totalRows).arg(t.x.size());
    p.drawText(QPointF(plot.left(), plot.bottom() + 16), axis);
    p.drawText(QPointF(plot.left(), plot.bottom() + 32),
               I18n::tr("pp_post_hint"));
}

void PlotPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.fillRect(rect(), palette().base());

    // モードボタン行 (子ウィジェット) の下から描く — タイトル文字が
    // ボタンと重ならないよう、ボタン行の実高さぶんプロットを下げる
    const int hdr = m_btnConv->geometry().bottom() + 6;
    const QRectF plot(56, hdr + 22, width() - 76, height() - hdr - 58);
    const qreal titleY = plot.top() - 8;
    const QColor accent(accentColor(m_domain));

    p.setPen(QPen(palette().mid().color(), 1));
    p.drawRect(plot);

    // grid — スミスチャートは自前の円目盛を持つので直交格子は描かない
    const bool smith = (m_mode == Smith && hasFreqChar());
    if (!smith) {
        p.setPen(QPen(palette().midlight().color(), 1, Qt::DotLine));
        for (int i = 1; i < 10; ++i) {
            const double x = plot.left() + plot.width() * i / 10.0;
            p.drawLine(QPointF(x, plot.top()), QPointF(x, plot.bottom()));
        }
        for (int i = 1; i < 5; ++i) {
            const double y = plot.top() + plot.height() * i / 5.0;
            p.drawLine(QPointF(plot.left(), y), QPointF(plot.right(), y));
        }
    }

    p.setPen(palette().text().color());

    if (m_mode == FreqChar && hasFreqChar()) {
        paintFreqChar(p, plot, accent);
        return;
    }
    if (smith) {
        paintSmith(p, plot, accent);
        return;
    }
    if (m_mode == Pattern && hasFarPattern()) {
        paintFarPattern(p, plot, accent);
        return;
    }
    if (m_mode == PostLog && hasPostTables()) {
        paintPostTable(p, plot);
        return;
    }

    if (m_mode == Waveform) {
        p.drawText(QPointF(plot.left(), titleY), I18n::tr("pp_waveform"));

        // gaussian pulse exactly as the kernel computes it:
        //   v(t) = exp(-((t - 4σ)/σ)²·π) 系の正規化パルス。
        //   Tw (pulsewidth) 未指定時はカーネル既定 (周波数帯域から自動)。
        const GeneralOpts &g = m_project->general();
        double dt = g.dt > 0 ? g.dt : m_project->courantDt();
        if (dt <= 0) dt = 1e-12;
        const double tw = g.tw > 0 ? g.tw
                          : (g.f1max > 0 ? 1.27 / g.f1max : 100 * dt);
        const int N = qMax(64, qMin(2048, int(4 * tw / dt)));

        QPainterPath path;
        for (int i = 0; i <= N; ++i) {
            const double t = 4.0 * tw * i / N;
            const double arg = (t - 2.0 * tw) / (tw / 2.0);
            const double v = std::exp(-arg * arg);
            const double x = plot.left() + plot.width() * i / double(N);
            const double y = plot.bottom() - plot.height() * v * 0.92;
            if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
        }
        p.setPen(QPen(accent, 2));
        p.drawPath(path);

        p.setPen(palette().text().color());
        p.drawText(QPointF(plot.left(), plot.bottom() + 16),
                   QStringLiteral("t: 0 … %1 s   (Δt=%2 s, Tw=%3 s)")
                       .arg(QString::number(4 * tw, 'g', 3),
                            QString::number(dt, 'g', 3),
                            QString::number(tw, 'g', 3)));

        // 室内音響では「スピーカー = 音声ファイルの波形」ではないことを明示
        if (m_domain == Domain::Acoustic) {
            QFont f = p.font();
            const QFont keep = f;
            // QSS 適用時はポイントではなくピクセル指定のことがある
            if (f.pointSizeF() > 0)
                f.setPointSizeF(f.pointSizeF() * 0.85);
            else if (f.pixelSize() > 0)
                f.setPixelSize(qMax(1, int(f.pixelSize() * 0.85)));
            p.setFont(f);
            QRectF noteRect(plot.left() + 8, plot.top() + 6,
                            plot.width() - 16, 60);
            p.drawText(noteRect, Qt::TextWordWrap,
                       I18n::tr("ppb_wave_ac_note"));
            p.setFont(keep);
        }
    } else {
        p.drawText(QPointF(plot.left(), titleY), I18n::tr("pp_convergence"));

        // 室内音響: ⟨p⟩/⟨v⟩ は ofd (電磁 FDTD) の波動アナロジー表示で、
        // 定量的な音響量ではないことを明示する (ADR-0004 — 絶対規則 5)。
        // データ有無に関わらず描く (実行前でも何が得られるかを示す)。
        if (m_domain == Domain::Acoustic) {
            QFont f = p.font();
            const QFont keep = f;
            // QSS 適用時はポイントではなくピクセル指定のことがある
            if (f.pointSizeF() > 0)
                f.setPointSizeF(f.pointSizeF() * 0.85);
            else if (f.pixelSize() > 0)
                f.setPixelSize(qMax(1, int(f.pixelSize() * 0.85)));
            p.setFont(f);
            QRectF noteRect(plot.left() + 8, plot.top() + 6,
                            plot.width() - 16, 60);
            p.drawText(noteRect, Qt::TextWordWrap,
                       I18n::tr("ppb_conv_ac_note"));
            p.setFont(keep);
        }
        if (m_steps.isEmpty()) {
            p.drawText(plot, Qt::AlignCenter,
                       QStringLiteral("no data — run the solver"));
            return;
        }

        double vmax = 1e-300;
        for (double v : m_eAvg) vmax = std::max(vmax, v);
        for (double v : m_hAvg) vmax = std::max(vmax, v);
        const int smax = qMax(1, m_steps.last());

        auto drawSeries = [&](const QVector<double> &v, const QColor &c) {
            QPainterPath path;
            for (int i = 0; i < v.size(); ++i) {
                const double x = plot.left() + plot.width() * m_steps[i] / double(smax);
                const double y = plot.bottom() - plot.height() * (v[i] / vmax) * 0.92;
                if (i == 0) path.moveTo(x, y); else path.lineTo(x, y);
            }
            p.setPen(QPen(c, 2));
            p.drawPath(path);
        };
        drawSeries(m_eAvg, accent);
        drawSeries(m_hAvg, QColor("#888888"));

        // 凡例: 音響/水中は音圧/粒子速度 (p/v)、それ以外は電磁界 (E/H)
        const bool acoustic = (m_domain == Domain::Acoustic
                               || m_domain == Domain::Underwater);
        p.setPen(accent);
        p.drawText(QPointF(plot.right() - 110, plot.top() + 16),
                   acoustic ? QStringLiteral("⟨p⟩") : QStringLiteral("⟨E⟩"));
        p.setPen(QColor("#888888"));
        p.drawText(QPointF(plot.right() - 70, plot.top() + 16),
                   acoustic ? QStringLiteral("⟨v⟩") : QStringLiteral("⟨H⟩"));
        p.setPen(palette().text().color());
        p.drawText(QPointF(plot.left(), plot.bottom() + 16),
                   QStringLiteral("step: 0 … %1").arg(smax));
    }
}
