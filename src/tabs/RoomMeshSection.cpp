// RoomMeshSection.cpp — 形状タブの「室をモデルから作る (音響)」(ADR-0019)。
#include "RoomMeshSection.h"

#include "../I18n.h"
#include "../core/Project.h"

#include <QBrush>
#include <QColor>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFontMetrics>
#include <QHBoxLayout>
#include <QSignalBlocker>
#include <QHeaderView>
#include <QLabel>
#include <QLocale>
#include <QPushButton>
#include <QShowEvent>
#include <QTableWidget>

#include <algorithm>
#include <cmath>
#include <initializer_list>

namespace ofd {

namespace {

const bool s_i18n = [] {
    I18n::reg("rms_section", "室をモデルから作る (音響) / Room from a model",
              "Room from a model (acoustics)");
    I18n::reg("rms_hint",
        "上で取り込んだ 3D モデルか、下のひな形を、そのまま室の形にする (ADR-0019)。"
        "曲がった壁、かまぼこ天井、ドーム、傾いた天井も扱える。取り込むモデルは内壁の"
        "面でできた閉じた形であること (壁の厚みを含むモデルは、室の内側の面だけを取り"
        "出しておく)。穴は塞がない。ソルバ領域は室を囲む箱になり、壁にはならない。",
        "Uses the 3D model imported above, or a template below, as the shape of the "
        "room (ADR-0019): curved walls, barrel vaults, domes and sloped ceilings all "
        "work. An imported model must be a closed shape made of the inner wall "
        "surfaces (if it includes wall thickness, extract the inside faces first). "
        "Holes are not filled. The solver region becomes a box around the room and is "
        "no longer a wall.");
    I18n::reg("rms_tpl", "ひな形", "Template");
    I18n::reg("rms_tpl_arc", "円弧の後壁", "Curved rear wall");
    I18n::reg("rms_tpl_vault", "かまぼこ天井", "Barrel vault");
    I18n::reg("rms_tpl_dome", "ドーム (円・楕円の平面)", "Dome (round or oval plan)");
    I18n::reg("rms_tpl_tilt", "2 方向に傾いた天井", "Ceiling tilted two ways");
    I18n::reg("rms_tpl_size", "大きさ XYZ [m]", "Size XYZ [m]");
    I18n::reg("rms_tpl_side", "曲げる壁", "Curved wall");
    I18n::reg("rms_tpl_axis", "軸の向き", "Axis");
    I18n::reg("rms_tpl_rise_arc", "ふくらみ", "Bulge");
    I18n::reg("rms_tpl_rise_vault", "アーチの高さ", "Rise of the arch");
    I18n::reg("rms_tpl_rise_dome", "ドームの高さ", "Rise of the dome");
    I18n::reg("rms_tpl_rise_x", "X の高低差", "Rise along X");
    I18n::reg("rms_tpl_rise_y", "Y の高低差", "Rise along Y");
    I18n::reg("rms_tpl_rise_tip",
        "大きさ (囲む箱) に含まれます。円弧は半円まで。ドームは 0 で平らな天井に"
        "なります。",
        "Included in the size (the box around the room). An arc goes up to a half "
        "circle. 0 gives a flat ceiling for the round plan.");
    I18n::reg("rms_tpl_tilt_tip",
        "正なら座標の大きい側が高く、負なら小さい側が高くなります。",
        "Positive: the side with the larger coordinate is higher. Negative: the other "
        "side.");
    I18n::reg("rms_tpl_make", "ひな形から室を作る", "Make the room from the template");
    I18n::reg("rms_tpl_bad", "⚠ この大きさで作れるのは、%1 が %2 m までです。何も"
                             "変えていません",
              "⚠ For this size, %1 can be at most %2 m. Nothing was changed");
    I18n::reg("rms_tpl_sum", "高低差の合計", "the sum of both rises");
    I18n::reg("rms_split", "部位の分け方", "Split into parts");
    I18n::reg("rms_split_auto", "自動", "Automatic");
    I18n::reg("rms_split_part", "モデルの部品ごと", "By model part");
    I18n::reg("rms_split_crease", "折れ目ごと (30 度)", "At creases (30 deg)");
    I18n::reg("rms_split_dir", "向きごと (床・天井・壁)", "By direction");
    I18n::reg("rms_split_tip",
        "部位は、吸音率と曲面の印を付ける単位です。自動では、モデルに部品分けがあれば"
        "部品ごと、無ければ折れ目ごとに分け、40 を超えるなら向きごとにまとめます。",
        "A part is the unit that carries absorption and the curved mark. Automatic "
        "uses the model's own parts if it has any, otherwise splits at creases, and "
        "groups by direction when that would give more than 40.");
    I18n::reg("rms_cell", "セルの大きさ", "Cell size");
    I18n::reg("rms_cell_auto", "自動", "Automatic");
    I18n::reg("rms_cell_info", "%1 セル、低域 (FDTD) は %2 Hz まで",
              "%1 cells; the low band (FDTD) reaches %2 Hz");
    I18n::reg("rms_make", "取り込んだモデルを室にする", "Make the room from the model");
    I18n::reg("rms_fit", "メッシュ範囲を室に合わせる",
              "Fit the solver region to the room");
    I18n::reg("rms_clear", "メッシュの室をやめる", "Remove the mesh room");
    I18n::reg("rms_nomodel",
        "⚠ 取り込んだモデルがありません。上の「3Dモデル取込」で STL・OBJ・PLY・STEP を"
        "取り込んでください",
        "⚠ No model has been imported. Import an STL, OBJ, PLY or STEP file above");
    I18n::reg("rms_fill",
        "⚠ 「室の一部」にした形状が %1 個あります。メッシュの室とは同時に使えません。"
        "「室の形」の「直方体に戻す」を押すか、🔌 音響ソルバ連携タブの「室の一部」を"
        "外してから、もう一度押してください。何も変えていません",
        "⚠ %1 geometries are marked “Part of room”, which cannot be combined with a "
        "mesh room. Press “Back to a box” under Room shape, or clear “Part of room” in "
        "the Acoustic Solver tab, then try again. Nothing was changed");
    I18n::reg("rms_refused", "⚠ 室にできません: %1 何も変えていません",
              "⚠ This cannot be a room: %1 Nothing was changed");
    I18n::reg("rms_done", "✓ 室にしました。ソルバ領域を %1 × %2 × %3 セル (%4 m) に"
                          "合わせました",
              "✓ The room is set. The solver region is now %1 × %2 × %3 cells of %4 m");
    I18n::reg("rms_done_fix", "。裏返しの面 %1 枚・重なった面 %2 枚・つぶれた面 %3 枚を"
                              "整えました",
              ". Tidied up: %1 flipped, %2 duplicate and %3 collapsed triangles");
    I18n::reg("rms_done_kept", "。部位 %1 個の役割と材質を引き継ぎました",
              ". Kept the roles and materials of %1 part(s)");
    I18n::reg("rms_done_skip",
              "。部品の表で「ボクセル化しない」にした部品 %1 個は使っていません",
              ". %1 part(s) set to “Do not voxelize” in the part table were left out");
    I18n::reg("rms_fitted", "✓ ソルバ領域を %1 × %2 × %3 セル (%4 m) に合わせました",
              "✓ The solver region is now %1 × %2 × %3 cells of %4 m");
    I18n::reg("rms_nofit", "⚠ このセルの大きさでは格子を作れません",
              "⚠ No grid can be made with this cell size");
    I18n::reg("rms_cleared",
        "✓ メッシュの室をやめました。室はソルバ領域の直方体に戻ります",
        "✓ The mesh room is removed. The room is the box of the solver region again");
    I18n::reg("rms_none", "メッシュの室はありません (室はソルバ領域の直方体です)",
              "There is no mesh room (the room is the box of the solver region)");
    I18n::reg("rms_size",
        "✓ 三角形 %1 枚・部位 %2 個、容積 %3 m³、表面積 %4 m²、大きさ %5 × %6 × %7 m",
        "✓ %1 triangles, %2 parts, volume %3 m³, surface %4 m², %5 × %6 × %7 m");
    I18n::reg("rms_c_name", "部位", "Part");
    I18n::reg("rms_c_tri", "三角形", "Triangles");
    I18n::reg("rms_c_area", "面積 [m²]", "Area [m²]");
    I18n::reg("rms_c_dir", "向き", "Facing");
    I18n::reg("rms_c_role", "役割", "Role");
    I18n::reg("rms_c_smooth", "曲面", "Curved");
    I18n::reg("rms_c_own", "独自の吸音率", "Own absorption");
    I18n::reg("rms_role_tip",
        "吸音率を選ぶための役割です。吸音表で同じ役割の行を使います。",
        "Chooses the absorption: the row with the same role in the absorption table.");
    I18n::reg("rms_smooth_tip",
        "曲がった面を平らな三角形で近似した部位に付けます。幾何音響が、面をなめらかな"
        "曲面として反射させます (1 枚 5 度くらいまでに割ってください)。",
        "For parts whose flat triangles approximate a curved surface. The geometric "
        "solver then reflects from a smooth surface (use facets of about 5 degrees).");
    I18n::reg("rms_own_tip",
        "この部位だけの吸音率を使います。外すと役割の行の値 (灰色) を使います。",
        "Uses absorption of its own for this part. Without it the values of the role "
        "(grey) apply.");
    I18n::reg("rms_noband", "吸音表にこの役割の行がありません。ソルバーは 0.1 を使います",
              "The absorption table has no row for this role; the solvers use 0.1");
    I18n::reg("rms_up", "上", "Up");
    I18n::reg("rms_down", "下", "Down");
    I18n::reg("rms_many", "いろいろ", "Mixed");
    I18n::reg("rms_more",
        "部位が多いので、最初の %1 個だけを表に出しています。「向きごと」で作り直すと"
        "まとまります",
        "Only the first %1 parts are listed. Split by direction to group them");
    return true;
}();

enum Column { CName, CTri, CArea, CDir, CRole, CSmooth, COwn, CBand };
constexpr int kMaxRows = 400;

QString cells(const roommesh::Grid &g)
{
    return QLocale().toString(qlonglong(g.cells()));
}

// 表のセル。編集の通知の途中で作り直さないよう、有ればそのまま使う
QTableWidgetItem *cell(QTableWidget *t, int row, int column)
{
    QTableWidgetItem *it = t->item(row, column);
    if (it) return it;
    it = new QTableWidgetItem;
    const Qt::ItemFlags on = Qt::ItemIsEnabled | Qt::ItemIsSelectable;
    if (column == CName || column >= CBand) it->setFlags(on | Qt::ItemIsEditable);
    else if (column == CSmooth || column == COwn)
        it->setFlags(on | Qt::ItemIsUserCheckable);
    else it->setFlags(on);
    if (column == CTri || column == CArea || column >= CBand)
        it->setTextAlignment(Qt::AlignRight | Qt::AlignVCenter);
    if (column == CSmooth) it->setToolTip(I18n::tr("rms_smooth_tip"));
    if (column == COwn) it->setToolTip(I18n::tr("rms_own_tip"));
    t->setItem(row, column, it);
    return it;
}

// 室の側を向く法線の、一番大きい成分
QString facingText(const double f[3])
{
    int a = 0;
    for (int k = 1; k < 3; ++k) if (std::abs(f[k]) > std::abs(f[a])) a = k;
    if (std::abs(f[a]) < 0.5) return I18n::tr("rms_many");
    if (a == 2) return I18n::tr(f[2] > 0 ? "rms_up" : "rms_down");
    return QLatin1String(a == 0 ? f[a] > 0 ? "+X" : "-X" : f[a] > 0 ? "+Y" : "-Y");
}

int activeFills(const Project &p)
{
    int n = 0;
    for (const AcousticOpts::RoomFill &f : p.acoustic().roomFills)
        if (f.extra.value("enabled").toBool(true)) ++n;
    return n;
}

// 形の点検に効く中身が同じか。頂点と三角形は共有のままなら比較は一瞬で済む
bool sameRoom(const roommesh::Mesh &a, const roommesh::Mesh &b)
{
    if (a.parts.size() != b.parts.size() || a.vertices != b.vertices
        || a.unreadable != b.unreadable) return false;
    for (int i = 0; i < a.parts.size(); ++i)
        if (a.parts[i].role != b.parts[i].role || a.parts[i].name != b.parts[i].name
            || a.parts[i].smooth != b.parts[i].smooth
            || a.parts[i].triangles != b.parts[i].triangles) return false;
    return true;
}

} // namespace

RoomMeshSection::RoomMeshSection(Project *project, Source source, QWidget *parent)
    : SectionBox(I18n::tr("rms_section"), parent), m_p(project),
      m_source(std::move(source))
{
    const auto muted = [this](const QString &text) {
        auto *l = new QLabel(text, this);
        l->setWordWrap(true);
        l->setStyleSheet(QStringLiteral("color:#888888;"));
        return l;
    };
    vbox()->addWidget(muted(I18n::tr("rms_hint")));

    // 既定の窓ではタブの幅が 400 px ほどなので、短い行に分けて並べる
    const auto line = [this](std::initializer_list<QWidget *> widgets) {
        auto *h = new QHBoxLayout();
        for (QWidget *w : widgets) h->addWidget(w);
        h->addStretch(1);
        vbox()->addLayout(h);
    };

    // 取り込んだモデルから
    m_split = new QComboBox(this);             // 並びは roommesh::Split と同じ
    for (const char *k : { "rms_split_auto", "rms_split_part", "rms_split_crease",
                           "rms_split_dir" })
        m_split->addItem(I18n::tr(k));
    m_split->setToolTip(I18n::tr("rms_split_tip"));
    auto *make = new QPushButton(I18n::tr("rms_make"), this);
    line({ new QLabel(I18n::tr("rms_split"), this), m_split });
    line({ make });

    // ひな形から
    const auto length = [this](double lo, double hi) {
        auto *s = new QDoubleSpinBox(this);
        s->setRange(lo, hi);
        s->setDecimals(3);
        s->setSingleStep(0.1);
        s->setSuffix(QStringLiteral(" m"));
        s->setMaximumWidth(100);
        return s;
    };
    m_kind = new QComboBox(this);              // 並びは roommesh::Template::Kind と同じ
    m_kind->setObjectName(QStringLiteral("roomTemplate"));
    for (const char *k : { "rms_tpl_arc", "rms_tpl_vault", "rms_tpl_dome",
                           "rms_tpl_tilt" })
        m_kind->addItem(I18n::tr(k));
    for (int a = 0; a < 3; ++a) {
        m_size[a] = length(0.01, 10000.0);
        m_size[a]->setObjectName(QStringLiteral("roomSize%1").arg(a));
        m_size[a]->setSuffix(QString());       // 単位は見出しに書く
        m_size[a]->setMaximumWidth(86);
        // 打っている途中の値で、ふくらみまで直してしまわない
        m_size[a]->setKeyboardTracking(false);
    }
    m_sideLabel = new QLabel(this);
    m_side = new QComboBox(this);
    m_side->setObjectName(QStringLiteral("roomSide"));
    m_riseLabel = new QLabel(this);
    m_rise = length(-10000.0, 10000.0);
    m_rise->setObjectName(QStringLiteral("roomRise"));
    m_riseYLabel = new QLabel(I18n::tr("rms_tpl_rise_y"), this);
    m_riseY = length(-10000.0, 10000.0);
    m_riseY->setObjectName(QStringLiteral("roomRiseY"));
    m_riseY->setToolTip(I18n::tr("rms_tpl_tilt_tip"));
    auto *fromTpl = new QPushButton(I18n::tr("rms_tpl_make"), this);
    line({ new QLabel(I18n::tr("rms_tpl"), this), m_kind, m_sideLabel, m_side });
    line({ new QLabel(I18n::tr("rms_tpl_size"), this), m_size[0], m_size[1], m_size[2] });
    line({ m_riseLabel, m_rise, m_riseYLabel, m_riseY });
    line({ fromTpl });

    m_cell = new QDoubleSpinBox(this);
    m_cell->setObjectName(QStringLiteral("roomCell"));
    m_cell->setRange(0.0, 10.0);
    m_cell->setDecimals(4);
    m_cell->setSingleStep(0.01);
    m_cell->setSuffix(QStringLiteral(" m"));
    m_cell->setSpecialValueText(I18n::tr("rms_cell_auto"));
    m_cellInfo = muted(QString());
    auto *grid = new QHBoxLayout();
    grid->addWidget(new QLabel(I18n::tr("rms_cell"), this));
    grid->addWidget(m_cell);
    grid->addWidget(m_cellInfo, 1);
    vbox()->addLayout(grid);

    auto *btns = new QHBoxLayout();
    m_fit = new QPushButton(I18n::tr("rms_fit"), this);
    m_clear = new QPushButton(I18n::tr("rms_clear"), this);
    btns->addWidget(m_fit);
    btns->addWidget(m_clear);
    btns->addStretch(1);
    vbox()->addLayout(btns);

    m_note = new QLabel(this);
    m_note->setWordWrap(true);
    m_note->setVisible(false);
    vbox()->addWidget(m_note);
    m_state = new QLabel(this);
    m_state->setWordWrap(true);
    m_state->setTextInteractionFlags(Qt::TextSelectableByMouse);
    vbox()->addWidget(m_state);

    QStringList head{ I18n::tr("rms_c_name"), I18n::tr("rms_c_tri"),
                      I18n::tr("rms_c_area"), I18n::tr("rms_c_dir"),
                      I18n::tr("rms_c_role"), I18n::tr("rms_c_smooth"),
                      I18n::tr("rms_c_own"), QStringLiteral("125"),
                      QStringLiteral("250"), QStringLiteral("500"),
                      QStringLiteral("1k"), QStringLiteral("2k"),
                      QStringLiteral("4k") };
    m_table = new QTableWidget(0, int(head.size()), this);
    m_table->setHorizontalHeaderLabels(head);
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::ResizeToContents);
    m_table->verticalHeader()->setVisible(false);
    m_table->verticalHeader()->setDefaultSectionSize(26);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);
    m_table->setSelectionMode(QAbstractItemView::SingleSelection);
    m_table->horizontalHeaderItem(CRole)->setToolTip(I18n::tr("rms_role_tip"));
    m_table->horizontalHeaderItem(CSmooth)->setToolTip(I18n::tr("rms_smooth_tip"));
    m_table->horizontalHeaderItem(COwn)->setToolTip(I18n::tr("rms_own_tip"));
    vbox()->addWidget(m_table);
    m_more = muted(QString());
    vbox()->addWidget(m_more);

    connect(make, &QPushButton::clicked, this, [this] { makeRoom(); });
    connect(fromTpl, &QPushButton::clicked, this, [this] { makeTemplate(); });
    connect(m_kind, &QComboBox::currentIndexChanged, this,
            [this](int) { updateTemplateUi(true); });
    connect(m_side, &QComboBox::currentIndexChanged, this,
            [this](int) { updateTemplateUi(false); });
    for (auto *s : m_size)
        connect(s, &QDoubleSpinBox::valueChanged, this,
                [this](double) { updateTemplateUi(false); });
    connect(m_fit, &QPushButton::clicked, this, [this] { fitRange(); });
    connect(m_clear, &QPushButton::clicked, this, &RoomMeshSection::clearRoom);
    connect(m_cell, &QDoubleSpinBox::valueChanged, this,
            [this](double) { updateCellInfo(); });
    connect(m_table, &QTableWidget::cellChanged, this, &RoomMeshSection::applyTable);
    connect(m_table, &QTableWidget::itemSelectionChanged, this, [this] {
        if (!m_updating)
            emit partSelected(m_table->selectedItems().isEmpty()
                                  ? -1 : m_table->currentRow());
    });
    connect(project, &Project::changed, this, &RoomMeshSection::changed);
    connect(project, &Project::loaded, this, [this] {
        m_note->setVisible(false);             // 前のファイルでの結果を残さない
        changed();
    });
    refresh();
    updateTemplateUi(true);
}

