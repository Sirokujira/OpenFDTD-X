// MetaDesignPanel.cpp
#include "MetaDesignPanel.h"
#include "../I18n.h"
#include "../core/Project.h"
#include "../io/GdsIO.h"
#include "../io/RcwaEfficiency.h"
#include "../widgets/MiniPlot.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QVBoxLayout>

#include <cmath>

using namespace ofd;

namespace {

void registerStrings()
{
    static bool done = false;
    if (done) return;
    done = true;
    I18n::reg("mdg_title", "位相設計 (場所ごとの寸法の割り当て)",
              "Phase design (size assignment by position)");
    I18n::reg("mdg_hint",
              "上で選んだ位相設計の種類と、計算済みの位相ライブラリ (表示中の波長・偏波) を"
              "使い、円形開口の各格子点に寸法を割り当てます。レンズの焦点距離と偏向の角度は"
              "出射側 (最後の層) の媒質の中での値です。効率は、各点を同じ構造が並ぶ周期配列で"
              "代用した見積りです。偏向は 1 周期分を orcwa で厳密に解いて確かめられます。",
              "Uses the phase design type selected above and the computed phase library (shown "
              "wavelength and polarization) to assign a size to each lattice point in a "
              "circular aperture. The focal length and steering angle are inside the exit "
              "medium (last layer). The efficiency is an estimate that treats each point as a "
              "uniform periodic array. For steering, one period can be checked rigorously "
              "with orcwa.");
    I18n::reg("mdg_aperture", "開口の直径", "Aperture diameter");
    I18n::reg("mdg_focal", "焦点距離", "Focal length");
    I18n::reg("mdg_angle", "偏向角 (負 = −x 側)", "Steering angle (negative = −x)");
    I18n::reg("mdg_charge", "トポロジカルチャージ ℓ", "Topological charge ℓ");
    I18n::reg("mdg_run", "寸法を割り当て", "Assign sizes");
    I18n::reg("mdg_csv", "配置 CSV", "Layout CSV");
    I18n::reg("mdg_gds", "配置 GDS", "Layout GDS");
    I18n::reg("mdg_verify", "偏向を orcwa で検証", "Check steering with orcwa");
    I18n::reg("mdg_stop", "検証を中止", "Stop the check");
    I18n::reg("mdg_need_lib", "先に位相ライブラリを計算してください",
              "Compute the phase library first");
    I18n::reg("mdg_need_normal",
              "斜め入射のライブラリからは設計できません。入射角 θ を 0 にして計算し直して"
              "ください。",
              "A library computed at oblique incidence cannot be used. Set the incidence angle "
              "θ to 0 and recompute it.");
    I18n::reg("mdg_need_exit",
              "出射側 (最後の層) の屈折率を決められません。最後の層は ε > 0 で分散なしに"
              "してください。",
              "The index of the exit medium (last layer) cannot be determined. Use ε > 0 "
              "without dispersion in the last layer.");
    I18n::reg("mdg_err_spec",
              "値を確認してください (焦点距離 > 0、0 < |偏向角| < 90°、ℓ は 0 以外、開口は"
              "周期の 2 倍以上)",
              "Check the values (focal length > 0, 0 < |angle| < 90°, ℓ not 0, aperture at "
              "least two periods)");
    I18n::reg("mdg_err_many", "点が多すぎます (上限 %1 点)。開口を小さくしてください。",
              "Too many points (limit %1). Use a smaller aperture.");
    I18n::reg("mdg_err_sample",
              "隣の構造との位相差が 180° 以上になり、この周期では波面を作れません。周期を"
              "短くするか、焦点距離を長く・開口や角度を小さくしてください。",
              "Neighbouring structures would differ by 180° or more, so this period cannot "
              "form the wavefront. Use a shorter period, a longer focal length, or a smaller "
              "aperture or angle.");
    I18n::reg("mdg_err_cell",
              "この角度は検証できません (1 周期の構造が 3〜100 個の範囲外)",
              "This angle cannot be checked (one period must hold 3 to 100 structures)");
    I18n::reg("mdg_done",
              "%1 点に割り当てました (寸法 %2〜%3 nm)。効率の見積り %4 %、位相誤差 %5° (RMS)",
              "Assigned %1 points (sizes %2 to %3 nm). Estimated efficiency %4 %, phase error "
              "%5° RMS");
    I18n::reg("mdg_verifying", "検証中 — %1 個 × 1 周期、角度 %2°",
              "Checking — one period of %1 structures, angle %2°");
    I18n::reg("mdg_verified",
              "orcwa の結果: 角度 %1° (%2 次) への透過 %3 %、0 次 %4 %、反対側 %5 %、"
              "透過の合計 %6 % (見積り %7 %)",
              "orcwa result: %3 % transmitted to %1° (order %2), zero order %4 %, opposite "
              "order %5 %, total transmission %6 % (estimate %7 %)");
    I18n::reg("mdg_verify_fail", "検証の計算に失敗しました。計算コンソールのログを確認して"
              "ください。",
              "The check failed. See the log in the calculation console.");
    I18n::reg("mdg_verify_stop", "検証を中止しました", "Check stopped");
    I18n::reg("mdg_x", "x [µm]", "x [µm]");
    I18n::reg("mdg_phase", "位相 [°]", "Phase [deg]");
    I18n::reg("mdg_size", "寸法 [nm]", "Size [nm]");
    I18n::reg("mdg_plot",
              "中央の行 (y ≈ 0)。上: 目標位相 (破線) と選んだ寸法の位相 (点)、下: 寸法",
              "Center row (y ≈ 0). Top: target phase (dashed) and phase of the chosen sizes "
              "(dots). Bottom: size");
    I18n::reg("mdg_field_lens",
              "回折計算: 焦点のピーク強度は理想の %1 %、半値全幅 %2 µm (理想 %3 µm)、光軸上で"
              "最も強い位置 %4 µm (設計 %5 µm)",
              "Diffraction: peak at the focus %1 % of ideal, FWHM %2 µm (ideal %3 µm), "
              "brightest point on the axis %4 µm (designed %5 µm)");
    I18n::reg("mdg_focal_shift",
              "開口が小さい・焦点距離が長いレンズでは、回折のため最も強い位置が設計の焦点より"
              "レンズ側へずれます。",
              "With a small aperture or a long focal length, diffraction moves the brightest "
              "point from the designed focus toward the lens.");
    I18n::reg("mdg_field_steer",
              "回折計算: 最も強い方向 %1° (設計 %2°)、ピーク強度は理想の %3 %、半値全幅 %4°",
              "Diffraction: brightest direction %1° (designed %2°), peak %3 % of ideal, FWHM %4°");
    I18n::reg("mdg_field_vortex",
              "回折計算: 輪の最大強度は理想の %1 % (軸から %2°)、軸上の強度は輪の %3 %",
              "Diffraction: ring peak %1 % of ideal (%2° off axis), on-axis intensity %3 % of "
              "the ring");
    I18n::reg("mdg_field_note",
              "各点を点光源として足し合わせたスカラー回折です。偏光と隣の構造との結合は"
              "含みません。灰色の破線は理想 (透過率 1・位相誤差 0)。",
              "Scalar diffraction summing each site as a point source; polarization and "
              "coupling between neighbours are not included. Gray dashes: ideal (unit "
              "transmission, no phase error).");
    I18n::reg("mdg_intensity", "強度 (理想 = 1)", "Intensity (ideal = 1)");
    I18n::reg("mdg_angle_axis", "角度 [°]", "Angle [deg]");
    I18n::reg("mdg_z", "z [µm] (光軸上)", "z [µm] (on axis)");
    I18n::reg("mdg_wrote", "%1 に書き出しました", "Wrote %1");
}

double wrap360(double d) { return d - 360.0 * std::floor(d / 360.0); }

} // namespace

