// test_part_assignment.cpp — 形状タブの「材質一括割当」「小部品を自動無視」を
// 実際のタブで動かす (取込 → ツリー → 部品表 → ボクセル化 → 形状ユニット)。
//
// 期待値は形から決まる: 1 mm 格子に面が合う直方体なので、占有セル数は体積
// [mm³] に一致する。判定の境目には「一辺は λ/20 より短いが対角線は長い」
// 立方体を置き、大きさの測り方の取り違えを見つける。
#include <QApplication>
#include <QEventLoop>
#include <QFile>
#include <QInputDialog>
#include <QProcess>
#include <QPushButton>
#include <QComboBox>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTextStream>
#include <QTimer>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <cmath>
#include <cstdio>

#include "I18n.h"
#include "core/Project.h"
#include "tabs/GeometryTab.h"

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const char *what)
{
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::fprintf(stderr, "FAIL: %s\n", what);
}

// 外向きの直方体 [mm] を 1 グループとして書く (座標は m)
static void box(QTextStream &o, int &base, const char *name, double x, double y,
                double z, double dx, double dy, double dz)
{
    o << "g " << name << "\n";
    for (int i = 0; i < 8; ++i)
        o << "v " << (x + (i & 1 ? dx : 0)) * 1e-3 << ' ' << (y + (i & 2 ? dy : 0)) * 1e-3
          << ' ' << (z + (i & 4 ? dz : 0)) * 1e-3 << "\n";
    static const int f[6][4] = { { 0, 2, 3, 1 }, { 4, 5, 7, 6 }, { 0, 1, 5, 4 },
                                 { 2, 6, 7, 3 }, { 0, 4, 6, 2 }, { 1, 3, 7, 5 } };
    for (const auto &q : f)
        o << "f " << base + q[0] << ' ' << base + q[1] << ' ' << base + q[2] << ' '
          << base + q[3] << "\n";
    base += 8;
}

// 形状ユニットの体積 [mm³] を材料番号ごとに
static double volumeOf(const Project &p, int material)
{
    double v = 0.0;
    for (const Geometry &g : p.geometries())
        if (g.materialId == material)
            v += (g.g[1] - g.g[0]) * (g.g[3] - g.g[2]) * (g.g[5] - g.g[4]) * 1e9;
    return v;
}
static bool near(double a, double b) { return std::fabs(a - b) < 1e-6 * (1.0 + std::fabs(b)); }