void RoomMeshSection::showEvent(QShowEvent *e)
{
    SectionBox::showEvent(e);
    if (m_stale) refresh();
}

void RoomMeshSection::changed()
{
    if (m_updating) return;
    if (isVisible()) refresh();
    else m_stale = true;
}

void RoomMeshSection::setNote(const QString &text, bool ok)
{
    m_note->setText(text);
    m_note->setStyleSheet(QStringLiteral("color:%1; font-weight:600;")
                              .arg(QLatin1String(ok ? "#2E8B57" : "#B45309")));
    m_note->setVisible(!text.isEmpty());
}

double RoomMeshSection::cellFor(const double lo[3], const double hi[3]) const
{
    return m_cell->value() > 0.0 ? m_cell->value() : roommesh::suggestCell(lo, hi);
}

bool RoomMeshSection::makeRoom()
{
    int skipped = 0;
    const ImportedMesh src = m_source ? m_source(&skipped) : ImportedMesh();
    if (src.numTriangles <= 0) {
        setNote(I18n::tr("rms_nomodel"), false);
        return false;
    }
    if (refuseWithFills()) return false;
    roommesh::Built b = roommesh::build(
        src, static_cast<roommesh::Split>(m_split->currentIndex()));
    if (!b.check.ok()) {
        setNote(I18n::tr("rms_refused").arg(roommesh::describe(b.check)), false);
        return false;
    }
    const int kept = roommesh::carryOver(m_p->acoustic().roomMesh, b.mesh);
    QString s;
    if (b.flipped || b.doubled || b.removed)
        s += I18n::tr("rms_done_fix").arg(b.flipped).arg(b.doubled).arg(b.removed);
    if (skipped > 0) s += I18n::tr("rms_done_skip").arg(skipped);
    if (kept > 0) s += I18n::tr("rms_done_kept").arg(kept);
    return install(b.mesh, b.check, s);
}