MetaDesignPanel::MetaDesignPanel(Project *project, QWidget *parent)
    : QWidget(parent), m_p(project)
{
    registerStrings();
    auto *v = new QVBoxLayout(this);
    v->setContentsMargins(0, 8, 0, 0);
    auto *title = new QLabel(I18n::tr("mdg_title"), this);
    QFont f = title->font();
    f.setBold(true);
    title->setFont(f);
    v->addWidget(title);
    auto *hint = new QLabel(I18n::tr("mdg_hint"), this);
    hint->setWordWrap(true);
    hint->setStyleSheet("font-size:11px; color:palette(mid);");
    v->addWidget(hint);

    auto field = [this, v](const char *key, QWidget *w, const QString &unit) {
        auto *box = new QWidget(this);
        auto *h = new QHBoxLayout(box);
        h->setContentsMargins(0, 0, 0, 0);
        h->addWidget(new QLabel(I18n::tr(key), box));
        w->setParent(box);
        w->setMaximumWidth(90);
        h->addWidget(w);
        h->addWidget(new QLabel(unit, box));
        h->addStretch(1);
        v->addWidget(box);
        return box;
    };
    m_aperture = new QLineEdit;
    m_focal = new QLineEdit;
    m_angle = new QLineEdit;
    m_charge = new QSpinBox;
    m_charge->setRange(-20, 20);
    field("mdg_aperture", m_aperture, QStringLiteral("µm"));
    m_focalRow = field("mdg_focal", m_focal, QStringLiteral("µm"));
    m_angleRow = field("mdg_angle", m_angle, QStringLiteral("°"));
    m_chargeRow = field("mdg_charge", m_charge, QString());

    auto *row = new QHBoxLayout;
    m_run = new QPushButton(I18n::tr("mdg_run"), this);
    m_run->setObjectName(QStringLiteral("metaDesignRun"));
    m_csv = new QPushButton(I18n::tr("mdg_csv"), this);
    m_gds = new QPushButton(I18n::tr("mdg_gds"), this);
    m_verify = new QPushButton(I18n::tr("mdg_verify"), this);
    m_verify->setObjectName(QStringLiteral("metaDesignVerify"));
    for (QPushButton *b : { m_run, m_csv, m_gds, m_verify }) row->addWidget(b);
    row->addStretch(1);
    v->addLayout(row);
    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("metaDesignStatus"));
    m_status->setWordWrap(true);
    v->addWidget(m_status);
    m_verifyStatus = new QLabel(this);
    m_verifyStatus->setObjectName(QStringLiteral("metaVerifyStatus"));
    m_verifyStatus->setWordWrap(true);
    v->addWidget(m_verifyStatus);
    m_phasePlot = new MiniPlot(this);
    m_phasePlot->setMinimumHeight(160);
    m_phasePlot->setYRange(0.0, 360.0);
    m_phasePlot->setToolTip(I18n::tr("mdg_plot"));
    m_sizePlot = new MiniPlot(this);
    m_sizePlot->setMinimumHeight(130);
    m_sizePlot->setToolTip(I18n::tr("mdg_plot"));
    v->addWidget(m_phasePlot);
    v->addWidget(m_sizePlot);
    m_fieldStatus = new QLabel(this);
    m_fieldStatus->setObjectName(QStringLiteral("metaFieldStatus"));
    m_fieldStatus->setWordWrap(true);
    v->addWidget(m_fieldStatus);
    m_fieldPlot = new MiniPlot(this);
    m_fieldPlot->setMinimumHeight(170);
    m_axialPlot = new MiniPlot(this);
    m_axialPlot->setMinimumHeight(140);
    v->addWidget(m_fieldPlot);
    v->addWidget(m_axialPlot);

    m_runner = new Runner(this);
    connect(m_runner, &Runner::logLine, this, &MetaDesignPanel::logLine);
    connect(m_runner, &Runner::finished, this, &MetaDesignPanel::onVerified);
    connect(m_run, &QPushButton::clicked, this, &MetaDesignPanel::compute);
    connect(m_csv, &QPushButton::clicked, this, &MetaDesignPanel::exportCsv);
    connect(m_gds, &QPushButton::clicked, this, &MetaDesignPanel::exportGds);
    connect(m_verify, &QPushButton::clicked, this, &MetaDesignPanel::verifyOrStop);
    for (QLineEdit *e : { m_aperture, m_focal, m_angle }) {
        connect(e, &QLineEdit::editingFinished, this, &MetaDesignPanel::edited);
        connect(e, &QLineEdit::textEdited, this, &MetaDesignPanel::invalidate);
    }
    connect(m_charge, &QSpinBox::valueChanged, this, [this] {
        invalidate();
        emit edited();
    });
    refresh();
    invalidate();
}