// 「色から」: STEP の色を変換ツール経由で実際に取り込み、同じ色の部品が
// まとめて変わることを見る。引数: <ofdx_step2mesh> <ofdx_make_cad_samples>
static int colorTest(const QString &tool, const QString &maker)
{
    QTemporaryDir dir;
    check(QProcess::execute(maker, { dir.path() }) == 0, "colour sample written");
    qputenv("OFDX_STEP2MESH", tool.toLocal8Bit());
    Project p;
    GeometryTab tab(&p);
    QAbstractButton *byColor = nullptr, *byName = nullptr;
    for (auto *b : tab.findChildren<QAbstractButton *>()) {
        if (b->text() == I18n::tr("geoc_map_bycolor")) byColor = b;
        if (b->text() == I18n::tr("geoc_map_byname")) byName = b;
    }
    check(byColor && byName && !byColor->isEnabled(), "by colour is off before an import");
    if (!byColor || !byName) return 1;
    auto import = [&](const char *f) {
        bool ok = false;
        QEventLoop loop;
        QObject::connect(&tab, &GeometryTab::cadImportFinished, &loop, [&](bool r) {
            ok = r;
            loop.quit();
        });
        QTimer::singleShot(60000, &loop, &QEventLoop::quit);
        tab.importModel(dir.filePath(f));
        loop.exec();
        return ok;
    };
    check(import("assembly.step") && !byColor->isEnabled(), "no colours: by colour stays off");
    check(import("colors.step") && byColor->isEnabled(), "coloured parts: by colour is on");
    QTableWidget *t = nullptr;
    for (auto *w : tab.findChildren<QTableWidget *>())
        if (w->rowCount() == 5 && w->item(0, 0) && w->item(0, 0)->text() == "All/Whole") t = w;
    check(t != nullptr, "part table is filled");
    if (!t) return 1;
    auto mats = [&] {
        QStringList l;
        for (int r = 0; r < 5; ++r) l << t->item(r, 2)->text();
        return l.join(',');
    };
    // 並び: Whole (茶) / Faces (茶) / Mixed (なし) / Placed (緑) / Plain (なし)
    check(!t->item(0, 0)->icon().isNull() && t->item(2, 0)->icon().isNull()
              && t->item(0, 0)->toolTip() == "#C87828", "swatches only on coloured parts");
    t->item(0, 2)->setText("7");
    check(mats() == "7,2,2,2,2", "by name: only the edited part changes");
    byColor->click();
    check(mats() == "7,2,2,2,2", "switching the method changes nothing");
    t->item(1, 2)->setText("5");
    check(mats() == "5,5,2,2,2", "by colour: the same colour follows");
    t->item(2, 2)->setText("4");
    check(mats() == "5,5,4,2,2", "parts without a colour are not linked");
    t->item(0, 2)->setText("0");
    check(mats() == "0,5,4,2,2", "leaving a part out is not spread");
    t->item(1, 2)->setText("6");
    check(mats() == "0,6,4,2,2", "and it is not undone by its colour");
    tab.assignParts({ 3 }, 3);
    check(byColor->isChecked() && mats() == "0,6,4,3,2", "bulk assignment keeps the method");
    check(import("assembly.step") && byName->isChecked() && !byColor->isEnabled(),
          "importing a model without colours falls back to by name");
    std::printf("part_colors: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    I18n::instance().setLanguage("ja");
    if (argc >= 3)
        return colorTest(QString::fromLocal8Bit(argv[1]), QString::fromLocal8Bit(argv[2]));
    QTemporaryDir dir;
    const QString obj = dir.filePath("parts.obj");
    {
        QFile f(obj);
        check(f.open(QIODevice::WriteOnly), "sample opened");
        QTextStream o(&f);
        int base = 1;
        box(o, base, "Case/Body", 0, 0, 0, 40, 20, 5);     // 4000 mm³
        box(o, base, "Case/Screw", 5, 5, 10, 1, 1, 1);     // 対角線 1.73 mm
        box(o, base, "Case/Cube", 15, 5, 10, 3, 3, 3);     // 一辺 3、対角線 5.196 mm
        box(o, base, "Lid", 0, 0, 20, 10, 10, 2);          // 200 mm³
    }
    Project p;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { 0.0, 0.04 };
        p.mesh(a).divs = { 40 };
    }
    p.general().f1max = 3e9;              // λ/20 = 4.9965 mm
    p.general().hasF2 = false;
    p.general().f2max = 1e12;             // 無効な掃引は波長の判定に使わない
    p.geometries().clear();
    GeometryTab tab(&p);

    auto button = [&](const char *key) {
        for (auto *b : tab.findChildren<QPushButton *>())
            if (b->text() == I18n::tr(QLatin1String(key))) return b;
        return static_cast<QPushButton *>(nullptr);
    };
    QPushButton *assign = button("geoc_asm_assign"), *ignore = button("geoc_asm_autoignore"),
                *vox = button("ge_voxelize_btn");
    check(assign && ignore && vox, "buttons exist");
    if (!assign || !ignore || !vox) return 1;
    check(!assign->isEnabled() && !ignore->isEnabled(), "disabled before an import");
    tab.importModel(obj);
    check(assign->isEnabled() && ignore->isEnabled(), "enabled once parts are imported");

    QTableWidget *table = nullptr;
    for (auto *t : tab.findChildren<QTableWidget *>())
        if (t->rowCount() == 4 && t->item(0, 0) && t->item(0, 0)->text() == "Case/Body") table = t;
    QTreeWidgetItem *folder = nullptr, *screw = nullptr;
    for (auto *t : tab.findChildren<QTreeWidget *>())
        for (QTreeWidgetItemIterator i(t); *i; ++i) {
            if ((*i)->text(0).endsWith("Case")) folder = *i;
            if ((*i)->text(0).endsWith("Screw")) screw = *i;
        }
    check(table && folder && screw, "part table and tree are filled");
    if (!table || !folder || !screw) return 1;
    auto mats = [&] {
        QStringList l;
        for (int r = 0; r < 4; ++r) l << table->item(r, 2)->text();
        return l.join(',');
    };

    // 小部品の無視: ねじだけが外れ、立方体 (対角線は λ/20 より長い) は残る
    check(tab.ignoreSmallParts() == 1 && mats() == "2,0,2,2", "only the screw is left out");
    check(screw->text(1).contains(I18n::tr("geoc_asm_excluded")), "the tree shows it");
    // 既定材料を変えても、除外と割当済みの行は戻らない
    tab.assignParts({ 3 }, 5);
    for (auto *c : tab.findChildren<QComboBox *>())
        if (c->count() == 3 && c->itemText(1) == I18n::tr("geoc_map_m1")) c->setCurrentIndex(1);
    check(mats() == "1,0,1,5", "changing the default keeps assigned and excluded parts");
    vox->click();
    check(near(volumeOf(p, 1), 4000 + 27) && near(volumeOf(p, 5), 200),
          "voxelized volumes per material, screw absent");

    // 一括割当: フォルダーを選ぶと中の 3 部品だけが変わる
    folder->setSelected(true);
    QTimer::singleShot(0, [&] {
        auto *d = qobject_cast<QInputDialog *>(QApplication::activeModalWidget());
        check(d != nullptr, "the material dialog opens");
        if (!d) return;
        check(d->comboBoxItems().size() == p.materials().size() + 2,
              "it offers exclude, 1 and every project material");
        d->setTextValue(d->comboBoxItems().value(1));
        d->accept();
    });
    assign->click();
    check(mats() == "1,1,1,5", "the folder's parts, and only those, are assigned");
    p.geometries().clear();
    vox->click();
    check(near(volumeOf(p, 1), 4000 + 1 + 27), "the screw is back after reassigning");

    // 修復しても部品分けと割当が残る
    if (QPushButton *heal = button("geoc_heal_run")) heal->click();
    else check(false, "repair button exists");
    p.geometries().clear();
    vox->click();
    check(near(volumeOf(p, 1), 4028) && near(volumeOf(p, 5), 200),
          "repair keeps the parts and their materials");

    // すべて外したときは形状を足さない
    tab.assignParts({ 0, 1, 2, 3 }, 0);
    p.geometries().clear();
    vox->click();
    check(p.geometries().isEmpty(), "nothing is added when every part is left out");
    // 全部品が小さいときは外さない (単位の取り違えで空にしない)
    tab.assignParts({ 0, 1, 2, 3 }, 2);
    p.general().f1max = 1e6;
    check(tab.ignoreSmallParts() == 0 && mats() == "2,2,2,2", "all small: nothing is left out");
    // 周波数が無ければ判定しない
    p.general().hasF1 = false;
    check(tab.ignoreSmallParts() == -1, "no frequency: no decision");
    // 音響では音速の波長: 343 / 3430 Hz = 100 mm → λ/20 = 5 mm
    p.general().hasF1 = true;
    p.general().f1max = 3430.0;
    p.setActiveDomain(Domain::Acoustic);
    check(tab.ignoreSmallParts() == 1 && mats() == "2,0,2,2", "acoustic wavelength uses c = 343 m/s");

    std::printf("part_assignment: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