bool RoomMeshSection::refuseWithFills()
{
    const int n = activeFills(*m_p);
    if (n > 0) setNote(I18n::tr("rms_fill").arg(n), false);
    return n > 0;
}

bool RoomMeshSection::install(const roommesh::Mesh &mesh, const roommesh::Check &check,
                              const QString &details)
{
    const roommesh::Grid g = roommesh::fitGrid(check.lo, check.hi,
                                               cellFor(check.lo, check.hi));
    if (!(g.cell > 0.0)) {
        setNote(I18n::tr("rms_nofit"), false);
        return false;
    }
    m_p->acoustic().roomMesh = mesh;
    roommesh::applyGrid(*m_p, g);
    setNote(I18n::tr("rms_done").arg(g.n[0]).arg(g.n[1]).arg(g.n[2]).arg(g.cell)
                + details, true);
    m_p->touch();
    refresh();
    return true;
}

// ── ひな形 ──────────────────────────────────────────────────────────────────

roommesh::Template RoomMeshSection::templateSpec(double size[3]) const
{
    roommesh::Template t;
    t.kind = static_cast<roommesh::Template::Kind>(m_kind->currentIndex());
    t.side = qMax(0, m_side->currentIndex());
    t.rise = m_rise->value();
    t.riseY = m_riseY->value();
    for (int a = 0; a < 3; ++a) size[a] = m_size[a]->value();
    return t;
}