void MetaDesignPanel::setStatus(QLabel *l, const QString &text, bool bad)
{
    l->setStyleSheet(bad ? QStringLiteral("color: #C42B1C;") : QString());
    l->setText(text);
}

void MetaDesignPanel::apply()
{
    OpticalOpts &o = m_p->optical();
    o.metaAperture_um = m_aperture->text().toDouble();
    o.metaFocal_um = m_focal->text().toDouble();
    o.metaAngle_deg = m_angle->text().toDouble();
    o.metaCharge = m_charge->value();
}

void MetaDesignPanel::refresh()
{
    const OpticalOpts &o = m_p->optical();
    const QSignalBlocker b(m_charge);
    m_aperture->setText(QString::number(o.metaAperture_um, 'g', 8));
    m_focal->setText(QString::number(o.metaFocal_um, 'g', 8));
    m_angle->setText(QString::number(o.metaAngle_deg, 'g', 8));
    m_charge->setValue(o.metaCharge);
    setKind(o.metaPhase);
}

void MetaDesignPanel::setKind(int k)
{
    m_focalRow->setVisible(k == 0);
    m_angleRow->setVisible(k == 1);
    m_chargeRow->setVisible(k == 2);
    m_verify->setVisible(k == 1);
    if (k == m_kind) return;
    m_kind = k;
    invalidate();
}

