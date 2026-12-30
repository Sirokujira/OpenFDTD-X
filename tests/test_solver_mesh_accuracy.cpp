// test_solver_mesh_accuracy.cpp — ソルバー設定タブの「この精度でメッシュを細かくする」
//
// 区間を細かくする式 (core/MeshRefine の refineToMaxSpacing) は selftest の
// `mesh-refine` で検査する。ここはタブがプロジェクトの最高周波数と材料の
// 屈折率から λ/N を出し、確認のうえでメッシュを書き換えるかを見る。
#include "core/Project.h"
#include "tabs/SolverRegionTab.h"

#include "I18n.h"

#include <QApplication>
#include <QLabel>
#include <QLocale>
#include <QMessageBox>
#include <QPushButton>
#include <QSlider>
#include <QTimer>

#include <cstdio>

using namespace ofd;

static int g_checks = 0, g_fail = 0;
static void check(bool ok, const char *what)
{
    ++g_checks;
    if (!ok) {
        ++g_fail;
        std::printf("FAIL: %s\n", what);
    }
}

// ボタンを押し、出てきた確認ダイアログを accept (true) / reject (false) する。
// 出てきたダイアログの本文を返す (出なければ空)
static QString press(QPushButton *btn, bool accept)
{
    QString said;
    QTimer t;
    QObject::connect(&t, &QTimer::timeout, [&] {
        if (auto *m = qobject_cast<QMessageBox *>(QApplication::activeModalWidget())) {
            said = m->text();
            if (accept) {
                if (QAbstractButton *ok = m->button(QMessageBox::Ok)) ok->click();
                else m->accept();
            } else {
                m->reject();
            }
        }
    });
    t.start(20);
    btn->click();
    t.stop();
    return said;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Project p;
    // 0 … 0.1 m を 4 分割 (セル幅 25 mm) の立方体。最高周波数 3 GHz、εr = 4 の材料
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { 0.0, 0.1 };
        p.mesh(a).divs = { 4 };
    }
    p.general().f1min = 1e9;
    p.general().f1max = 3e9;
    p.general().f2min = p.general().f2max = 2e9;
    Material m;
    m.epsr = 4.0;
    p.materials().push_back(m);

    SolverRegionTab tab(&p);
    QPushButton *btn = nullptr;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("sreg_mesh_apply")) btn = b;
    check(btn != nullptr, "mesh accuracy: the button exists");
    if (!btn) return 1;
    QSlider *acc = tab.findChild<QSlider *>();
    check(acc && acc->value() == 2, "mesh accuracy: the slider defaults to 2 (lambda/10)");

    // λ = c / (3 GHz · √4) = 49.97 mm → λ/10 = 5.0 mm → 0.1 m は 21 分割
    // (0.1 / 0.004997 = 20.01 なので切り上げて 21)
    const QString said = press(btn, false);
    check(said.contains(QStringLiteral("64")) && said.contains(QLocale().toString(9261)),
          "mesh accuracy: the confirmation shows 64 -> 9,261 cells");
    check(p.mesh(0).divs == QVector<int>({ 4 }), "mesh accuracy: Cancel leaves the mesh alone");

    press(btn, true);
    check(p.mesh(0).divs == QVector<int>({ 21 }) && p.mesh(1).divs == QVector<int>({ 21 })
              && p.mesh(2).divs == QVector<int>({ 21 })
              && p.mesh(0).nodes == QVector<double>({ 0.0, 0.1 }),
          "mesh accuracy: OK refines every axis to 21 cells and keeps the nodes");

    // もう一度押しても変わらない (確認も出さず、その旨を表示)
    const QString again = press(btn, true);
    bool fineShown = false;
    for (QLabel *l : tab.findChildren<QLabel *>())
        if (l->text().startsWith(I18n::tr("sreg_mesh_apply_fine").section(QLatin1Char('%'), 0, 0)))
            fineShown = true;
    check(again.isEmpty() && fineShown && p.mesh(0).divs == QVector<int>({ 21 }),
          "mesh accuracy: a fine-enough mesh is left as is and says so");

    // 精度を下げても粗くはしない
    if (acc) acc->setValue(1);
    press(btn, true);
    check(p.mesh(0).divs == QVector<int>({ 21 }), "mesh accuracy: a lower accuracy never coarsens");

    // メッシュが無ければ理由を出す
    Project empty;
    for (int a = 0; a < 3; ++a) empty.mesh(a) = MeshAxis();
    SolverRegionTab tab2(&empty);
    for (QPushButton *b : tab2.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("sreg_mesh_apply")) btn = b;
    const QString none = press(btn, true);
    check(none == I18n::tr("sreg_mesh_apply_nomesh"),
          "mesh accuracy: without a mesh the reason is shown");

    std::printf("solver_mesh_accuracy: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