// 形ごとに欄を出し分ける。形を替えたとき・上限を超えたときは、ほどよい値を入れる
void RoomMeshSection::updateTemplateUi(bool newKind)
{
    typedef roommesh::Template::Kind K;
    double size[3];
    roommesh::Template t = templateSpec(size);
    const bool arc = t.kind == K::ArcRear, vault = t.kind == K::Vault,
               tilt = t.kind == K::Tilted;
    if (newKind) {
        const QSignalBlocker block(m_side);
        m_side->clear();
        if (arc) m_side->addItems({ "+X", "-X", "+Y", "-Y" });
        if (vault) m_side->addItems({ "X", "Y" });
        t.side = 0;
        m_sideLabel->setText(I18n::tr(arc ? "rms_tpl_side" : "rms_tpl_axis"));
        m_side->setVisible(arc || vault);
        m_sideLabel->setVisible(arc || vault);
        m_riseLabel->setText(I18n::tr(arc ? "rms_tpl_rise_arc"
                                      : vault ? "rms_tpl_rise_vault"
                                      : tilt ? "rms_tpl_rise_x" : "rms_tpl_rise_dome"));
        m_rise->setToolTip(I18n::tr(tilt ? "rms_tpl_tilt_tip" : "rms_tpl_rise_tip"));
        m_rise->setMinimum(tilt ? -10000.0 : t.kind == K::Dome ? 0.0 : 0.01);
        m_riseY->setVisible(tilt);
        m_riseYLabel->setVisible(tilt);
    }
    const double most = roommesh::riseLimit(t, size);
    if (newKind || (tilt ? std::abs(t.rise) + std::abs(t.riseY) : t.rise) > most) {
        m_rise->setValue(std::round((tilt ? 0.15 : 0.4) * most * 100.0) / 100.0);
        m_riseY->setValue(tilt ? std::round(0.1 * most * 100.0) / 100.0 : 0.0);
    }
}

