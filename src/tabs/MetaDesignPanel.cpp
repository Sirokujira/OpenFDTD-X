// MetaDesignPanel.cpp
#include "MetaDesignPanel.h"
#include "../I18n.h"
#include "../core/Project.h"
#include "../io/GdsIO.h"
#include "../io/RcwaEfficiency.h"
#include "../widgets/MiniPlot.h"
#include "TabHelpers.h"
#include "TimeText.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>
#include <QTableWidget>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>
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
              "代用した見積りです。この効率は orcwa で厳密に解いて確かめられます。",
              "Uses the phase design type selected above and the computed phase library (shown "
              "wavelength and polarization) to assign a size to each lattice point in a "
              "circular aperture. The focal length and steering angle are inside the exit "
              "medium (last layer). The efficiency is an estimate that treats each point as a "
              "uniform periodic array. It can be checked rigorously with orcwa.");
    I18n::reg("mdg_aperture", "開口の直径", "Aperture diameter");
    I18n::reg("mdg_focal", "焦点距離", "Focal length");
    I18n::reg("mdg_angle", "偏向角 (負 = −x 側)", "Steering angle (negative = −x)");
    I18n::reg("mdg_charge", "トポロジカルチャージ ℓ", "Topological charge ℓ");
    I18n::reg("mdg_run", "寸法を割り当て", "Assign sizes");
    I18n::reg("mdg_csv", "配置 CSV", "Layout CSV");
    I18n::reg("mdg_gds", "配置 GDS", "Layout GDS");
    I18n::reg("mdg_verify", "偏向を orcwa で検証", "Check steering with orcwa");
    I18n::reg("mdg_verify_lens", "レンズの効率を orcwa で検証", "Check lens efficiency with orcwa");
    I18n::reg("mdg_obl_verified",
              "orcwa の結果: 設計した波面への透過は開口の平均で %1 % (見積り %2 %)。"
              "曲げる向きと 1 周期の構造の数ごとの値: %3。書いた向きを厳密に解き、間の方位は"
              "つないで面積で平均しました (表示中の偏波)。",
              "orcwa result: %1 % goes into the designed wavefront on average over the aperture "
              "(estimate %2 %). By bending direction and structures per period: %3. These "
              "directions are solved rigorously, those in between are interpolated, and "
              "the result is averaged by area (for the displayed polarization).");
    I18n::reg("mdg_obl_cell", "%1 %2 個 %3 %", "%1 %2: %3 %");
    I18n::reg("mdg_obl_gentle",
              "開口の %1 % は曲げる量が小さく、1 周期が長すぎて解けないため、見積りとの間を"
              "直線でつないだ値です。",
              "%1 % of the aperture bends light too little to solve (the period is too long); "
              "there the value is a straight line toward the estimate.");
    I18n::reg("mdg_obl_axes",
              "開口の %1 % は、曲げる向きに近い斜め 45° を解いていないため、縦横の値だけで"
              "つなぎました。実際の効率はこれより低いことが多くなります。",
              "For %1 % of the aperture the nearby 45° direction was not solved, so only the "
              "values along x and y are used. The real efficiency is often lower.");
    I18n::reg("mdg_old_orcwa",
              "お使いの orcwa は傾いた矩形に対応していないため、斜め 45° は解いていません。"
              "orcwa を新しい版にすると解けます。",
              "This orcwa does not support turned rectangles, so the 45° directions were not "
              "solved. A newer orcwa can solve them.");
    I18n::reg("mdg_obl_steep",
              "開口の %1 % は解いた範囲より急に曲げるため、最も急な所の値で代用しました。"
              "実際の効率はこれより低い可能性があります。",
              "%1 % of the aperture bends light more steeply than was solved, so the steepest "
              "solved value is used. The real efficiency may be lower.");
    I18n::reg("mdg_obl_err",
              "この設計は検証できません。解ける大きさの 1 周期がありません。回折次数を減らすか、"
              "曲げる角度が大きくなるように条件を変えてください。",
              "This design cannot be checked: no period is small enough to solve. Use fewer "
              "harmonics or conditions that bend the light more.");
    I18n::reg("mdg_err_lens",
              "このレンズは光を曲げる角度が小さく、縁でも 1 周期が長いため、厳密計算は時間が"
              "かかりすぎます。焦点距離を短くするか、回折次数を減らしてください。",
              "This lens bends light only slightly, so even at the edge one period is long and "
              "the rigorous run would take too long. Use a shorter focal length or fewer "
              "harmonics.");
    I18n::reg("mdg_lens_verified",
              "orcwa の結果: 焦点へ向かう透過は開口の平均で %1 % (見積り %2 %)。角度ごとの値: %3 "
              "(レンズの縁は %4°)。各半径を同じ角度の偏向とみなして厳密に解き、向きと面積で平均"
              "しました (TE と TM の平均)。",
              "orcwa result: %1 % is sent toward the focus on average over the aperture "
              "(estimate %2 %). By angle: %3 (lens edge %4°). Each radius is solved rigorously "
              "as steering at the same angle and averaged by direction and area (mean of TE "
              "and TM).");
    I18n::reg("mdg_cell_diagonal", "45° 方向 %1° %2 %", "along 45° %1° %2 %");
    I18n::reg("mdg_lens_clamped",
              "縁に近い急な角度は 1 周期が短すぎて解けないため、解いた最も急な角度の値で"
              "代用しました。実際の効率はこれより低い可能性があります。",
              "The periods of the steeper angles near the edge are too short to be "
              "solved, so the steepest solved value is used. The real efficiency may be "
              "lower.");
    I18n::reg("mdg_verify_vortex", "渦光の効率を orcwa で検証",
              "Check vortex efficiency with orcwa");
    I18n::reg("mdg_err_vortex",
              "この渦光は検証できません。縁でも 1 周期が構造 3 個に満たないか、回折次数が多く"
              "1 周期の計算に時間がかかりすぎます。開口を大きくするか、|ℓ| か回折次数を"
              "減らしてください。",
              "This vortex cannot be checked: either one period holds fewer than 3 structures "
              "even at the edge, or there are so many harmonics that one period would take too "
              "long. Use a larger aperture, a smaller |ℓ| or fewer harmonics.");
    I18n::reg("mdg_vortex_verified",
              "orcwa の結果: 渦の波面への透過は開口の平均で %1 % (見積り %2 %)。角度ごとの値: %3。"
              "各半径を円周方向の偏向とみなして厳密に解き、向きと面積で平均しました "
              "(TE と TM の平均)。",
              "orcwa result: %1 % goes into the vortex wavefront on average over the aperture "
              "(estimate %2 %). By angle: %3. Each radius is solved rigorously as steering along "
              "the circumference and averaged by direction and area (mean of TE and TM).");
    I18n::reg("mdg_vortex_between",
              "開口の %1 % は %2° より緩く、1 周期が長すぎて解けないため、見積りとの間を直線で"
              "つないだ値です。",
              "%1 % of the aperture bends light by less than %2°, where one period is too long to "
              "solve; there the value is a straight line between that result and the estimate.");
    I18n::reg("mdg_vortex_center",
              "中心の %1 % は 1 周期が短すぎて波面を作れないため、透過 0 と数えました。",
              "The central %1 % has periods too short to form the wavefront and is counted as "
              "zero transmission.");
    I18n::reg("mdg_stop", "検証を中止", "Stop the check");
    I18n::reg("mdg_need_lib", "先に位相ライブラリを計算してください",
              "Compute the phase library first");
    I18n::reg("mdg_steer_plane",
              "偏向の検証は入射面が x 方向 (φ = 0° または 180°) のときだけできます。それ以外では "
              "y 方向にも長い周期が要り、厳密計算が重すぎます。",
              "The steering check needs the plane of incidence along x (φ = 0° or 180°). "
              "Otherwise the period is long in y as well and the rigorous run is too heavy.");
    I18n::reg("mdg_need_incident",
              "入射側 (最初の層) がこの波長で無損失の誘電体 (ε > 0) ではないため、斜め入射の"
              "設計はできません。",
              "The incident medium (first layer) is not a lossless dielectric (ε > 0) at this "
              "wavelength, so an oblique-incidence design is not possible.");
    I18n::reg("mdg_need_exit",
              "出射側 (最後の層) がこの波長で無損失の誘電体 (ε > 0) ではないため設計できません。",
              "The exit medium (last layer) is not a lossless dielectric (ε > 0) at this "
              "wavelength, so a design is not possible.");
    I18n::reg("mdg_err_spec",
              "値を確認してください (焦点距離 > 0、|偏向角| < 90° で入射光がそのまま進む向きと"
              "異なること、ℓ は 0 以外、開口は"
              "周期の 2 倍以上)",
              "Check the values (focal length > 0, |angle| < 90° and different from the "
              "undeflected light, ℓ not 0, aperture at "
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
    I18n::reg("mdg_err_heavy",
              "曲げる角度が小さく 1 周期が構造 %1 個分になるため、厳密計算は時間がかかりすぎます。"
              "角度を大きくするか、回折次数を減らしてください。",
              "The bend is small, so one period holds %1 structures and the rigorous run would "
              "take too long. Use a larger bend or fewer harmonics.");
    I18n::reg("mdg_verifying_many", "検証中 — %2 個中 %1 個が完了 (%3 個を同時に計算中)",
              "Checking — %1 of %2 runs done (%3 running)");
    I18n::reg("mdg_verifying", "検証中 — %1 個 × 1 周期、角度 %2°",
              "Checking — one period of %1 structures, angle %2°");
    I18n::reg("mdg_progress", "経過 %1、残り 約 %2", "Elapsed %1, about %2 left");
    I18n::reg("mdg_progress_guess",
              "経過 %1、残り 約 %2 (おおよその目安。途中でこの PC の速さに合わせて見直します)",
              "Elapsed %1, about %2 left (rough guess, refined with this PC's speed along "
              "the way)");
    I18n::reg("mdg_progress_over", "経過 %1、まもなく終わる見込みです",
              "Elapsed %1, expected to finish soon");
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
    I18n::reg("mdg_spec_note",
              "同じ配置を他の波長で使った場合 (計算済みの波長)。ピーク強度は、その波長で"
              "理想的に設計したときを 100 % とします。",
              "The same layout at the other computed wavelengths. Peak intensity is relative "
              "to an ideal design for each wavelength.");
    I18n::reg("mdg_spec_l", "波長 [nm]", "Wavelength [nm]");
    I18n::reg("mdg_spec_f", "最も強い位置 z [µm]", "Brightest z [µm]");
    I18n::reg("mdg_spec_a", "最も強い方向 [°]", "Brightest direction [deg]");
    I18n::reg("mdg_spec_r", "輪の角度 [°]", "Ring angle [deg]");
    I18n::reg("mdg_spec_p", "ピーク強度 [%]", "Peak intensity [%]");
    I18n::reg("mdg_spec_x", "焦点の横ずれ x [µm]", "Focus shift x [µm]");
    I18n::reg("mdg_spec_c", "輪の中心の方向 x [°]", "Ring center direction x [deg]");
    I18n::reg("mdg_spec_y", "焦点の横ずれ y [µm]", "Focus shift y [µm]");
    I18n::reg("mdg_spec_cy", "輪の中心の方向 y [°]", "Ring center direction y [deg]");
    I18n::reg("mdg_spec_ay", "y 方向の角度 [°]", "Angle along y [deg]");
    I18n::reg("mdg_oblique",
              "入射角 %1° (φ = %2°) の光の傾きを差し引いて割り当てました。",
              "The tilt of the light incident at %1° (φ = %2°) is compensated in the layout.");
    I18n::reg("mdg_cross",
              "この向きの入射では、0 次の透過光の一部が別の偏波に変わる寸法があります (最大 %1 %)。"
              "その分は波面を作らないので、効率の見積りから除いています。",
              "At this incidence some sizes convert part of the zero-order light to the other "
              "polarization (up to %1 %). That part does not form the wavefront and is left out "
              "of the estimated efficiency.");
    I18n::reg("mdg_spec_no", "求められません", "not available");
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
    m_specNote = new QLabel(I18n::tr("mdg_spec_note"), this);
    m_specNote->setWordWrap(true);
    v->addWidget(m_specNote);
    m_specTable = new QTableWidget(0, 5, this);
    m_specTable->setObjectName(QStringLiteral("metaSpectrumTable"));
    m_specTable->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_specTable->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_specTable->verticalHeader()->setVisible(false);
    m_specTable->setMinimumHeight(150);
    v->addWidget(m_specTable);

    m_tick = new QTimer(this);
    m_tick->setInterval(1000);
    connect(m_tick, &QTimer::timeout, this, &MetaDesignPanel::showProgress);
    addSlot();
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
    if (m_busy) {
        m_discard = true;          // 古い条件の結果を新しい設計の横に出さない
        abortCells();
    }
    m_retry = false;
    m_design = MetaDesign();
    m_phasePlot->setVisible(false);
    m_sizePlot->setVisible(false);
    m_fieldStatus->setVisible(false);
    m_fieldPlot->setVisible(false);
    m_axialPlot->setVisible(false);
    m_specNote->setVisible(false);
    m_specTable->setVisible(false);
    setStatus(m_verifyStatus, QString(), false);
    QString why;
    if (!m_ctx.valid || m_lib.validCount() == 0) why = I18n::tr("mdg_need_lib");
    else if (!m_ctx.incidentOk)                  why = I18n::tr("mdg_need_incident");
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
    // 偏向は 1 周期が x 方向に並ぶ形なので、入射光が y 方向に傾いているとできない
    const bool can = have && (m_kind != 1 || m_ctx.incidentY == 0.0);
    m_verify->setEnabled(can || m_busy);
    m_verify->setToolTip(have && !can ? I18n::tr("mdg_steer_plane")
                                    : QString());
    m_verify->setText(I18n::tr(m_busy ? "mdg_stop"
                               : m_kind == 0 ? "mdg_verify_lens"
                               : m_kind == 1 ? "mdg_verify" : "mdg_verify_vortex"));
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
    s.incident = m_ctx.incident;
    s.incidentY = m_ctx.incidentY;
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
    QString oblique = !spec().oblique() ? QString()
        : QLatin1Char('\n') + I18n::tr("mdg_oblique").arg(m_ctx.theta_deg, 0, 'f', 1)
                                                     .arg(m_ctx.phi_deg, 0, 'f', 1);
    double cross = 0.0;
    for (const MetaPhasePoint &p : m_lib.points) if (p.ok) cross = std::max(cross, 1.0 - p.copol);
    if (cross >= 5e-3)
        oblique += QLatin1Char('\n') + I18n::tr("mdg_cross").arg(100.0 * cross, 0, 'f', 1);
    setStatus(m_status, I18n::tr("mdg_done").arg(d.sites.size())
                  .arg(lo, 0, 'f', 0).arg(hi, 0, 'f', 0)
                  .arg(100.0 * d.efficiency, 0, 'f', 1).arg(d.rmsError_deg, 0, 'f', 1) + oblique, false);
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
    const QVector<MetaSpectralPoint> sp = m_ctx.spectrum.size() > 1
        ? metaDesignSpectrum(s, m_design, m_ctx.spectrum) : QVector<MetaSpectralPoint>();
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
    m_specTable->setHorizontalHeaderLabels({
        I18n::tr("mdg_spec_l"), I18n::tr(!f.angular ? "mdg_spec_f"
                 : s.kind == MetaPhaseKind::Vortex ? "mdg_spec_r" : "mdg_spec_a"),
        I18n::tr("mdg_spec_p"),
        I18n::tr(f.angular ? "mdg_spec_c" : "mdg_spec_x"),
        I18n::tr(!f.angular ? "mdg_spec_y"
                 : s.kind == MetaPhaseKind::Vortex ? "mdg_spec_cy" : "mdg_spec_ay") });
    // 斜め入射では波長で焦点・輪の向きも動く (偏向は方向そのものに含まれる)
    m_specTable->setColumnHidden(3, !s.oblique() || s.kind == MetaPhaseKind::Steering);
    m_specTable->setColumnHidden(4, s.incidentY == 0.0);
    m_specTable->setRowCount(sp.size());
    for (int i = 0; i < sp.size(); ++i) {
        const MetaSpectralPoint &q = sp[i];
        m_specTable->setItem(i, 0, tabhelp::roItem(num(q.lambda_nm, 1)));
        m_specTable->setItem(i, 1, tabhelp::roItem(q.ok ? num(q.position, 2)
                                                        : I18n::tr("mdg_spec_no")));
        m_specTable->setItem(i, 2, tabhelp::roItem(q.ok ? num(100.0 * q.peak, 1)
                                                        : QStringLiteral("—")));
        m_specTable->setItem(i, 3, tabhelp::roItem(q.ok ? num(q.shift, 2)
                                                        : QStringLiteral("—")));
        m_specTable->setItem(i, 4, tabhelp::roItem(q.ok ? num(q.shiftY, 2)
                                                        : QStringLiteral("—")));
    }
    m_specNote->setVisible(!sp.isEmpty());
    m_specTable->setVisible(!sp.isEmpty());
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
    if (m_busy) {
        m_stopped = true;
        abortCells();
        return;
    }
    m_noTurned = false;
    startVerify();
}

