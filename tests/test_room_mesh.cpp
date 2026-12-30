// test_room_mesh.cpp — 「室をモデルから作る」(ADR-0019) を実際のタブで動かす。
//
// 使い方: ofdx_test_room_mesh <mock_acoustic_solver のパス>
// 取込 (mm 単位の OBJ) → 室にする → 表の編集 → モデルを動かして作り直す →
// 他のタブでの扱い → 計算 (モックソルバー) → 保存・読み込み → やめる、の順に
// 見る。期待値は L 字の平面 (8 x 6 m から 4 x 3 m を除く、高さ 3 m) の公式 :
// 床 36 m²、周 28 m、V = 108、S = 156。
#include <QAbstractButton>
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QThread>
#include <QTimer>
#include <cmath>
#include <cstdio>

#include "I18n.h"
#include "MainWindow.h"
#include "core/Project.h"
#include "core/RoomFill.h"
#include "core/RoomMesh.h"
#include "io/OfdIO.h"
#include "kernel/AcousticRunner.h"
#include "tabs/AcousticSolverTab.h"
#include "tabs/AcousticSourceTab.h"
#include "tabs/GeometryTab.h"
#include "tabs/MeshTab.h"
#include "tabs/RoomAcousticsTab.h"
#include "tabs/RoomMeshSection.h"
#include "widgets/Viewport3D.h"

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const char *what)
{
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::fprintf(stderr, "FAIL: %s\n", what);
}
static bool near(double a, double b, double rel = 1e-5)
{
    return std::fabs(a - b) <= rel * std::fabs(b);
}

// L 字の室 [mm]。床と天井は 1 枚の多角形。open なら天井を欠く
static bool writeRoom(const QString &path, bool open, bool chair)
{
    static const int k[6][2] = { {0,0}, {8000,0}, {8000,3000}, {4000,3000},
                                 {4000,6000}, {0,6000} };
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate)) return false;
    QTextStream o(&f);
    for (int z = 0; z <= 3000; z += 3000)
        for (const auto &v : k) o << "v " << v[0] << ' ' << v[1] << ' ' << z << "\n";
    o << "g floor\nf 6 5 4 3 2 1\n";
    o << "g walls\n";
    for (int i = 0; i < 6; ++i) {
        const int j = (i + 1) % 6;
        o << "f " << i + 1 << ' ' << j + 1 << ' ' << j + 7 << ' ' << i + 7 << "\n";
    }
    if (!open) o << "g ceiling\nf 7 8 9 10 11 12\n";
    if (chair) {                                   // 1 m の立方体 (部品の表で外す)
        for (int i = 0; i < 8; ++i)
            o << "v " << (i & 1 ? 2000 : 1000) << ' ' << (i & 2 ? 2000 : 1000) << ' '
              << (i & 4 ? 1500 : 500) << "\n";
        o << "g chair\nf 13 15 16 14\nf 17 18 20 19\nf 13 14 18 17\n"
             "f 15 19 20 16\nf 13 17 19 15\nf 14 16 20 18\n";
    }
    return true;
}

// 3D 表示を描いた結果に、その色に近い画素があるか
static int pixels(const QImage &img, const QColor &c)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x) {
            const QColor q = img.pixelColor(x, y);
            n += std::abs(q.red() - c.red()) + std::abs(q.green() - c.green())
                     + std::abs(q.blue() - c.blue()) < 12;
        }
    return n;
}

static QPushButton *buttonIn(QWidget *w, const char *key)
{
    for (auto *b : w->findChildren<QPushButton *>())
        if (b->text() == I18n::tr(QLatin1String(key))) return b;
    return nullptr;
}