void RoomMeshSection::updateTemplateSize()
{
    double box[6];
    const bool room = m_model && m_model->check().ok();
    double most = 0.0;
    for (int a = 0; a < 3; ++a) {
        box[a] = room ? m_model->check().lo[a] : m_p->mesh(a).min();
        box[3 + a] = room ? m_model->check().hi[a] : m_p->mesh(a).max();
        most = std::max(most, box[3 + a] - box[a]);
    }
    if (!(most >= 1.0)) {          // 室らしくない (電磁波の初期値など) : 中くらいのホール
        const double hall[6] = { 0, 0, 0, 20, 14, 8 };
        std::copy(hall, hall + 6, box);
    }
    if (std::equal(box, box + 6, m_box)) return;     // 入力した値を消さない
    std::copy(box, box + 6, m_box);
    for (int a = 0; a < 3; ++a) {
        const QSignalBlocker block(m_size[a]);
        m_size[a]->setValue(box[3 + a] - box[a]);
    }
    updateTemplateUi(false);
}

bool RoomMeshSection::makeTemplate()
{
    refresh();                                       // 今の室の位置に合わせる
    if (refuseWithFills()) return false;
    double size[3], hi[3];
    const roommesh::Template t = templateSpec(size);
    for (int a = 0; a < 3; ++a) hi[a] = m_box[a] + size[a];
    roommesh::Mesh mesh = roommesh::fromTemplate(t, m_box, hi);
    if (mesh.isEmpty()) {
        const bool tilt = t.kind == roommesh::Template::Kind::Tilted;
        // 出した値をそのまま入れれば作れるように、1 mm 単位で切り捨てる
        const double most = std::floor(roommesh::riseLimit(t, size) * 1e3 + 1e-6) / 1e3;
        setNote(I18n::tr("rms_tpl_bad")
                    .arg(tilt ? I18n::tr("rms_tpl_sum") : m_riseLabel->text())
                    .arg(most, 0, 'g', 8), false);
        return false;
    }
    // 同じ名前の部位の材質を引き継ぐ (大きさだけ変えて作り直すとき)
    int kept = 0;
    for (roommesh::Part &q : mesh.parts)
        for (const roommesh::Part &old : m_p->acoustic().roomMesh.parts)
            if (old.name == q.name && old.role == q.role) {
                const QVector<int> tri = q.triangles;
                const bool smooth = q.smooth;
                q = old;
                q.triangles = tri;
                q.smooth = smooth;
                ++kept;
                break;
            }
    return install(mesh, roommesh::Model(mesh).check(),
                   kept > 0 ? I18n::tr("rms_done_kept").arg(kept) : QString());
}