void MetaDesignPanel::startVerify()
{
    m_cells.clear();
    m_order.clear();
    m_sizes.clear();
    m_next = m_done = 0;
    const MetaDesignSpec s = spec();
    Project base;
    QString err;
    if (!base.load(m_ctx.basePath, &err)) {
        if (!err.isEmpty()) emit logLine(err);
        setStatus(m_verifyStatus, I18n::tr("mdg_verify_fail"), true);
        return;
    }
    const OpticalOpts &o = base.optical();
    if (s.kind != MetaPhaseKind::Steering) {
        auto cells = [&](int size) { return rcwaMetaMaxCells(o, size); };
        const bool lens = s.kind == MetaPhaseKind::Lens;
        // 格子の対角の向きは、傾けて書けない楕円の層が無ければ解ける
        OpticalOpts turned = o;
        const double size = m_lib.points.isEmpty() ? 0.0 : m_lib.points.first().size_nm;
        const bool diagonal = !m_noTurned
            && applyRcwaMetaSupercell(turned, m_ctx.layer, { size, size }, true) == 0;
        auto diagonalCells = [&](int most) { return diagonal ? rcwaMetaMaxCells(o, most, true) : 0; };
        if (s.oblique()) {                 // 向きごとに数個解くので、1 個を軽くする
            m_cells = metaObliqueCells(s, m_lib, cells(1100), cells(800), diagonalCells(1100),
                                       diagonalCells(800));
        } else {
            const auto design = lens ? metaLensCells : metaVortexCells;
            m_cells = design(s, m_lib, cells(kMetaMaxCellMatrix), cells(1100), false);
            if (!m_cells.isEmpty() && diagonal)
                m_cells += design(s, m_lib, diagonalCells(kMetaMaxCellMatrix), diagonalCells(1100),
                                  true);
        }
        if (m_cells.isEmpty()) {
            setStatus(m_verifyStatus, I18n::tr(s.oblique() ? "mdg_obl_err" : lens ? "mdg_err_lens" : "mdg_err_vortex"), true);
            return;
        }
    } else {
        const MetaSteeringCell c = designSteeringCell(s, m_lib);
        if (c.error != MetaDesignError::None) {
            setStatus(m_verifyStatus, c.error == MetaDesignError::BadSpec
                                          ? errorText(c.error) : I18n::tr("mdg_err_cell"), true);
            return;
        }
        m_cells = { c };
    }
    m_cellT = QVector<double>(m_cells.size(), 0.0);
    auto matrix = [&o](const MetaSteeringCell &c) {
        return rcwaMetaCellMatrix(o, c.sizes_nm.size(), c.diagonal());
    };
    int largest = 0;
    for (int i = 0; i < m_cells.size(); ++i) {
        m_order.push_back(i);
        largest = std::max(largest, matrix(m_cells[i]));
    }
    m_parallel = std::min(int(m_cells.size()),
                          metaParallelRuns(largest, m_runCfg.threads,
                                           QThread::idealThreadCount()));
    std::stable_sort(m_order.begin(), m_order.end(), [&](int a, int b) {
        const int na = matrix(m_cells[a]), nb = matrix(m_cells[b]);
        return m_parallel > 1 ? na > nb : na < nb;
    });
    for (const int i : m_order) m_sizes.push_back(matrix(m_cells[i]));
    if (m_rateParallel != m_parallel) m_rate = 0.0;    // 並べると 1 つ当たりは遅くなる
    m_rateParallel = m_parallel;
    m_stopped = m_discard = m_retry = false;
    m_failText.clear();
    m_steer = rcwa::Orders();
    if (!m_dirLock.acquire(m_ctx.workDir)) {
        setStatus(m_verifyStatus, I18n::tr("run_dir_busy").arg(m_dirLock.busyDir()), true);
        return;
    }
    while (m_slots.size() < m_parallel) addSlot();
    m_busy = true;
    m_total.start();
    m_tick->start();
    fillSlots();
    finishIfIdle();                // 1 つも始められなかったとき
    showProgress();
    updateButtons();
}