// メッシュの室があるときの、他のタブ
static void otherTabs(Project &p)
{
    MeshTab grid(&p);
    QTableWidget *x = nullptr;
    for (auto *t : grid.findChildren<QTableWidget *>()) if (!x) x = t;
    const auto shown = [&] {
        return x && x->rowCount() == p.mesh(0).nodes.size()
            && near(x->item(0, 0)->text().toDouble() + 1e3, p.mesh(0).nodes[0] + 1e3, 1e-12)
            && x->item(0, 1)->text().toInt() == p.mesh(0).divs[0];
    };
    check(shown(), "the mesh tab shows the region");
    const MeshAxis keep = p.mesh(0);
    p.mesh(0).nodes = { -1.0, 4.0, 9.0 };
    p.mesh(0).divs = { 20, 25 };
    p.touch();
    check(shown() && x->rowCount() == 3, "and follows a change made elsewhere");
    p.mesh(0) = keep;
    p.touch();

    RoomAcousticsTab hall(&p);
    if (auto *take = hall.findChild<QPushButton *>("raFromModel")) take->click();
    const AcousticOpts &a = p.acoustic();
    check(near(a.volume, 108) && near(a.surface, 156) && near(a.roomL, 8)
          && near(a.roomW, 6) && near(a.roomH, 3),
          "the hall tab takes V and S from the mesh room");

    // 1 個は L 字の欠けた所 (囲む箱の中・室の外)
    AcousticSourceTab src(&p);
    AcousticSourceRow in, out;
    in.x_m = 1; in.y_m = 5; in.z_m = 1.5;
    out.x_m = 6; out.y_m = 5; out.z_m = 1.5;
    p.acoustic().sources = { in, out };
    QString asked;
    QTimer::singleShot(0, [&asked] {
        for (QWidget *w : QApplication::topLevelWidgets())
            if (auto *m = qobject_cast<QMessageBox *>(w)) {
                asked = m->text();
                m->reject();
            }
    });
    if (auto *sync = buttonIn(&src, "asrc_btn_sync")) sync->click();
    check(asked.contains(QString::fromUtf8("1 個は、モデルから作った室の外"))
          && p.feeds().size() == 1, "a source in the notch is counted as outside");

    // 「室の一部」の欄は、メッシュの室があるあいだ使えない
    Geometry box;
    box.shape = 1;
    p.geometries() = { box };
    AcousticSolverTab run(&p);
    const auto usable = [&] {
        for (auto *t : run.findChildren<QTableWidget *>())
            if (t->columnCount() == 10 && t->rowCount() == 1)
                if (auto *c = qobject_cast<QComboBox *>(t->cellWidget(0, 3)))
                    return c->isEnabled() ? 1 : 0;
        return -1;
    };
    check(usable() == 0, "part of room is off while there is a mesh room");
    const roommesh::Mesh room = p.acoustic().roomMesh;
    p.acoustic().roomMesh = roommesh::Mesh();
    p.touch();
    check(usable() == 1, "and on without one");
    p.acoustic().roomMesh = room;
    p.geometries().clear();
    p.touch();
}

