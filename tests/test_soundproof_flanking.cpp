// test_soundproof_flanking.cpp — 遮音タブ「側路伝搬」の経路別 R の予測 (EN 12354-1 簡易法)
//
// 式そのもの (core/FlankingTransmission の kij / massLawRw / pathRw) は selftest の
// `flanking` で検査する。ここはタブが予測を表示し、ボタンで表の Dd・Ff (床)・
// Df (床) を書き換え、合成 R'w がそれに追随するかを見る。
#include "core/Project.h"
#include "tabs/SoundproofTab.h"

#include "I18n.h"

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QTableWidget>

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

static void testTab()
{
    Project p;
    SoundproofTab tab(&p);
    QPushButton *apply = nullptr;
    for (QPushButton *b : tab.findChildren<QPushButton *>())
        if (b->text() == I18n::tr("sp_kij_apply")) apply = b;
    check(apply != nullptr, "flank: the prediction button exists");
    if (!apply) return;
    QWidget *sec = apply->parentWidget();
    // 予測の節の結果ラベル (既定: 仕切壁 400・床 350 kg/m²、十字、S 10 m²、l_f 4 m)
    QLabel *res = nullptr;
    for (QLabel *l : sec->findChildren<QLabel *>())
        if (l->text().startsWith(QStringLiteral("R_w "))) res = l;
    // 手計算 (PowerShell): R_Dd 55.6、R_Ff 67.1、R_Df 67.2 dB
    const QString expect = I18n::tr("sp_kij_result_fmt")
        .arg(QStringLiteral("55.6"), QStringLiteral("53.4"), QStringLiteral("9.7"),
             QStringLiteral("8.7"), QStringLiteral("55.6"), QStringLiteral("67.1"),
             QStringLiteral("67.2"));
    check(res && res->text() == expect, "flank: default prediction shown");
    check(apply->isEnabled(), "flank: the button is enabled for valid input");

    // 経路の表 (5 行 × 4 列) と合成のバッジ
    QTableWidget *t = nullptr;
    for (QTableWidget *q : tab.findChildren<QTableWidget *>())
        if (q->rowCount() == 5 && q->columnCount() == 4 && q->item(0, 1)
            && q->item(0, 1)->text() == QStringLiteral("Dd")) t = q;
    check(t != nullptr, "flank: the path table exists");
    if (!t) return;
    apply->click();
    check(t->item(0, 3)->text() == QStringLiteral("55.6")
              && t->item(1, 3)->text() == QStringLiteral("67.1")
              && t->item(2, 3)->text() == QStringLiteral("67.2")
              && t->item(3, 3)->text() == QStringLiteral("60")
              && t->item(4, 3)->text() == QStringLiteral("65"),
          "flank: the button fills Dd, Ff and Df and leaves the other rows");
    // 合成 R'w = −10 lg(10^−5.56 + 10^−6.71 + 10^−6.72 + 10^−6 + 10^−6.5) = 53.5 dB
    bool combined = false;
    for (QLabel *l : tab.findChildren<QLabel *>())
        if (l->text() == I18n::tr("sp_flank_total_fmt").arg(QStringLiteral("53.5")))
            combined = true;
    check(combined, "flank: the combined R'w follows the filled rows");

    // 軽い要素 (150 kg/m² 未満) で R_w が空なら理由を出してボタンを止める
    QLineEdit *mFloor = nullptr, *rFloor = nullptr;
    QList<QLineEdit *> edits = sec->findChildren<QLineEdit *>();
    for (QLineEdit *e : edits)
        if (e->text() == QStringLiteral("350")) mFloor = e;
    for (QLineEdit *e : edits)
        if (e->text().isEmpty() && e->placeholderText() == I18n::tr("sp_kij_mass_law")) rFloor = e;
    check(mFloor && rFloor, "flank: floor inputs found");
    if (mFloor && rFloor) {
        mFloor->setText(QStringLiteral("100"));
        check(res && res->text() == I18n::tr("sp_kij_light") && !apply->isEnabled(),
              "flank: a light floor without R_w is refused with the reason");
        rFloor->setText(QStringLiteral("45"));
        check(res && res->text().startsWith(QStringLiteral("R_w ")) && apply->isEnabled(),
              "flank: entering the floor R_w makes it computable again");
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    testTab();
    std::printf("soundproof_flanking: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
