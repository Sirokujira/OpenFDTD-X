// test_outdoor_noise.cpp — 屋外騒音タブの伝搬項 (A_atm / A_gr / C_met) の配線
//
// 式そのもの (acoustics/core/EnvironmentalNoise) は selftest の
// `environmental-noise` で ISO 9613-2 の表・手計算と突き合わせる。ここはタブの
// チェックが予測に効き、結果の内訳と予測値が整合するかを見る。
#include "core/Project.h"
#include "tabs/OutdoorNoiseTab.h"

#include "I18n.h"

#include <QApplication>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QRegularExpression>

#include <cmath>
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

struct Pred { bool ok = false; double L = 0, div = 0, bar = 0, atm = 0, gr = 0, met = 0, misc = 0; };

// 「受音点 … 予測 X dB (A_div = …, A_bar = …, A_atm = …, A_gr = …, C_met = …, A_misc = …)」を読む
static Pred readPred(OutdoorNoiseTab &tab)
{
    static const QRegularExpression re(
        QStringLiteral("([-0-9.]+) dB +\\(A_div = ([-0-9.]+) dB, A_bar = ([-0-9.]+) dB, "
                       "A_atm = ([-0-9.]+) dB, A_gr = ([-0-9.]+) dB, C_met = ([-0-9.]+) dB, "
                       "A_misc = ([-0-9.]+) dB\\)"));
    for (QLabel *l : tab.findChildren<QLabel *>()) {
        const QRegularExpressionMatch m = re.match(l->text());
        if (!m.hasMatch()) continue;
        Pred p;
        p.ok = true;
        p.L = m.captured(1).toDouble();
        p.div = m.captured(2).toDouble();
        p.bar = m.captured(3).toDouble();
        p.atm = m.captured(4).toDouble();
        p.gr = m.captured(5).toDouble();
        p.met = m.captured(6).toDouble();
        p.misc = m.captured(7).toDouble();
        return p;
    }
    return Pred();
}

static QCheckBox *box(OutdoorNoiseTab &tab, const char *key)
{
    for (QCheckBox *c : tab.findChildren<QCheckBox *>())
        if (c->text() == I18n::tr(key)) return c;
    return nullptr;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Project p;
    OutdoorNoiseTab tab(&p);
    QCheckBox *atm = box(tab, "onz_a_atm"), *gr = box(tab, "onz_a_gr"),
              *met = box(tab, "onz_c_met"), *bar = box(tab, "onz_a_bar");
    check(atm && gr && met && bar, "outdoor tab: the propagation checks exist");
    if (!(atm && gr && met && bar)) return 1;
    bar->setChecked(false);   // 障壁なし: 各項がそのまま予測から引かれる

    const Pred a = readPred(tab);
    check(a.ok, "outdoor tab: the prediction shows the term breakdown");
    check(atm->isChecked() && a.atm > 0.0 && gr->isChecked() && a.gr > 0.0,
          "outdoor tab: A_atm and A_gr are on by default and non-zero at 25 m");
    check(!met->isChecked() && a.met == 0.0, "outdoor tab: C_met is off by default");

    gr->setChecked(false);
    const Pred b = readPred(tab);
    check(b.ok && b.gr == 0.0 && std::fabs((b.L - a.L) - a.gr) <= 0.11,
          "outdoor tab: switching A_gr off raises the level by A_gr");
    atm->setChecked(false);
    const Pred c = readPred(tab);
    check(c.ok && c.atm == 0.0 && std::fabs((c.L - b.L) - b.atm) <= 0.11,
          "outdoor tab: switching A_atm off raises the level by A_atm");

    // C_met: C_0 を入れて ON にすると予測がその分下がる
    QLineEdit *c0 = tab.findChild<QLineEdit *>(QStringLiteral("onz_c0"));
    check(c0 && !c0->isEnabled(), "outdoor tab: the C_0 input is disabled while C_met is off");
    met->setChecked(true);
    const Pred d = readPred(tab);
    check(c0 && c0->isEnabled() && d.ok && d.met > 0.0
              && std::fabs((c.L - d.L) - d.met) <= 0.11,
          "outdoor tab: C_met lowers the level by C_met");
    if (c0) c0->setText(QStringLiteral("0"));
    const Pred e = readPred(tab);
    check(e.ok && e.met == 0.0 && std::fabs(e.L - c.L) <= 0.051,
          "outdoor tab: C_0 = 0 gives no meteorological correction");

    // A_misc: 植栽 100 m (評価周波数 500 Hz → 0.05 dB/m で 5 dB) + 住宅群 B 30%・50 m (1.5 dB)
    QCheckBox *misc = box(tab, "onz_a_misc");
    QLineEdit *fol = tab.findChild<QLineEdit *>(QStringLiteral("onz_fol"));
    QLineEdit *hb = tab.findChild<QLineEdit *>(QStringLiteral("onz_hous_b"));
    QLineEdit *hd = tab.findChild<QLineEdit *>(QStringLiteral("onz_hous_d"));
    check(misc && fol && hb && hd && !misc->isChecked() && !fol->isEnabled(),
          "outdoor tab: A_misc is off by default and its inputs are disabled");
    if (misc && fol && hb && hd) {
        fol->setText(QStringLiteral("100"));
        hb->setText(QStringLiteral("30"));
        hd->setText(QStringLiteral("50"));
        check(readPred(tab).misc == 0.0, "outdoor tab: A_misc inputs do nothing while off");
        misc->setChecked(true);
        const Pred f = readPred(tab);
        check(fol->isEnabled() && f.ok && std::fabs(f.misc - 6.5) <= 0.051
                  && std::fabs((e.L - f.L) - 6.5) <= 0.11,
              "outdoor tab: A_misc = foliage 5 dB + housing 1.5 dB lowers the level");
    }

    std::printf("outdoor_noise: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