void MetaDesignPanel::showProgress()
{
    if (!m_busy || aborting()) {
        m_tick->stop();
        return;
    }
    QVector<int> running;
    QVector<double> ages;
    for (const Slot &q : m_slots) {
        if (q.at < 0) continue;
        running.push_back(m_sizes[q.at]);
        ages.push_back(q.time.elapsed() * 1e-3);
    }
    QString text;
    if (m_cells.size() == 1)
        text = I18n::tr("mdg_verifying").arg(m_cells[0].sizes_nm.size())
                   .arg(m_cells[0].angle_deg, 0, 'f', 2);
    else
        text = I18n::tr("mdg_verifying_many").arg(m_done).arg(m_cells.size()).arg(running.size());
    const double rate = m_rate > 0.0 ? m_rate
                                     : kMetaCheckRate * (m_parallel > 1 ? kMetaParallelLoss : 1.0);
    const double left = metaCheckRemaining(running, ages, m_sizes.mid(m_next), rate);
    const QString so = timeSpanText(m_total.elapsed() * 1e-3, false);
    text += QLatin1Char('\n')
            + (left <= 0.0 ? I18n::tr("mdg_progress_over").arg(so)
                           : I18n::tr(m_rate > 0.0 ? "mdg_progress" : "mdg_progress_guess")
                                 .arg(so, timeSpanText(left, true)));
    setStatus(m_verifyStatus, text, false);
}

