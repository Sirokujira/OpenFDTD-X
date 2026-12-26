// test_tab_report.cpp — 計算書 (widgets/TabReport) が画面と一致すること。
// 3 つのタブを実際に作り、入力を変え、保存ダイアログまで通す。
#include "I18n.h"
#include "core/Project.h"
#include "tabs/EmcTab.h"
#include "tabs/OutdoorNoiseTab.h"
#include "tabs/SoundproofTab.h"
#include "tabs/TabHelpers.h"
#include "widgets/MiniPlot.h"
#include "widgets/SectionBox.h"
#include "widgets/TabReport.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QFile>
#include <QFileDialog>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QTimer>
#include <cstdio>

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (!ok) { ++g_failures; std::printf("FAIL: %s\n", qPrintable(what)); }
}

static QString html(QWidget *root)
{
    tabreport::Meta m;
    m.title = "T";
    return tabreport::buildHtml(root, m);
}

// 表示中の表の全セル・全入力値が計算書にあること
static void checkMatchesScreen(QScrollArea &tab, const QString &name,
                               bool wantFigures = true)
{
    const QString h = html(tab.widget());
    int cells = 0, edits = 0, missing = 0;
    for (auto *t : tab.findChildren<QTableWidget *>()) {
        if (!t->isVisibleTo(&tab)) continue;
        for (int r = 0; r < t->rowCount(); ++r)
            for (int c = 0; c < t->columnCount(); ++c)
                if (t->item(r, c) && !t->item(r, c)->text().trimmed().isEmpty()) {
                    ++cells;
                    if (!h.contains(t->item(r, c)->text().trimmed().toHtmlEscaped()
                                        .replace('\n', "<br>"))) {
                        ++missing;
                        std::printf("  missing cell: %s\n",
                                    qPrintable(t->item(r, c)->text()));
                    }
                }
    }
    for (auto *e : tab.findChildren<QLineEdit *>())
        if (e->isVisibleTo(&tab) && e->isEnabled() && !e->text().isEmpty()) {
            ++edits;
            if (!h.contains(e->text().toHtmlEscaped())) {
                ++missing;
                std::printf("  missing input: %s\n", qPrintable(e->text()));
            }
        }
    for (auto *l : tab.findChildren<QLabel *>())
        if (l->isVisibleTo(&tab) && !l->text().isEmpty()
            && !Qt::mightBeRichText(l->text())
            && !h.contains((l->buddy() ? QString(l->text()).replace("&&", "&") : l->text())
                               .trimmed().toHtmlEscaped()
                               .replace('\n', "<br>"))) {
            // 値の無い行の見出しは書かないので、入力の無い行だけは許す
            auto *b = l->buddy();
            if (b && b->property("ofdxNotImplemented").toBool()) continue;
            ++missing;
            std::printf("  missing label: %s\n", qPrintable(l->text()));
        }
    check(edits > 0 && missing == 0,
          QString("%1: everything on screen is in the sheet (%2 cells, %3 inputs)")
              .arg(name).arg(cells).arg(edits));
    // 図は開けて、白紙でないこと
    int figures = 0;
    bool good = true;
    auto it = QRegularExpression("base64,([^\"]+)\"").globalMatch(h);
    while (it.hasNext()) {
        const QImage im = QImage::fromData(
            QByteArray::fromBase64(it.next().captured(1).toLatin1()));
        ++figures;
        bool varied = false;
        for (int y = 0; y < im.height() && !varied; y += 3)
            for (int x = 0; x < im.width() && !varied; x += 3)
                varied = im.pixel(x, y) != im.pixel(0, 0);
        good = good && varied;
    }
    check((figures > 0) == wantFigures && good, name + ": figures are drawn");
    const QByteArray pdf = tabreport::toPdf(h, "T");
    check(pdf.startsWith("%PDF") && pdf.size() > 5000, name + ": PDF is written");
}