// 計算 : room_mesh を書くソルバーの結果だけを使う
static void solverRuns(Project &p, const QString &mock)
{
    AcousticSolverTab tab(&p);
    p.operaAcoustic().solverBackend = int(AcousticBackend::ExternalFDTD);
    p.operaAcoustic().solverExecutable = mock;
    p.touch();
    const QString dir = QFileInfo(p.filePath()).path() + "/acoustic_run/";
    const auto run = [&](const char *key) {
        QPushButton *b = buttonIn(&tab, key);
        if (!b || !b->isEnabled()) return false;
        b->click();
        QElapsedTimer t;
        t.start();
        QApplication::processEvents();
        while (!b->isEnabled() && t.elapsed() < 30000) {
            QThread::msleep(5);
            QApplication::processEvents();
        }
        return b->isEnabled();
    };
    const auto shows = [&](const QString &part) {
        for (auto *l : tab.findChildren<QLabel *>())
            if (l->text().contains(part)) return true;
        for (auto *l : tab.findChildren<QPlainTextEdit *>())
            if (l->toPlainText().contains(part)) return true;
        return false;
    };
    const QString old = I18n::tr("acs_no_roommesh").section(QString::fromUtf8("。"), 0, 0);
    check(run("acs_run") && p.operaAcoustic().rirPath == dir + "rir.wav"
          && QFile::exists(dir + "rir.wav") && !shows(old),
          "a solver that knows mesh rooms: the result is used");
    p.operaAcoustic().rirPath.clear();
    qputenv("OFDX_MOCK_OLD_SOLVER", "1");
    check(run("acs_run") && p.operaAcoustic().rirPath.isEmpty()
          && !QFile::exists(dir + "rir.wav") && shows(old) && shows(mock),
          "an older solver: the result is thrown away and the reason is shown");

    // ハイブリッド (名前で探すので、名前を変えて置く)
    QTemporaryDir home;
    const QString ext = QFileInfo(mock).suffix().isEmpty()
        ? QString() : "." + QFileInfo(mock).suffix();
    check(QFile::copy(mock, home.filePath("ofdx_acoustic_fdtd" + ext))
          && QFile::copy(mock, home.filePath("ofdx_acoustic_ga" + ext)), "solvers copied");
    qputenv("OPENFDTD_ACOUSTICS_HOME", home.path().toLocal8Bit());
    p.operaAcoustic().solverExecutable.clear();
    p.touch();
    check(run("acs_hy_runlow") && !QFile::exists(dir + "hybrid_fdtd/rir.wav")
          && shows(I18n::tr("acs_hy_failed").section('%', 0, 0)) && shows(old),
          "low band only: an older solver is refused too");
    qunsetenv("OFDX_MOCK_OLD_SOLVER");
    check(run("acs_hy_runhigh") && QFile::exists(dir + "hybrid_ga/rir.wav"),
          "high band only: the result is kept");

    // solver.log の注意は画面のログと状態欄に出る (無ければ出ない)
    const QString note = I18n::tr("acs_warn_count").section('%', 0, 0);
    check(!shows("warning: mock") && !shows(note), "no warning: nothing is shown");
    qputenv("OFDX_MOCK_WARNING", "1");
    p.operaAcoustic().rirPath.clear();
    p.touch();
    auto *cross = tab.findChild<QLineEdit *>("hyCross");
    check(cross != nullptr, "the crossover field exists");
    if (!cross) return;
    cross->setText("500");
    // 一括 : 2 本 → 合成 (別スレッド) → 可聴化の RIR
    const QString mixed = dir + "hybrid_fdtd/hybrid_rir.wav";
    check(run("acs_hy_runall") && QFile::exists(mixed)
          && p.operaAcoustic().rirPath == mixed && shows("warning: mock")
          && shows(I18n::tr("acs_warn_count").arg(2)),
          "both bands: the combined result is used and the warnings are counted");
    qunsetenv("OFDX_MOCK_WARNING");
    // 合成の途中で入力が変わったら使わない
    QFile::remove(mixed);
    auto *mix = buttonIn(&tab, "acs_hy_run");
    mix->click();
    check(!mix->isEnabled() && !buttonIn(&tab, "acs_run")->isEnabled()
          && !buttonIn(&tab, "acs_hy_runall")->isEnabled(),
          "nothing else can start while combining");
    cross->setText("600");
    QElapsedTimer t;
    t.start();
    while (!mix->isEnabled() && t.elapsed() < 30000) {
        QThread::msleep(5);
        QApplication::processEvents();
    }
    check(mix->isEnabled() && !QFile::exists(mixed) && shows(I18n::tr("acs_hy_stale")),
          "a change while combining: the result is thrown away");
    check(run("acs_hy_run") && QFile::exists(mixed) && !shows(I18n::tr("acs_hy_stale")),
          "and combining again works");
    qunsetenv("OPENFDTD_ACOUSTICS_HOME");
}