void MetaDesignPanel::addSlot()
{
    const int i = m_slots.size();
    Slot q;
    q.runner = new Runner(this);
    m_slots.push_back(q);
    connect(q.runner, &Runner::logLine, this, &MetaDesignPanel::logLine);
    connect(q.runner, &Runner::logLine, this, [this, i](const QString &line) {
        if (line.contains(QLatin1String("invalid rcwashape"))) m_slots[i].badShape = true;
    });
    connect(q.runner, &Runner::finished, this, [this, i](bool ok) { onCellFinished(i, ok); });
}

void MetaDesignPanel::fillSlots()
{
    for (int i = 0; i < m_parallel; ++i)
        if (m_busy && !aborting() && m_slots[i].at < 0 && m_next < m_order.size()) startCell(i);
}

void MetaDesignPanel::startCell(int slot)
{
    const int at = m_next++;
    const MetaSteeringCell &cell = m_cells[m_order[at]];
    // ライブラリを計算したときの入力を読み直す (今の画面の値は使わない)
    Project work;
    QString err;
    if (!work.load(m_ctx.basePath, &err)
        || applyRcwaMetaSupercell(work.optical(), m_ctx.layer, cell.sizes_nm,
                                  cell.diagonal()) != 0
        || !isValidRcwaOptions(work.optical())) {
        if (!err.isEmpty()) emit logLine(err);
        m_failText = I18n::tr("mdg_verify_fail");
        abortCells();
        return;
    }
    work.optical().rcwaPhi_deg -= cell.azimuth_deg;
    if (rcwaMatrixSize(work.optical()) > kMetaMaxCellMatrix) {
        m_failText = I18n::tr("mdg_err_heavy").arg(cell.sizes_nm.size());
        abortCells();
        return;
    }
    GeneralOpts &g = work.general();
    g.hasF1 = true;
    g.f1min = g.f1max = m_ctx.freqHz;  // 設計波長だけを解く
    g.f1div = 0;
    RunConfig rc = m_runCfg;
    rc.kernel = Kernel::RCWA;
    rc.engine = Engine::CPU;
    rc.mode = RunMode::Solver;
    if (m_parallel > 1) rc.threads = 1;
    rc.workingDir = QDir(m_ctx.workDir).filePath(
        QStringLiteral("cell_%1").arg(m_order[at], 2, 10, QLatin1Char('0')));
    if (!m_slots[slot].runner->reserve(&work, rc)) {
        m_failText = I18n::tr("run_dir_busy").arg(m_slots[slot].runner->busyDir());
        abortCells();
        return;
    }
    QFile::remove(QDir(rc.workingDir).filePath(QStringLiteral("rcwa_orders.csv")));
    m_slots[slot].at = at;
    m_slots[slot].badShape = false;
    m_slots[slot].dir = rc.workingDir;
    m_slots[slot].time.start();
    m_slots[slot].runner->start(&work, rc);     // 入力はここで書き出される
}

