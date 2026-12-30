// test_impact_sound.cpp — 遮音タブ「床衝撃音」の素床 Ln,w の予測 (EN 12354-2 附属書 B)
//
// 式そのもの (core/ImpactSound) は selftest の `impact` で検査する。ここはタブが
// その値を表示するかを見る: 素床の欄が空なら RC スラブを予測し、木造は予測せず、
// 素床を入れればそちらが勝つ。
#include "core/Project.h"
#include "tabs/SoundproofTab.h"

#include "I18n.h"

#include <QApplication>
#include <QComboBox>
#include <QLabel>
#include <QLineEdit>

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
    // タブ: 素床の値が空なら RC 150 mm の予測からカーペット (ΔLw 25) を引いた値、
    // 木造は予測しない、素床を入れればそちらが勝つ
    Project p;
    SoundproofTab tab(&p);
    QLabel *badge = nullptr;
    for (QLabel *l : tab.findChildren<QLabel *>())
        // 計算の説明も "Ln,w = " で始まるので、短いバッジだけを拾う
        if (l->text().startsWith(QStringLiteral("Ln,w = ")) && l->text().size() < 24) badge = l;
    check(badge && badge->text() == I18n::tr("sp_floor_lnw_fmt").arg(QStringLiteral("50.2")),
          "impact: the tab predicts the RC 150 mm slab when the bare value is empty");
    QComboBox *base = nullptr;
    for (QComboBox *c : tab.findChildren<QComboBox *>())
        if (c->count() == 3 && c->itemText(2) == I18n::tr("sp_base_wood")) base = c;
    QLineEdit *bare = nullptr;   // 床ページの素床の欄は床下地のコンボと同じ節にある
    for (QLineEdit *e : tab.findChildren<QLineEdit *>())
        if (!bare && base && base->parentWidget()->isAncestorOf(e)) bare = e;
    check(base != nullptr, "impact: structural floor combo found");
    if (base && badge) {
        base->setCurrentIndex(1);
        check(badge->text() == I18n::tr("sp_floor_lnw_fmt").arg(QStringLiteral("45.8")),
              "impact: RC 200 mm follows the structural floor");
        base->setCurrentIndex(2);
        check(badge->text() == I18n::tr("sp_floor_lnw_none"),
              "impact: no prediction for a timber floor");
    }
    check(bare != nullptr, "impact: bare-floor field found");
    if (bare && badge) {
        bare->setText(QStringLiteral("78"));
        check(badge->text() == I18n::tr("sp_floor_lnw_fmt").arg(QStringLiteral("53.0")),
              "impact: an entered bare-floor value wins over the prediction");
    }
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    testTab();
    std::printf("impact_sound: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