// アプリ全体 : 部位を選ぶと 3D 表示が変わる (接続の受け手が無い警告も出ない)。
// ドメインの切替は全画面の配色を塗り直して 10 秒以上かかるので、3D 表示だけを
// 音響にする
static QStringList g_warnings;
static void inMainWindow(const roommesh::Mesh &mesh)
{
    qInstallMessageHandler([](QtMsgType, const QMessageLogContext &, const QString &s) {
        if (s.contains("QObject::connect")) g_warnings << s;
    });
    MainWindow::setAutomation(true);
    MainWindow w;
    qInstallMessageHandler(nullptr);
    check(g_warnings.isEmpty(), "the main window makes every connection");
    auto *view = w.findChild<Viewport3D *>();
    auto *sec = w.findChild<RoomMeshSection *>();
    auto *project = w.findChild<Project *>();
    auto *table = sec ? sec->findChild<QTableWidget *>() : nullptr;
    check(view && project && table, "the 3D view and the section are there");
    if (!view || !project || !table) return;
    project->acoustic().roomMesh = mesh;
    project->touch();
    sec->refresh();
    view->setDomain(Domain::Acoustic);
    view->setViewStyle(ViewStyle::Solid);
    view->grab();                                  // 1 回目は大きさが決まるだけ
    const QImage a = view->grab().toImage();
    table->selectRow(0);
    const QImage b = view->grab().toImage();
    table->clearSelection();
    check(table->rowCount() == 3 && a != b && view->grab().toImage() == a,
          "selecting a part changes the 3D view, and clearing puts it back");
}