void MetaDesignPanel::abortCells()
{
    // まず全部へ終了を頼み、それから待つ (1 つずつ待つと数だけ長くなる)
    for (Slot &q : m_slots) q.runner->requestStop();
    QElapsedTimer t;
    t.start();
    for (Slot &q : m_slots) q.runner->stop(std::max(0, 2000 - int(t.elapsed())));
    finishIfIdle();
}

void MetaDesignPanel::onCellFinished(int slot, bool ok)
{
    const int at = m_slots[slot].at;
    if (at < 0) return;
    m_slots[slot].at = -1;
    if (aborting()) {
        finishIfIdle();
        return;
    }
    const rcwa::Orders ord = ok
        ? rcwa::readOrders(QDir(m_slots[slot].dir).filePath(QStringLiteral("rcwa_orders.csv")))
        : rcwa::Orders();
    // 入力は書き出す前に確かめているので、対角の形状だけを断るのは傾いた矩形を知らない版
    if (!ok && m_slots[slot].badShape && m_cells[m_order[at]].diagonal()) {
        m_retry = true;
        abortCells();
        return;
    }
    if (!ord.valid()) {
        m_failText = I18n::tr("mdg_verify_fail");
        abortCells();
        return;
    }
    if (m_sizes[at] >= kMetaRateMinMatrix)
        m_rate = m_slots[slot].time.elapsed() * 1e-3 / std::pow(double(m_sizes[at]), 3.0);
    const MetaSteeringCell &cell = m_cells[m_order[at]];
    if (m_kind == 1) {
        m_steer = ord;
    } else {
        double t = 0.0;
        for (const rcwa::OrderPoint &o : ord.points)
            if (o.m == cell.order && o.n == 0) {
                // 垂直入射は方位の平均 = TE と TM の平均。斜めは表示中の偏波
                if (!spec().oblique()) t += 0.5 * o.t;
                else if (o.te == m_ctx.te) t += o.t;
            }
        m_cellT[m_order[at]] = t;
    }
    ++m_done;
    fillSlots();
    showProgress();
    finishIfIdle();
}