void RoomMeshSection::clearRoom()
{
    m_p->acoustic().roomMesh = roommesh::Mesh();
    setNote(I18n::tr("rms_cleared"), true);
    emit partSelected(-1);
    m_p->touch();
    refresh();
}

bool RoomMeshSection::fitRange()
{
    refresh();
    if (!m_model || !m_model->check().ok()) return false;
    const roommesh::Check &c = m_model->check();
    const roommesh::Grid g = roommesh::fitGrid(c.lo, c.hi, cellFor(c.lo, c.hi));
    if (!(g.cell > 0.0)) {
        setNote(I18n::tr("rms_nofit"), false);
        return false;
    }
    roommesh::applyGrid(*m_p, g);
    setNote(I18n::tr("rms_fitted").arg(g.n[0]).arg(g.n[1]).arg(g.n[2]).arg(g.cell),
            true);
    m_p->touch();
    refresh();
    return true;
}

void RoomMeshSection::updateCellInfo()
{
    if (!m_model || !m_model->check().ok()) {
        m_cellInfo->clear();
        return;
    }
    const roommesh::Check &c = m_model->check();
    const roommesh::Grid g = roommesh::fitGrid(c.lo, c.hi, cellFor(c.lo, c.hi));
    m_cellInfo->setText(g.cell > 0.0
        ? I18n::tr("rms_cell_info").arg(cells(g), QString::number(g.fmaxHz(), 'f', 0))
              + (m_cell->value() > 0.0 ? QString()
                                       : QStringLiteral(" (%1 m)").arg(g.cell))
        : I18n::tr("rms_nofit"));
}