// ひな形から作る : 欄の出し分け、できた室、断るとき、作り直し
static void templates()
{
    Project p;
    const double top[3] = { 20, 12, 8 };
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { 0.0, top[a] };
        p.mesh(a).divs = { 10 };
    }
    p.geometries().clear();
    Feed f;   f.x = 6;  f.y = 6; f.z = 1.5;
    Probe r;  r.x = 13; r.y = 5; r.z = 1.2;
    p.feeds() = { f };
    p.probes() = { r };
    p.setActiveDomain(Domain::Acoustic);
    GeometryTab tab(&p);
    tab.show();
    auto *sec = tab.findChild<RoomMeshSection *>();
    auto *kind = sec->findChild<QComboBox *>("roomTemplate");
    auto *side = sec->findChild<QComboBox *>("roomSide");
    auto *rise = sec->findChild<QDoubleSpinBox *>("roomRise");
    auto *riseY = sec->findChild<QDoubleSpinBox *>("roomRiseY");
    QDoubleSpinBox *size[3];
    for (int a = 0; a < 3; ++a)
        size[a] = sec->findChild<QDoubleSpinBox *>(QString("roomSize%1").arg(a));
    QPushButton *make = nullptr;
    for (auto *b : sec->findChildren<QPushButton *>())
        if (b->text() == I18n::tr("rms_tpl_make")) make = b;
    check(kind && side && rise && riseY && size[0] && size[1] && size[2] && make,
          "template controls exist");
    if (!kind || !side || !rise || !riseY || !size[2] || !make) return;
    const auto says = [&](const QString &part) {
        for (auto *l : sec->findChildren<QLabel *>())
            if (!l->isHidden() && l->text().contains(part)) return true;
        return false;
    };
    const roommesh::Mesh &mesh = p.acoustic().roomMesh;
    const auto fills = [&](double x, double y, double z) {   // 原点からの箱に収まる
        const roommesh::Check c = roommesh::Model(mesh).check();
        const double hi[3] = { x, y, z };
        bool ok = c.ok() && roommesh::gridFits(p, c);
        for (int a = 0; a < 3; ++a)
            ok = ok && std::abs(c.lo[a]) < 1e-6 && std::abs(c.hi[a] - hi[a]) < 1e-6;
        return ok;
    };

    check(size[0]->value() == 20 && size[1]->value() == 12 && size[2]->value() == 8,
          "the size starts from the solver region");
    // どの形も同じ箱に収まる。続けて作っても、室が動いたり大きくなったりしない
    const int curved[4] = { 1, 1, 2, 0 };
    for (int k = 0; k < 4; ++k) {
        kind->setCurrentIndex(k);
        check(side->isHidden() == (k > 1) && side->count() == (k == 0 ? 4 : k == 1 ? 2 : 0)
              && riseY->isHidden() == (k < 3) && !rise->isHidden() && rise->value() > 0,
              "each template shows its own fields");
        make->click();
        int n = 0;
        for (const roommesh::Part &q : mesh.parts) n += q.smooth;
        check(fills(20, 12, 8) && n == curved[k]
              && !says(QString::fromUtf8("⚠")), "the template becomes the room");
    }
    check(near(roommesh::Model(mesh).check().volume,
               240 * (8 - (rise->value() + riseY->value()) / 2)),
          "the drops of the tilted ceiling are used");
    // 曲げる壁・軸の選択
    kind->setCurrentIndex(0);
    side->setCurrentIndex(3);
    make->click();
    check(fills(20, 12, 8) && !roommesh::Model(mesh).contains(0.1, 0.1, 4)
          && !roommesh::Model(mesh).contains(19.9, 0.1, 4)
          && roommesh::Model(mesh).contains(0.1, 11.9, 4), "the chosen wall is curved");
    kind->setCurrentIndex(1);
    side->setCurrentIndex(1);
    make->click();
    check(fills(20, 12, 8) && roommesh::Model(mesh).contains(10, 0.1, 7.9)
          && !roommesh::Model(mesh).contains(0.1, 6, 7.9), "the vault runs along Y");

    // ── 大きさを変えて作り直す : 部位の材質は残る ──
    p.acoustic().roomMesh.parts[1].hasAlpha = true;
    p.acoustic().roomMesh.parts[1].alpha[2] = 0.7;
    size[0]->setValue(24);
    size[2]->setValue(9);
    make->click();
    check(fills(24, 12, 9) && mesh.parts.size() == 6 && mesh.parts[1].hasAlpha
          && mesh.parts[1].alpha[2] == 0.7 && mesh.parts[1].smooth
          && !mesh.parts[0].hasAlpha && says(I18n::tr("rms_done_kept").arg(6)),
          "a new size keeps the absorption of the parts");
    // ── 上限 ──
    const QByteArray before = OfdxIO::serialize(p, QString());
    size[2]->setValue(3);
    size[0]->setValue(4);                              // 軸は Y : 幅 4 m
    check(rise->value() <= 2.0 && rise->value() > 0, "a smaller size limits the rise");
    rise->setValue(2.5);
    make->click();
    check(OfdxIO::serialize(p, QString()) == before && says("2 m"),
          "a rise above the limit is refused, nothing is changed");
    rise->setValue(2.0);
    make->click();
    check(fills(4, 12, 3), "the limit itself works");
    kind->setCurrentIndex(3);
    rise->setValue(-2);
    riseY->setValue(2);
    make->click();
    check(says(I18n::tr("rms_tpl_sum")) && says("2.7 m") && mesh.parts.size() == 6
          && mesh.parts[1].smooth, "both drops count towards the limit");
    riseY->setValue(0.5);
    make->click();
    check(fills(4, 12, 3) && roommesh::Model(mesh).contains(0.1, 11.9, 2.9)
          && !roommesh::Model(mesh).contains(3.9, 0.1, 1.0),
          "a negative drop raises the other side");
    kind->setCurrentIndex(1);
    rise->setValue(-3);
    check(rise->value() > 0, "only the tilted ceiling takes negative values");

    // ── 「室の一部」がある間は作らない ──
    p.acoustic().roomMesh = roommesh::Mesh();
    const double lo[3] = { 0, 0, 0 }, hi[3] = { 8, 6, 3 };
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { lo[a], hi[a] };
        p.mesh(a).divs = { 10 };
    }
    roomfill::apply(p, roomfill::build({ roomfill::Shape::Gable, 0, false, 2.0 }, lo, hi));
    p.touch();
    check(size[0]->value() == 8 && size[1]->value() == 6 && size[2]->value() == 3,
          "without a room the size follows the solver region");
    make->click();
    check(mesh.isEmpty() && p.acoustic().roomFills.size() == 2,
          "with part-of-room boxes the template is refused");
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    if (argc < 2) return 2;
    I18n::instance().setLanguage("ja");
    qunsetenv("OFDX_ACOUSTIC_SOLVER");             // 環境の設定に左右されない
    qunsetenv("OPENFDTD_ACOUSTICS_HOME");
    QTemporaryDir dir;
    const QString obj = dir.filePath("room.obj"), hole = dir.filePath("hole.obj"),
                  full = dir.filePath("chair.obj");
    check(writeRoom(obj, false, false) && writeRoom(hole, true, false)
          && writeRoom(full, false, true), "sample models written");

    Project p;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { 0.0, 5.0 };
        p.mesh(a).divs = { 10 };
    }
    p.geometries().clear();
    Feed f;   f.x = 1; f.y = 5; f.z = 1.5;
    Probe r;  r.x = 6; r.y = 1.5; r.z = 1.2;
    p.feeds() = { f };
    p.probes() = { r };
    p.acoustic().absorption.clear();
    AbsorptionRow wall;                            // 側壁の行だけを持つ吸音表
    wall.role = AbsorptionRow::SideWall;
    for (int b = 0; b < 6; ++b) wall.alpha[b] = 0.05 * (b + 1);
    p.acoustic().absorption << wall;

    GeometryTab tab(&p);
    auto *sec = tab.findChild<RoomMeshSection *>();
    check(sec != nullptr, "the section exists");
    if (!sec) return 1;
    check(sec->isHidden(), "hidden outside the acoustic domain");
    p.setActiveDomain(Domain::Acoustic);
    check(!sec->isHidden(), "shown in the acoustic domain");
    tab.show();                                    // 見えている間は編集に追随する

    const auto button = [&](const char *key) {
        for (auto *b : sec->findChildren<QPushButton *>())
            if (b->text() == I18n::tr(QLatin1String(key))) return b;
        return static_cast<QPushButton *>(nullptr);
    };
    const auto says = [&](const QString &part) {
        for (auto *l : sec->findChildren<QLabel *>())
            if (!l->isHidden() && l->text().contains(part)) return true;
        return false;
    };
    QPushButton *make = button("rms_make"), *fit = button("rms_fit"),
                *clear = button("rms_clear");
    auto *table = sec->findChild<QTableWidget *>();
    auto *split = sec->findChild<QComboBox *>();
    auto *cell = sec->findChild<QDoubleSpinBox *>("roomCell");
    check(make && fit && clear && table && split && cell, "controls exist");
    if (!make || !fit || !clear || !table || !split || !cell) return 1;

    const QByteArray before = OfdxIO::serialize(p, dir.path());
    make->click();
    check(p.acoustic().roomMesh.isEmpty() && p.mesh(0).nodes[1] == 5.0
          && OfdxIO::serialize(p, dir.path()) == before && !fit->isEnabled()
          && !clear->isEnabled(), "nothing to use: nothing is changed");

    // ── 取込 → 室 ──
    for (auto *b : tab.findChildren<QAbstractButton *>())
        if (b->text() == QLatin1String("mm")) b->click();
    tab.importModel(obj);
    make->click();
    const roommesh::Mesh &mesh = p.acoustic().roomMesh;
    roommesh::Check c = roommesh::Model(mesh).check();
    check(c.ok() && near(c.volume, 108) && near(c.surface, 156),
          "the mm model becomes a room of 108 m3 and 156 m2");
    check(roommesh::gridFits(p, c) && p.mesh(0).min() < 0 && p.mesh(2).max() > 3
          && p.totalCells() <= 4000000, "the solver region encloses the room");
    check(mesh.parts.size() == 3 && table->rowCount() == 3 && mesh.parts[0].role == 4
          && mesh.parts[1].name == "walls" && mesh.parts[2].role == 1
          && table->item(1, 1)->text() == "12" && table->item(0, 2)->text() == "36"
          && fit->isEnabled() && clear->isEnabled(), "the parts are listed");
    check(says("108") && says("156") && !says(QString::fromUtf8("⚠")),
          "the size is shown and there is no problem");

    // ── 表の編集 ──
    auto *role = qobject_cast<QComboBox *>(table->cellWidget(1, 4));
    check(role && role->currentIndex() == mesh.parts[1].role - 1, "role is shown");
    if (!role) return 1;
    role->setCurrentIndex(2);
    check(mesh.parts[1].role == 3 && !mesh.parts[1].hasAlpha
          && table->item(1, 7)->text() == "0.1", "a role without a row shows 0.1");
    role->setCurrentIndex(1);
    check(mesh.parts[1].role == 2 && table->item(1, 9)->text() == "0.15",
          "the absorption of the role is shown");
    table->item(1, 9)->setText("0.4");
    check(mesh.parts[1].hasAlpha && mesh.parts[1].alpha[2] == 0.4
          && mesh.parts[1].alpha[0] == 0.05 && mesh.parts[1].alpha[5] == 0.3
          && table->item(1, 6)->checkState() == Qt::Checked,
          "editing one band gives the part its own absorption");
    table->item(1, 9)->setText("1.4");
    check(mesh.parts[1].alpha[2] == 0.4 && table->item(1, 9)->text() == "0.4",
          "a value above 1 is refused and the cell goes back");
    table->item(1, 9)->setText("abc");
    check(mesh.parts[1].alpha[2] == 0.4 && table->item(1, 9)->text() == "0.4",
          "text is refused and the cell goes back");
    table->item(2, 6)->setCheckState(Qt::Checked);
    table->item(2, 6)->setCheckState(Qt::Unchecked);
    check(!mesh.parts[2].hasAlpha, "own absorption can be taken off");
    table->item(0, 5)->setCheckState(Qt::Checked);
    table->item(0, 0)->setText("audience");
    check(mesh.parts[0].smooth && mesh.parts[0].name == "audience",
          "the curved mark and the name are written");
    table->item(0, 5)->setCheckState(Qt::Unchecked);
    int chosen = -2;
    QObject::connect(&tab, &GeometryTab::roomPartSelected, [&](int i) { chosen = i; });
    table->selectRow(2);
    check(chosen == 2, "selecting a row tells the 3D view");

    // ── 音源が室の外 (囲む箱の中) ──
    p.feeds()[0].x = 6; p.feeds()[0].y = 5;
    p.touch();
    check(says(QString::fromUtf8("⚠")) && says("(6, 5, 1.5)"),
          "a source in the notch of the L is pointed out");
    p.feeds()[0] = f;
    p.touch();
    check(!says(QString::fromUtf8("⚠")), "and the note goes away");

    // ── 3D 表示 ──
    {
        Viewport3D view(&p);
        view.resize(600, 450);
        view.setDomain(Domain::Acoustic);
        view.setGridVisible(false);
        const QImage a = view.grab().toImage();
        view.setRoomPart(1);
        const QImage b = view.grab().toImage();
        view.setDomain(Domain::EM);
        const QImage e = view.grab().toImage();
        check(a != b && pixels(a, QColor("#7bd389")) >= 80
              && pixels(e, QColor("#7bd389")) == 0,
              "the 3D view draws the room, only in the acoustic domain");
        view.setDomain(Domain::Acoustic);
        view.setRoomPart(-1);
        view.setViewStyle(ViewStyle::Wireframe);
        const QImage lines = view.grab().toImage();
        const QColor back = lines.pixelColor(lines.width() - 3, 3);
        check(pixels(a, back) + 5000 < pixels(lines, back),
              "the faces are filled from the start, and not in wireframe");
    }

    // ── セルの大きさ ──
    cell->setValue(0.25);
    fit->click();
    check(near(p.mesh(0).minSpacing(), 0.25) && p.mesh(0).totalCells() == 34
          && p.mesh(1).totalCells() == 26 && p.mesh(2).totalCells() == 14,
          "the region is refitted with the chosen cell");

    // ── モデルを動かして作り直す ──
    QDoubleSpinBox *offset = nullptr;
    for (auto *s : tab.findChildren<QDoubleSpinBox *>())
        if (!sec->isAncestorOf(s) && !offset && s->minimum() < 0 && s->value() == 0.0
            && s->suffix().isEmpty() && s->decimals() >= 3) offset = s;
    check(offset != nullptr, "offset field found");
    if (offset) {
        offset->setValue(2.0);
        emit offset->editingFinished();
    }
    make->click();
    c = roommesh::Model(mesh).check();
    check(near(c.volume, 108) && near(c.hi[0] - c.lo[0], 8) && c.lo[0] == 2.0,
          "the moved model replaces the room");
    check(mesh.parts.size() == 3 && mesh.parts[0].name == "audience"
          && mesh.parts[1].hasAlpha && mesh.parts[1].alpha[2] == 0.4
          && says(I18n::tr("rms_done_kept").arg(3)),
          "names, roles and absorption are kept");
    check(says("(1, 5, 1.5)"), "the source is now outside the room");
    if (offset) {
        offset->setValue(0.0);
        emit offset->editingFinished();
    }
    make->click();

    // ── 閉じていないモデル ──
    const roommesh::Mesh kept = mesh;
    tab.importModel(hole);
    make->click();
    check(mesh.vertices == kept.vertices && mesh.parts.size() == 3
          && says(I18n::tr("rmesh_open").left(9)),
          "an open model is refused and the room stays");

    // ── 部品の表で外した部品 ──
    tab.importModel(full);
    split->setCurrentIndex(1);
    make->click();
    check(near(roommesh::Model(mesh).check().volume, 107) && mesh.parts.size() == 4,
          "a closed shape inside the room is taken out of it");
    for (auto *b : tab.findChildren<QAbstractButton *>())
        if (b->text() == I18n::tr("geoc_map_byname")) b->click();
    tab.assignParts({ 3 }, 0);
    make->click();
    check(near(roommesh::Model(mesh).check().volume, 108) && mesh.parts.size() == 3
          && says(I18n::tr("rms_done_skip").arg(1)),
          "a part that is not voxelized is left out of the room");

    // ── 「室の一部」とは同時に使えない ──
    {
        const double lo[3] = { 0, 0, 0 }, hi[3] = { 8, 6, 3 };
        p.acoustic().roomMesh = roommesh::Mesh();
        roomfill::apply(p, roomfill::build({ roomfill::Shape::Gable, 0, false, 2.0 },
                                           lo, hi));
        p.touch();
        make->click();
        check(mesh.isEmpty() && p.acoustic().roomFills.size() == 2,
              "with part-of-room boxes the mesh is refused, nothing is deleted");
        roomfill::removeGenerated(p);
        make->click();
        check(!mesh.isEmpty(), "and works once they are gone");
        for (auto *b : tab.findChildren<QPushButton *>())
            if (b->text() == I18n::tr("geoc_rs_apply")) b->click();
        check(p.acoustic().roomFills.isEmpty() && !mesh.isEmpty(),
              "with a mesh room the box shapes are refused");
    }

    // ── 保存・読み込み・やめる ──
    otherTabs(p);
    p.acoustic().roomMesh.parts[1].role = 1;
    const QString file = dir.filePath("hall.ofd");
    QString err;
    check(p.save(file, &err), "saved");
    solverRuns(p, QFileInfo(QString::fromLocal8Bit(argv[1])).absoluteFilePath());
    Project q;
    GeometryTab other(&q);
    check(q.load(file, &err) && q.acoustic().roomMesh.vertices == mesh.vertices,
          "loaded");
    auto *sec2 = other.findChild<RoomMeshSection *>();
    sec2->refresh();
    auto *t2 = sec2->findChild<QTableWidget *>();
    check(t2->rowCount() == 3 && !sec2->isHidden()
          && qobject_cast<QComboBox *>(t2->cellWidget(1, 4))->currentIndex() == 0,
          "the table shows the loaded room");
    inMainWindow(mesh);
    templates();
    clear->click();
    check(mesh.isEmpty() && table->rowCount() == 0 && !clear->isEnabled()
          && !OfdxIO::serialize(p, dir.path()).contains("\"room\""),
          "removing the room leaves no key");
    std::printf("room_mesh: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