void MetaDesignPanel::setLibrary(const MetaPhaseLibrary &lib, const MetaLibraryContext &ctx)
{
    m_lib = lib;
    m_ctx = ctx;
    invalidate();
}

void MetaDesignPanel::clearLibrary()
{
    setLibrary(MetaPhaseLibrary(), MetaLibraryContext());
}

void MetaDesignPanel::invalidate()
{
    if (m_runner->isRunning()) {
        m_discard = true;          // 古い条件の結果を新しい設計の横に出さない
        m_runner->stop();
    }
    m_design = MetaDesign();
    m_phasePlot->setVisible(false);
    m_sizePlot->setVisible(false);
    m_fieldStatus->setVisible(false);
    m_fieldPlot->setVisible(false);
    m_axialPlot->setVisible(false);
    setStatus(m_verifyStatus, QString(), false);
    QString why;
    if (!m_ctx.valid || m_lib.validCount() == 0) why = I18n::tr("mdg_need_lib");
    else if (m_ctx.theta_deg != 0.0)             why = I18n::tr("mdg_need_normal");
    else if (!(m_ctx.exitIndex > 0.0))           why = I18n::tr("mdg_need_exit");
    m_run->setEnabled(why.isEmpty());
    setStatus(m_status, why, false);
    updateButtons();
}

void MetaDesignPanel::updateButtons()
{
    const bool have = !m_design.sites.isEmpty();
    m_csv->setEnabled(have);
    m_gds->setEnabled(have);
    m_verify->setEnabled(have || m_runner->isRunning());
    m_verify->setText(I18n::tr(m_runner->isRunning() ? "mdg_stop" : "mdg_verify"));
}

MetaDesignSpec MetaDesignPanel::spec() const
{
    MetaDesignSpec s;
    s.kind = MetaPhaseKind(m_kind);
    s.period_nm = m_ctx.period_nm;
    s.lambda_nm = m_ctx.freqHz > 0.0 ? 2.99792458e17 / m_ctx.freqHz : 0.0;
    s.exitIndex = m_ctx.exitIndex;
    s.aperture_um = m_aperture->text().toDouble();
    s.focal_um = m_focal->text().toDouble();
    s.angle_deg = m_angle->text().toDouble();
    s.charge = m_charge->value();
    return s;
}

QString MetaDesignPanel::errorText(MetaDesignError e)
{
    switch (e) {
    case MetaDesignError::None:         return QString();
    case MetaDesignError::BadSpec:      return I18n::tr("mdg_err_spec");
    case MetaDesignError::TooMany:      return I18n::tr("mdg_err_many").arg(kMetaMaxSites);
    case MetaDesignError::Undersampled: return I18n::tr("mdg_err_sample");
    case MetaDesignError::NoLibrary:    return I18n::tr("mdg_need_lib");
    }
    return QString();
}