void RoomMeshSection::refresh()
{
    m_stale = false;
    const roommesh::Mesh &mesh = m_p->acoustic().roomMesh;
    const bool have = !mesh.isEmpty();
    const bool rebuilt = have && (!m_model || !sameRoom(m_model->mesh(), mesh));
    if (!have) m_model.reset();
    else if (rebuilt) m_model.reset(new roommesh::Model(mesh));
    if (!have || rebuilt)
        m_info = m_model ? m_model->parts() : QVector<roommesh::PartInfo>();

    // 音源・受音点・範囲のどれも変わっていなければ、点検の結果はそのまま
    QVector<double> seen;
    for (int a = 0; a < 3; ++a) seen << m_p->mesh(a).nodes;
    for (int a = 0; a < 3; ++a) for (int d : m_p->mesh(a).divs) seen << d;
    for (const Feed &f : m_p->feeds()) seen << f.x << f.y << f.z;
    seen << m_p->feeds().size() << m_p->acoustic().multiSource << activeFills(*m_p);
    for (const Probe &r : m_p->probes()) seen << r.x << r.y << r.z;
    if (rebuilt || !have || seen != m_seen) {
        m_seen = seen;
        QStringList text;
        QString color = QStringLiteral("#888888");
        if (!have) text << I18n::tr("rms_none");
        else {
            const roommesh::Check &c = m_model->check();
            const QStringList bad = roommesh::problems(*m_p, *m_model),
                              warn = roommesh::warnings(*m_model);
            if (c.ok())
                text << I18n::tr("rms_size")
                            .arg(QLocale().toString(c.triangles))
                            .arg(mesh.parts.size())
                            .arg(c.volume, 0, 'g', 5).arg(c.surface, 0, 'g', 5)
                            .arg(c.hi[0] - c.lo[0], 0, 'g', 4)
                            .arg(c.hi[1] - c.lo[1], 0, 'g', 4)
                            .arg(c.hi[2] - c.lo[2], 0, 'g', 4);
            for (const QString &s : bad + warn) text << QStringLiteral("⚠ ") + s;
            color = bad.isEmpty() && warn.isEmpty() ? QStringLiteral("#2E8B57")
                                                    : QStringLiteral("#B45309");
        }
        m_state->setStyleSheet(QStringLiteral("color:%1;").arg(color));
        m_state->setText(text.join(QLatin1Char('\n')));
    }
    updateTemplateSize();
    m_fit->setEnabled(m_model && m_model->check().ok());
    m_clear->setEnabled(have);
    updateCellInfo();
    fillTable();
}

