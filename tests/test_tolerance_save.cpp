// test_tolerance_save.cpp — 公差タブの要因表の編集が Project (.ofdx) に残るか
//
// .ofdx の読み書き・旧ファイル・バイト一致は selftest の `tolerance-sources` で
// 検査する。ここはタブで表を編集すると Project::toleranceSources() に入り、
// ファイルを開き直す (loaded) と表に戻ることを見る。
#include "core/Project.h"
#include "io/OfdIO.h"
#include "tabs/ToleranceTab.h"

#include "I18n.h"

#include <QApplication>
#include <QDir>
#include <QTableWidget>
#include <QTemporaryFile>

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

static QTableWidget *sourceTable(ToleranceTab &tab)
{
    for (QTableWidget *t : tab.findChildren<QTableWidget *>())
        for (int r = 0; r < t->rowCount(); ++r)
            if (t->item(r, 1) && t->item(r, 1)->text() == I18n::tr("tol_i_epsr")) return t;
    return nullptr;
}

static int epsrRow(QTableWidget *t)
{
    for (int r = 0; r < t->rowCount(); ++r)
        if (t->item(r, 1) && t->item(r, 1)->text() == I18n::tr("tol_i_epsr")) return r;
    return -1;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    Project p;   // 既定は電磁ドメイン
    ToleranceTab tab(&p);
    QTableWidget *t = sourceTable(tab);
    check(t != nullptr, "tolerance: the source table has the permittivity row");
    if (!t) return 1;
    const int r = epsrRow(t);
    check(p.toleranceSources().isEmpty(), "tolerance: nothing is stored before editing");

    // 列: 0 チェック / 1 名前 / 2 分布 / 3 中心 / 4 σ
    t->item(r, 4)->setText(QStringLiteral("0.12"));
    t->item(r, 3)->setText(QStringLiteral("0.03"));
    const QVector<ToleranceSource> &s = p.toleranceSources();
    check(s.size() == 1 && s[0].domain == QStringLiteral("em")
              && s[0].key == QStringLiteral("tol_i_epsr")
              && s[0].spread == 0.12 && s[0].center == 0.03 && s[0].enabled,
          "tolerance: an edit is stored as one row keyed by domain and source");
    // 不正な σ は受け付けず、保存値も変わらない
    t->item(r, 4)->setText(QStringLiteral("-1"));
    check(p.toleranceSources().size() == 1 && p.toleranceSources()[0].spread == 0.12,
          "tolerance: an invalid sigma is not stored");
    t->item(r, 0)->setCheckState(Qt::Unchecked);
    check(p.toleranceSources().size() == 1 && !p.toleranceSources()[0].enabled,
          "tolerance: unticking is stored in the same row");

    // .ofdx へ保存 → 別の Project に読み直し → タブが表に戻す
    QTemporaryFile f;
    f.setFileTemplate(QDir::tempPath() + "/ofdx_tol_tab_XXXXXX.ofdx");
    check(f.open() && OfdxIO::save(f.fileName(), p), "tolerance: .ofdx saved");
    Project q;
    ToleranceTab tab2(&q);
    check(OfdxIO::load(f.fileName(), q), "tolerance: .ofdx loaded");
    emit q.loaded();
    QTableWidget *t2 = sourceTable(tab2);
    const int r2 = t2 ? epsrRow(t2) : -1;
    check(t2 && r2 >= 0 && t2->item(r2, 4)->text() == QStringLiteral("0.12")
              && t2->item(r2, 3)->text() == QStringLiteral("0.03")
              && t2->item(r2, 0)->checkState() == Qt::Unchecked,
          "tolerance: reopening the project restores the edited row");

    std::printf("tolerance_save: %d checks, %d failures\n", g_checks, g_fail);
    return g_fail ? 1 : 0;
}