void MetaDesignPanel::finishIfIdle()
{
    if (!m_busy) return;
    for (const Slot &q : m_slots)
        if (q.at >= 0) return;
    if (!aborting() && m_done < m_cells.size()) return;
    m_busy = false;
    m_tick->stop();
    m_dirLock.release();
    updateButtons();
    if (m_discard) m_discard = false;
    else if (m_stopped) setStatus(m_verifyStatus, I18n::tr("mdg_verify_stop"), false);
    else if (m_retry) {
        // abortCells() が各実行を止めている途中かもしれないので、戻ってから始め直す
        QMetaObject::invokeMethod(this, [this] {
            if (m_busy || !m_retry) return;
            m_noTurned = true;
            startVerify();
        }, Qt::QueuedConnection);
    }
    else if (!m_failText.isEmpty()) setStatus(m_verifyStatus, m_failText, true);
    else if (m_kind == 1) showSteering();
    else showAveraged();
}

void MetaDesignPanel::showSteering()
{
    const MetaSteeringCell &cell = m_cells[0];
    double want = 0.0, zero = 0.0, opp = 0.0, all = 0.0;
    for (const rcwa::OrderPoint &o : m_steer.points) {
        if (o.te != m_ctx.te) continue;
        all += o.t;
        if (o.n != 0) continue;
        if (o.m == cell.order) want = o.t;
        else if (o.m == 0) zero = o.t;
        else if (o.m == -cell.order) opp = o.t;
    }
    auto pc = [](double v) { return QString::number(100.0 * v, 'f', 1); };
    setStatus(m_verifyStatus, I18n::tr("mdg_verified")
                  .arg(QString::number(cell.angle_deg, 'f', 2),
                       cell.order > 0 ? QStringLiteral("+1") : QStringLiteral("−1"),
                       pc(want), pc(zero), pc(opp), pc(all), pc(cell.efficiency)), false);
}