// 部位の表 (model → widgets)。吸音率は、独自の値が無ければ役割の行を灰色で見せる
void RoomMeshSection::fillTable()
{
    const roommesh::Mesh &mesh = m_p->acoustic().roomMesh;
    const int rows = qMin(int(mesh.parts.size()), kMaxRows);
    m_updating = true;
    m_table->setRowCount(rows);
    for (int r = 0; r < rows; ++r) {
        const roommesh::Part &q = mesh.parts[r];
        const bool known = r < m_info.size();
        cell(m_table, r, CName)->setText(q.name);
        cell(m_table, r, CTri)->setText(QLocale().toString(q.triangles.size() / 3));
        cell(m_table, r, CArea)->setText(
            known ? QString::number(m_info[r].area, 'g', 4) : QString());
        cell(m_table, r, CDir)->setText(
            known && m_model->check().ok() ? facingText(m_info[r].facing) : QString());
        auto *role = qobject_cast<QComboBox *>(m_table->cellWidget(r, CRole));
        if (!role) {
            role = new QComboBox(m_table);
            int widest = 0;
            for (const char *k : { "rmesh_role1", "rmesh_role2", "rmesh_role3",
                                   "rmesh_role4" }) {
                role->addItem(I18n::tr(k));
                widest = qMax(widest, role->fontMetrics().horizontalAdvance(I18n::tr(k)));
            }
            role->setMinimumWidth(widest + 44);    // 列の幅はこれで決まる (余白と矢印)
            role->setToolTip(I18n::tr("rms_role_tip"));
            m_table->setCellWidget(r, CRole, role);
            connect(role, &QComboBox::currentIndexChanged, this,
                    [this, r](int) { applyTable(r, CRole); });
        }
        role->setCurrentIndex(q.role >= 1 && q.role <= 4 ? q.role - 1 : -1);
        cell(m_table, r, CSmooth)->setCheckState(q.smooth ? Qt::Checked
                                                          : Qt::Unchecked);
        cell(m_table, r, COwn)->setCheckState(q.hasAlpha ? Qt::Checked
                                                         : Qt::Unchecked);
        const AbsorptionRow *wall = nullptr;
        for (const AbsorptionRow &w : m_p->acoustic().absorption)
            if (!wall && w.enabled && w.role == q.role) wall = &w;
        for (int b = 0; b < 6; ++b) {
            const double a = q.hasAlpha ? q.alpha[b] : wall ? wall->alpha[b] : 0.1;
            QTableWidgetItem *it = cell(m_table, r, CBand + b);
            it->setText(QString::number(a, 'g', 4));
            it->setData(Qt::ForegroundRole, q.hasAlpha
                ? QVariant() : QVariant(QBrush(QColor("#888888"))));
            it->setToolTip(I18n::tr(q.hasAlpha || wall ? "rms_own_tip"
                                                       : "rms_noband"));
        }
    }
    m_table->setVisible(rows > 0);
    m_table->setMinimumHeight(qMin(rows, 10) * 26 + 40);
    m_more->setVisible(mesh.parts.size() > rows);
    m_more->setText(I18n::tr("rms_more").arg(rows));
    m_updating = false;
}

// 表の 1 か所の編集を Project に書く
void RoomMeshSection::applyTable(int row, int column)
{
    if (m_updating) return;
    QVector<roommesh::Part> &parts = m_p->acoustic().roomMesh.parts;
    if (row < 0 || row >= parts.size()) return;
    roommesh::Part &q = parts[row];
    const QTableWidgetItem *it = m_table->item(row, column);
    if (column == CRole) {
        const auto *role = qobject_cast<QComboBox *>(m_table->cellWidget(row, CRole));
        if (!role || role->currentIndex() < 0) return;
        q.role = role->currentIndex() + 1;
    } else if (!it) {
        return;
    } else if (column == CName) {
        q.name = it->text();
    } else if (column == CSmooth) {
        q.smooth = it->checkState() == Qt::Checked;
    } else if (column == COwn || column >= CBand) {
        double a[6];
        bool ok = true;
        for (int b = 0; ok && b < 6; ++b) {
            const QTableWidgetItem *c = m_table->item(row, CBand + b);
            a[b] = c ? c->text().toDouble(&ok) : 0.0;
            ok = ok && a[b] >= 0.0 && a[b] <= 1.0;
        }
        // 0〜1 の数でなければ書かず、下の fillTable で元の表示に戻す
        const bool own = column >= CBand || it->checkState() == Qt::Checked;
        if (!own) q.hasAlpha = false;
        else if (ok) {
            q.hasAlpha = true;
            std::copy(a, a + 6, q.alpha);
        }
    }
    m_p->touch();
    refresh();
}

} // namespace ofd