void MetaDesignPanel::compute()
{
    invalidate();
    const MetaDesign d = designMetasurface(spec(), m_lib);
    if (d.error != MetaDesignError::None) {
        setStatus(m_status, errorText(d.error), true);
        return;
    }
    m_design = d;
    double lo = d.sites[0].size_nm, hi = lo, row = 1e300;
    for (const MetaSite &s : d.sites) {
        lo = std::min(lo, s.size_nm);
        hi = std::max(hi, s.size_nm);
        row = std::min(row, std::fabs(s.y_nm));
    }
    setStatus(m_status, I18n::tr("mdg_done").arg(d.sites.size())
                  .arg(lo, 0, 'f', 0).arg(hi, 0, 'f', 0)
                  .arg(100.0 * d.efficiency, 0, 'f', 1).arg(d.rmsError_deg, 0, 'f', 1), false);
    // 中央の行 (点数が偶数なら y = +p/2 の行)
    MiniSeries target, got, size;
    target.dashed = true;
    target.color = QColor("#888888");
    got.markers = size.markers = true;
    size.color = QColor("#107C10");
    for (const MetaSite &s : d.sites) {
        if (std::fabs(s.y_nm - row) > 1e-6 * m_ctx.period_nm) continue;
        const double x = s.x_nm * 1e-3;
        target.pts.push_back({ x, wrap360(s.target_deg) });
        // 目標からの誤差として描く (別々に折り返すと 0° / 360° の境で飛んで見える)
        const double err = s.phase_deg - s.target_deg;
        got.pts.push_back({ x, qBound(0.0, wrap360(s.target_deg)
                                               + err - 360.0 * std::round(err / 360.0), 360.0) });
        size.pts.push_back({ x, s.size_nm });
    }
    m_phasePlot->setSeries({ target, got });
    m_phasePlot->setLabels(I18n::tr("mdg_x"), I18n::tr("mdg_phase"));
    m_sizePlot->setSeries({ size });
    m_sizePlot->setLabels(I18n::tr("mdg_x"), I18n::tr("mdg_size"));
    m_phasePlot->setVisible(true);
    m_sizePlot->setVisible(true);
    showField(spec());
    updateButtons();
}

void MetaDesignPanel::showField(const MetaDesignSpec &s)
{
    QApplication::setOverrideCursor(Qt::WaitCursor);   // 点が多いと数秒かかる
    const MetaField f = metaDesignField(s, m_design);
    QApplication::restoreOverrideCursor();
    if (!f.valid) return;
    auto num = [](double v, int p) { return QString::number(v, 'f', p); };
    auto width = [&](double v, int p) { return v > 0.0 ? num(v, p) : QStringLiteral("—"); };
    QString text;
    if (s.kind == MetaPhaseKind::Lens) {
        text = I18n::tr("mdg_field_lens").arg(num(100.0 * f.cut[f.cut.size() / 2].y(), 1),
                                              width(f.fwhm, 3), width(f.idealFwhm, 3),
                                              num(f.focus_um, 2), num(s.focal_um, 2));
        if (std::fabs(f.focus_um / s.focal_um - 1.0) > 0.02)
            text += QLatin1Char('\n') + I18n::tr("mdg_focal_shift");
    } else if (s.kind == MetaPhaseKind::Steering)
        text = I18n::tr("mdg_field_steer").arg(num(f.peakPos, 2), num(s.angle_deg, 2),
                                               num(100.0 * f.peak, 1), width(f.fwhm, 2));
    else
        text = I18n::tr("mdg_field_vortex").arg(num(100.0 * f.peak, 1),
                                                num(std::fabs(f.peakPos), 2),
                                                num(f.peak > 0.0 ? 100.0 * f.center / f.peak : 0.0, 2));
    setStatus(m_fieldStatus, text + QLatin1Char('\n') + I18n::tr("mdg_field_note"), false);
    MiniSeries ideal, cut, axial;
    ideal.pts = f.ideal;
    ideal.dashed = true;
    ideal.color = QColor("#888888");
    cut.pts = f.cut;
    axial.pts = f.axial;
    double top = 1.0;
    for (const QPointF &q : f.axial) top = std::max(top, q.y());
    m_fieldPlot->setYRange(0.0, 1.05);
    m_axialPlot->setYRange(0.0, 1.05 * top);
    m_fieldPlot->setSeries({ ideal, cut });
    m_fieldPlot->setLabels(I18n::tr(f.angular ? "mdg_angle_axis" : "mdg_x"),
                           I18n::tr("mdg_intensity"));
    m_axialPlot->setSeries({ axial });
    m_axialPlot->setLabels(I18n::tr("mdg_z"), I18n::tr("mdg_intensity"));
    m_fieldStatus->setVisible(true);
    m_fieldPlot->setVisible(true);
    m_axialPlot->setVisible(!f.axial.isEmpty());
}

