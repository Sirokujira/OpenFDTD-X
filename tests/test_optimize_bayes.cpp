// test_optimize_bayes.cpp — 最適化タブの「ベイズ」手法が実行できる状態になるか
//
// 探索そのもの (core/Optimizer の Method::Bayesian) は selftest の `optimizer` で
// ラテン超方格・同じ回数の空間充填との比較・多峰関数・NaN・再現性を検査する。
// ここはタブ側で「ベイズ」を選んだとき、実行ボタンが「最適化を実行」になって
// 押せること、ハイパーパラメータ (個体数・世代数) が出ること、手法なしの
// 注記が出ないことを見る。
#include "core/Project.h"
#include "tabs/OptimizeTab.h"

#include "I18n.h"

#include <QApplication>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>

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

static QPushButton *modeBtn(OptimizeTab &tab, const char *mode)
{
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->property("mode").toString() == QLatin1String(mode)) return b;
    return nullptr;
}

static QPushButton *textBtn(OptimizeTab &tab, const char *key)
{
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr(key)) return b;
    return nullptr;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Project p;
    OptimizeTab tab(&p);
    tab.show();   // isVisible() でハイパーパラメータの出し分けを見る

    QPushButton *bayes = modeBtn(tab, "bayes");
    QPushButton *adj = modeBtn(tab, "adjoint");
    check(bayes && adj, "optimize: the method buttons exist");
    if (!bayes || !adj) return 1;

    // 随伴はループが無いので「最適化を実行」は出ない (比較のため)
    adj->click();
    check(textBtn(tab, "opz_run_optimize2") == nullptr,
          "optimize: the adjoint method has no optimisation loop");

    bayes->click();
    QPushButton *run = textBtn(tab, "opz_run_optimize2");
    check(bayes->isChecked() && run && run->isEnabled(),
          "optimize: Bayesian makes the run button 'Run optimisation' and enabled");
    // 個体数・世代数の入力が見える (ベイズでは 1 世代の点数と世代数)
    int visibleEdits = 0;
    for (QLineEdit *e : tab.findChildren<QLineEdit *>())
        if (e->isVisible() && (e->text() == QStringLiteral("40") || e->text() == QStringLiteral("100")))
            ++visibleEdits;
    check(visibleEdits >= 2, "optimize: Bayesian shows the population / generation inputs");
    // 手法ヒントがベイズのもの
    bool hint = false;
    for (QLabel *l : tab.findChildren<QLabel *>())
        if (l->text() == I18n::tr("opz_hint_bayes")) hint = true;
    check(hint, "optimize: the Bayesian hint is shown");
    // 未実装の手法として扱われていない
    bool notRun = false;
    for (QLabel *l : tab.findChildren<QLabel *>())
        if (l->text() == I18n::tr("opz_opt_notrun").arg(I18n::tr("opz_bayesian"))) notRun = true;
    check(!notRun, "optimize: Bayesian is not reported as having no loop");

    std::printf("optimize_bayes: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