int main(int argc, char **argv)
{
    QApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
    QApplication app(argc, argv);
    I18n::instance().setLanguage("ja");
    Project p;

    // ── 部品ごとの規則 ──
    {
        QWidget w;
        auto *v = new QVBoxLayout(&w);
        auto *s = new SectionBox("節 <A&&B>", &w);
        auto *a = new QLineEdit("1 < 2", s);
        auto *off = new QCheckBox("使えない", s);
        off->setChecked(true);
        tabhelp::markNotImplemented(off, "x");
        auto *path = new QLineEdit(QDir::temp().absoluteFilePath("secret/far1d.log"), s);
        auto *hidden = new QLabel("隠れた行", s);
        hidden->hide();
        s->form()->addRow("入力", a);
        s->form()->addRow("未実装の行", off);
        s->form()->addRow("空欄", new QLineEdit(s));
        s->form()->addRow("ログ", path);
        s->vbox()->addWidget(hidden);
        s->vbox()->addWidget(new QLabel("<b>太字</b>の説明", s));
        v->addWidget(s);
        auto *only = new SectionBox("ボタンだけ", &w);
        only->vbox()->addWidget(new QPushButton("押す", only));
        v->addWidget(only);
        const QString h = html(&w);
        check(h.contains("<h2>節 &lt;A&amp;B&gt;</h2>") && h.contains("1 &lt; 2"),
              "text is escaped");
        check(!h.contains("使えない") && !h.contains("未実装の行"),
              "controls that do nothing are left out");
        check(!h.contains("隠れた行") && !h.contains("ボタンだけ"),
              "hidden rows and button-only sections are left out");
        check(h.contains("<td>空欄</td><td>—</td>"), "an empty input is shown as empty");
        check(h.contains("far1d.log") && !h.contains("secret"),
              "only the file name of a path is written");
        check(h.contains("<p>太字の説明</p>"), "rich text becomes plain text");
    }

    // ── 実際のタブ ──
    EmcTab emc(&p);
    OutdoorNoiseTab noise(&p);
    SoundproofTab sound(&p);
    for (QScrollArea *t : { static_cast<QScrollArea *>(&emc),
                            static_cast<QScrollArea *>(&noise),
                            static_cast<QScrollArea *>(&sound) }) {
        t->resize(1000, 800);
        t->show();
    }
    QApplication::processEvents();
    checkMatchesScreen(emc, "EMC");
    checkMatchesScreen(noise, "outdoor noise");
    checkMatchesScreen(sound, "soundproofing");

    // シナリオを替えると、替えた先だけが載る
    const QString before = html(sound.widget());
    for (auto *b : sound.findChildren<QPushButton *>())
        if (b->isCheckable() && b->text().contains(I18n::tr("sp_sc_reverb"))) b->click();
    QApplication::processEvents();
    const QString after = html(sound.widget());
    check(before != after && before.contains(I18n::tr("sp_build_section"))
              && !after.contains(I18n::tr("sp_build_section")),
          "only the scenario on screen is written");
    checkMatchesScreen(sound, "soundproofing/reverb", false);

    // ── ボタン → 保存ダイアログ → ファイル ──
    QTemporaryDir dir;
    p.general().title = "工場 <A>";
    auto press = [&](QWidget &tab, const char *key, const QString &file) {
        QPushButton *btn = nullptr;
        for (auto *b : tab.findChildren<QPushButton *>())
            if (b->text() == I18n::tr(key)) btn = b;
        if (!btn || !btn->isEnabled()) return QByteArray();
        QString said;
        QTimer t;
        QObject::connect(&t, &QTimer::timeout, [&] {
            QWidget *w = QApplication::activeModalWidget();
            if (auto *m = qobject_cast<QMessageBox *>(w)) {
                said = m->text();
                m->accept();
            }
            else if (auto *d = qobject_cast<QFileDialog *>(w)) {
                if (auto *e = d->findChild<QLineEdit *>("fileNameEdit"))
                    e->setText(dir.filePath(file));
                QMetaObject::invokeMethod(d, "accept");
            }
        });
        t.start(20);
        btn->click();
        if (!said.contains(file)) std::printf("  dialog: %s\n", qPrintable(said));
        QFile f(dir.filePath(file));
        return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
    };
    check(press(emc, "emc_btn_report", "emc.pdf").startsWith("%PDF"),
          "EMC button writes a PDF");
    const QByteArray h = press(noise, "onz_assess_btn", "noise.html");
    check(h.contains("工場 &lt;A&gt;") && h.contains(I18n::tr("trp_note").toUtf8()),
          "noise button writes HTML with the project name and the disclaimer");
    check(press(sound, "sp_exp_report", "sound.pdf").startsWith("%PDF"),
          "soundproofing button writes a PDF");
    if (argc > 1)      // 目視用
        for (const char *n : { "emc.pdf", "noise.html", "sound.pdf" })
            QFile::copy(dir.filePath(n), QString::fromLocal8Bit(argv[1]) + "/" + n);

    std::printf("tab_report: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