void MetaDesignPanel::exportCsv()
{
    const QString p = QFileDialog::getSaveFileName(
        this, I18n::tr("mdg_csv"), QStringLiteral("metasurface.csv"),
        QStringLiteral("CSV (*.csv)"));
    if (p.isEmpty()) return;
    QFile f(p);
    const bool ok = f.open(QIODevice::WriteOnly | QIODevice::Text)
                    && f.write(m_design.toCsv().toUtf8()) >= 0 && f.flush();
    emit logLine(ok ? I18n::tr("mdg_wrote").arg(p) : p + ": " + f.errorString());
    if (!ok) setStatus(m_status, p + ": " + f.errorString(), true);
}

void MetaDesignPanel::exportGds()
{
    const QString p = QFileDialog::getSaveFileName(
        this, I18n::tr("mdg_gds"), QStringLiteral("metasurface.gds"),
        QStringLiteral("GDSII (*.gds)"));
    if (p.isEmpty()) return;
    QString err;
    const bool ok = GdsIO::save(p, metaDesignToGds(m_design, m_ctx.shape, m_ctx.crossW_nm),
                                &err);
    emit logLine(ok ? I18n::tr("mdg_wrote").arg(p) : p + ": " + err);
    if (!ok) setStatus(m_status, p + ": " + err, true);
}

void MetaDesignPanel::verifyOrStop()
{
    if (m_runner->isRunning()) {
        m_stopped = true;
        m_runner->stop();
        return;
    }
    m_cell = designSteeringCell(spec(), m_lib);
    if (m_cell.error != MetaDesignError::None) {
        setStatus(m_verifyStatus, m_cell.error == MetaDesignError::BadSpec
                                      ? errorText(m_cell.error) : I18n::tr("mdg_err_cell"), true);
        return;
    }
    // ライブラリを計算したときの入力を読み直す (今の画面の値は使わない)
    delete m_work;
    m_work = new Project(this);
    QString err;
    if (!m_work->load(m_ctx.basePath, &err)
        || applyRcwaMetaSupercell(m_work->optical(), m_ctx.layer, m_cell.sizes_nm) != 0
        || !isValidRcwaOptions(m_work->optical())) {
        if (!err.isEmpty()) emit logLine(err);
        setStatus(m_verifyStatus, I18n::tr("mdg_verify_fail"), true);
        return;
    }
    GeneralOpts &g = m_work->general();
    g.hasF1 = true;
    g.f1min = g.f1max = m_ctx.freqHz;  // 設計波長だけを解く
    g.f1div = 0;
    RunConfig rc = m_runCfg;
    rc.kernel = Kernel::RCWA;
    rc.engine = Engine::CPU;
    rc.mode = RunMode::Solver;
    rc.workingDir = m_ctx.workDir;
    QDir().mkpath(rc.workingDir);
    QFile::remove(QDir(rc.workingDir).filePath(QStringLiteral("rcwa_orders.csv")));
    m_stopped = m_discard = false;
    setStatus(m_verifyStatus, I18n::tr("mdg_verifying").arg(m_cell.sizes_nm.size())
                                  .arg(m_cell.angle_deg, 0, 'f', 2), false);
    m_runner->start(m_work, rc);
    updateButtons();
}

void MetaDesignPanel::onVerified(bool ok)
{
    updateButtons();
    if (m_discard) {
        m_discard = false;
        return;
    }
    if (m_stopped) {
        setStatus(m_verifyStatus, I18n::tr("mdg_verify_stop"), false);
        return;
    }
    const rcwa::Orders ord = ok
        ? rcwa::readOrders(QDir(m_ctx.workDir).filePath(QStringLiteral("rcwa_orders.csv")))
        : rcwa::Orders();
    if (!ord.valid()) {
        setStatus(m_verifyStatus, I18n::tr("mdg_verify_fail"), true);
        return;
    }
    double want = 0.0, zero = 0.0, opp = 0.0, all = 0.0;
    for (const rcwa::OrderPoint &o : ord.points) {
        if (o.te != m_ctx.te) continue;
        all += o.t;
        if (o.n != 0) continue;
        if (o.m == m_cell.order) want = o.t;
        else if (o.m == 0) zero = o.t;
        else if (o.m == -m_cell.order) opp = o.t;
    }
    auto pc = [](double v) { return QString::number(100.0 * v, 'f', 1); };
    setStatus(m_verifyStatus, I18n::tr("mdg_verified")
                  .arg(QString::number(m_cell.angle_deg, 'f', 2),
                       m_cell.order > 0 ? QStringLiteral("+1") : QStringLiteral("−1"),
                       pc(want), pc(zero), pc(opp), pc(all), pc(m_cell.efficiency)), false);
}