void MetaDesignPanel::showAveraged()
{
    const MetaDesignSpec s = spec();
    auto pc = [](double v) { return QString::number(100.0 * v, 'f', 1); };
    QStringList each;
    if (s.oblique()) {
        static const char *const dir[8] = { "+x", "45°", "+y", "135°", "−x", "225°", "−y", "315°" };
        for (int i = 0; i < m_cells.size(); ++i)
            each << I18n::tr("mdg_obl_cell")
                        .arg(QString::fromUtf8(dir[qRound(m_cells[i].azimuth_deg / 45.0) % 8]))
                        .arg(m_cells[i].sizes_nm.size()).arg(pc(m_cellT[i]));
        const MetaObliqueCheck c = metaObliqueEfficiency(s, m_design.efficiency, m_cells, m_cellT);
        QString text = I18n::tr("mdg_obl_verified")
                           .arg(pc(c.efficiency), pc(m_design.efficiency),
                                each.join(QStringLiteral(", ")));
        // 1 % までは、解く角度を選ぶときに両端として切り捨てた分
        if (c.gentle >= 0.015) text += QLatin1Char('\n') + I18n::tr("mdg_obl_gentle").arg(pc(c.gentle));
        if (c.steep >= 0.015) text += QLatin1Char('\n') + I18n::tr("mdg_obl_steep").arg(pc(c.steep));
        if (c.axesOnly >= 0.02)            // 2 % 未満の向きは解かずに済ませている
            text += QLatin1Char('\n') + I18n::tr("mdg_obl_axes").arg(pc(c.axesOnly));
        if (m_noTurned) text += QLatin1Char('\n') + I18n::tr("mdg_old_orcwa");
        if (c.center >= 5e-4)
            text += QLatin1Char('\n') + I18n::tr("mdg_vortex_center").arg(pc(c.center));
        setStatus(m_verifyStatus, text, false);
        return;
    }
    // 縦横の 1 周期が先に並び、その後に対角 (45°) のもの
    int straight = 0;
    double steepest[2] = {};
    for (int i = 0; i < m_cells.size(); ++i) {
        const bool diagonal = m_cells[i].diagonal();
        const double a = std::fabs(m_cells[i].angle_deg);
        steepest[diagonal] = std::max(steepest[diagonal],
                                      std::sin(a * 3.14159265358979323846 / 180.0));
        each << (diagonal ? I18n::tr("mdg_cell_diagonal") : QStringLiteral("%1° %2 %"))
                    .arg(QString::number(a, 'f', 1), pc(m_cellT[i]));
        if (!diagonal) ++straight;
    }
    const double efficiency = metaAveragedEfficiency(s, m_design.efficiency, m_cells, m_cellT);
    // 対角を解いていなければ、その重み (半分) を縦横の値で代用している
    QString axes = straight < m_cells.size() ? QString()
                 : QLatin1Char('\n') + I18n::tr("mdg_obl_axes").arg(pc(0.5));
    if (m_noTurned) axes += QLatin1Char('\n') + I18n::tr("mdg_old_orcwa");
    if (s.kind == MetaPhaseKind::Vortex) {
        QString text = I18n::tr("mdg_vortex_verified")
                           .arg(pc(efficiency),
                                pc(m_design.efficiency), each.join(QStringLiteral(", ")));
        const MetaObliqueCheck gap = metaVortexGaps(s, m_cells);
        if (gap.gentle >= 5e-4)            // 対角も解くと、境目の角度は向きごとに違う
            text += QLatin1Char('\n')
                    + (straight < m_cells.size()
                           ? I18n::tr("mdg_obl_gentle").arg(pc(gap.gentle))
                           : I18n::tr("mdg_vortex_between")
                                 .arg(pc(gap.gentle),
                                      QString::number(std::fabs(m_cells.first().angle_deg), 'f', 1)));
        if (gap.steep >= 5e-4)
            text += QLatin1Char('\n') + I18n::tr("mdg_obl_steep").arg(pc(gap.steep));
        if (gap.center >= 5e-4)
            text += QLatin1Char('\n') + I18n::tr("mdg_vortex_center").arg(pc(gap.center));
        setStatus(m_verifyStatus, text + axes, false);
        return;
    }
    const double edge = metaLensEdgeSin(s);
    QString text = I18n::tr("mdg_lens_verified")
                       .arg(pc(efficiency),
                            pc(m_design.efficiency), each.join(QStringLiteral(", ")),
                            QString::number(std::asin(edge) * 180.0 / 3.14159265358979323846,
                                            'f', 1));
    if (edge > steepest[0] * (1.0 + 1e-6)
        || (straight < m_cells.size() && edge > steepest[1] * (1.0 + 1e-6)))
        text += QLatin1Char('\n') + I18n::tr("mdg_lens_clamped");
    setStatus(m_verifyStatus, text + axes, false);
}

