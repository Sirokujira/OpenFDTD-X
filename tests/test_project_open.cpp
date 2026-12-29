// test_project_open.cpp — プロジェクトを開くのが遅くならないことの回帰テスト。
//
// 開く時間のほとんどは、アプリ全体のスタイルシートの当て直しで決まる。本体の窓には
// 1 万を超えるウィジェットがあり、当て直しはその全部に及ぶ。時間は環境で変わるので
// 測らず、時間を決めている回数を数える :
//   - 当て直しの回数            … 本体の窓に届く QEvent::StyleChange の数
//   - 1 つのウィジェットが塗り直される回数 … 全部に届いた数 / ウィジェットの数
//   - 読み込みの通知の回数と順番 (loaded / domainChanged / changed)
// 当て直さない場合でも、ドメイン別のアクセント色が正しく出ていること、名前を並べる
// コンボの幅が開いたプロジェクトに合うことも見る。
#include <QApplication>
#include <QComboBox>
#include <QDir>
#include <QEvent>
#include <QFontMetrics>
#include <QImage>
#include <QSettings>
#include <QStyleFactory>
#include <QStyleHints>
#include <QTableWidget>
#include <QTemporaryDir>
#include <QToolButton>

#include <cstdio>

#include "MainWindow.h"
#include "Theme.h"
#include "core/Domain.h"
#include "core/Project.h"
#include "core/ProjectTemplates.h"
#include "tabs/AcousticSourceTab.h"
#include "tabs/AnalysisGroupsTab.h"
#include "tabs/UltrasoundTab.h"

using namespace ofd;

namespace {

int g_checks = 0;
int g_failures = 0;

void check(bool cond, const char *step, const char *what)
{
    ++g_checks;
    if (!cond) {
        ++g_failures;
        std::fprintf(stderr, "FAIL: %s: %s\n", step, what);
    }
}

// 届いた StyleChange を、全ウィジェット分・本体の窓の分・窓の中のボタン 1 つの分に
// 分けて数える
class CountingApp : public QApplication
{
public:
    using QApplication::QApplication;
    bool notify(QObject *o, QEvent *e) override
    {
        if (e->type() == QEvent::StyleChange) {
            ++all;
            if (qobject_cast<MainWindow *>(o)) ++onWindow;
            if (o == button) ++onButton;
        }
        return QApplication::notify(o, e);
    }
    void reset() { all = onWindow = onButton = 0; }
    double perWidget() const
    {
        return double(all) / double(qMax(1, int(allWidgets().size())));
    }

    const QObject *button = nullptr;
    long all = 0;
    int onWindow = 0;
    int onButton = 0;
};

// 配色の当て直し 1 回は「外す → 当てる」の 2 段なので、窓には 2 つ届く
constexpr int kOneApply = 2;
// そのとき 1 つのウィジェットに届く数。自前のスタイルを持つものは少し多い。
// 差し替え (QApplication::setStyleSheet だけ) だと、階層の深さの分だけ重なって
// 10 を超える
constexpr double kOneApplyPerWidget = 4.0;

// 塗り直しの回数の判定。外れたときは数も出す (OS と Qt の版で事情が違うため)
void checkApplies(const CountingApp &app, bool cond, const char *step, const char *what)
{
    check(cond, step, what);
    if (!cond)
        std::fprintf(stderr, "      StyleChange: window %d, button %d, %.2f per widget\n",
                     app.onWindow, app.onButton, app.perWidget());
}

void settle()
{
    for (int i = 0; i < 3; ++i) {
        QApplication::processEvents();
        QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
    }
}

// いまの配色がそのドメインのものか。値だけでなく、画面に見えているボタン
// (実行) が実際にアクセント色で塗られることまで見る
void checkAccent(MainWindow &w, Domain d, UiTheme theme, const char *step)
{
    const QColor accent(accentColor(d));
    check(qApp->palette().color(QPalette::Highlight) == accent, step,
          "the palette has the accent colour of the domain");
    check(qApp->styleSheet() == Theme::qss(UiStyle::Classic, theme,
                                           Density::Normal, d), step,
          "the style sheet is the one of the domain");
    auto *run = w.findChild<QToolButton *>(QStringLiteral("primaryAction"));
    check(run && run->isVisible(), step, "the run button is there");
    if (!run) return;
    const QImage im = run->grab().toImage();
    int hit = 0;
    for (int y = 0; y < im.height(); ++y)
        for (int x = 0; x < im.width(); ++x)
            if (im.pixelColor(x, y).rgb() == accent.rgb()) ++hit;
    check(hit > im.width() * im.height() / 4, step,
          "the run button is painted in the accent colour");
}

// ひな形から入力ファイルを作る。longName があれば、材料と受音点の名前をそれにする
QString writeTemplate(const QDir &dir, const char *domain, const char *id,
                      const QString &longName = QString())
{
    Project p;
    bool ok = templates::apply(p, QString::fromLatin1(domain),
                               QString::fromLatin1(id), QString());
    QString file = QString::fromLatin1(id);
    if (!longName.isEmpty()) {
        file += QStringLiteral("_long");
        ok = ok && !p.materials().isEmpty() && !p.acoustic().receivers.isEmpty();
        if (ok) {
            p.materials()[0].name = longName;
            p.acoustic().receivers[0].name = longName;
        }
    }
    file = dir.filePath(file + QStringLiteral(".ofd"));
    ok = ok && p.save(file);
    check(ok, id, "the input file is written");
    return file;
}

// name を含む項目を持つコンボ (無ければ nullptr)
QComboBox *comboWith(const QWidget *in, const QString &name)
{
    const QList<QComboBox *> all = in ? in->findChildren<QComboBox *>()
                                      : QList<QComboBox *>();
    for (QComboBox *c : all)
        if (c->findText(name, Qt::MatchContains) >= 0) return c;
    return nullptr;
}

} // namespace

int main(int argc, char **argv)
{
    QTemporaryDir tmp;
    // 利用者の設定 (テーマなど) を読まない・書き換えない
    QSettings::setDefaultFormat(QSettings::IniFormat);
    QSettings::setPath(QSettings::IniFormat, QSettings::UserScope, tmp.path());
    QSettings::setPath(QSettings::IniFormat, QSettings::SystemScope, tmp.path());

    QApplication::setStyle(QStyleFactory::create(QStringLiteral("Fusion")));
    CountingApp app(argc, argv);
    QCoreApplication::setOrganizationName(QStringLiteral("OpenFDTD"));
    QCoreApplication::setApplicationName(QStringLiteral("test_project_open"));

    const QDir dir(tmp.path());
    const QString em = writeTemplate(dir, "em", "em_antenna");
    const QString hall = writeTemplate(dir, "acoustic", "ac_hall");
    const QString longName = QString(60, QLatin1Char('W'));
    const QString hallLong = writeTemplate(dir, "acoustic", "ac_hall", longName);

    // ── 起動 (main.cpp と同じ順) ────────────────────────────────────────────
    Theme::apply(UiStyle::Classic, UiTheme::Light, Density::Normal, Domain::EM);
    MainWindow::setAutomation(true);
    app.reset();
    MainWindow w;
    w.setAttribute(Qt::WA_DontShowOnScreen);
    w.show();
    settle();
    check(app.allWidgets().size() > 5000, "start", "the window has its tabs");
    checkApplies(app, app.onWindow == 0, "start",
                 "the style sheet set before the window is not applied again");
    checkAccent(w, Domain::EM, UiTheme::Light, "start");
    app.button = w.findChild<QToolButton *>(QStringLiteral("primaryAction"));

    auto *project = w.findChild<Project *>();
    check(project != nullptr, "start", "the window owns the project");
    if (!project) return 1;

    QByteArray order;            // L = loaded, D = domainChanged, C = changed
    QString pathAtDomain;        // domainChanged の時点のパス (読み終わるまでは空)
    double volumeAtDomain = 0;   // 同じ時点の室容積 (.ofdx にだけある値)
    QObject::connect(project, &Project::loaded, &w, [&] { order += 'L'; });
    QObject::connect(project, &Project::changed, &w, [&] { order += 'C'; });
    QObject::connect(project, &Project::domainChanged, &w, [&] {
        order += 'D';
        pathAtDomain = project->filePath();
        volumeAtDomain = project->acoustic().volume;
    });

    const auto open = [&](const QString &file) {
        app.reset();
        order.clear();
        pathAtDomain.clear();
        w.openProject(file);
        settle();
    };

    // ── 同じドメインのファイル : 配色は変わらないので当て直さない ──────────
    open(em);
    check(project->filePath() == em, "open em", "the file is open");
    checkApplies(app, app.onWindow == 0 && app.perWidget() < 1.0, "open em",
                 "the same style sheet is not applied again");
    check(order == "LDC", "open em", "each notification is sent once, in order");
    checkAccent(w, Domain::EM, UiTheme::Light, "open em");

    // ── ドメインが変わるファイル : 当て直しは 1 回、通知も 1 回ずつ ─────────
    open(hall);
    check(project->activeDomain() == Domain::Acoustic, "open hall",
          "the domain follows the file");
    checkApplies(app, app.onWindow == kOneApply, "open hall",
                 "the style sheet is applied once");
    checkApplies(app, app.perWidget() < kOneApplyPerWidget, "open hall",
                 "no widget is restyled once per level above it");
    check(order == "LDC", "open hall", "each notification is sent once, in order");
    check(pathAtDomain == hall && volumeAtDomain == 7200.0, "open hall",
          "the domain is announced after the whole file is read");
    checkAccent(w, Domain::Acoustic, UiTheme::Light, "open hall");

    // ── 開き直し : 当て直しは無く、ウィジェットも増えない ───────────────────
    open(hall);
    const int widgets = int(app.allWidgets().size());
    checkApplies(app, app.onWindow == 0 && app.perWidget() < 1.0, "reopen",
                 "the same style sheet is not applied again");
    open(hall);
    check(int(app.allWidgets().size()) == widgets, "reopen",
          "no widget is left behind by each open");
    checkAccent(w, Domain::Acoustic, UiTheme::Light, "reopen");

    // 解析グループの「削除」は各行に 1 つ (列が足りないと行に入らず、開くたびに
    // 表の隅へ溜まっていく)
    const auto *groupTab = w.findChild<AnalysisGroupsTab *>();
    const auto *groups = groupTab ? groupTab->findChild<QTableWidget *>() : nullptr;
    const int groupRows = int(project->analysisGroups().size());
    int buttons = 0;
    for (int r = 0; groups && r < groupRows; ++r)
        if (groups->cellWidget(r, groups->columnCount() - 1)) ++buttons;
    check(groupRows > 0 && buttons == groupRows, "reopen",
          "every analysis group has its delete button in its row");

    // ── 名前だけが長いファイル (同じドメイン) ───────────────────────────────
    // Qt のコンボは最初に表示したときの幅 (推奨幅と最小幅) を覚える。当て直しで
    // 忘れさせなくても、項目がプロジェクトの名前のものは、名前が収まる幅になること
    QComboBox *mats = comboWith(w.findChild<UltrasoundTab *>(),
                                project->materials().value(0).name);
    QComboBox *recv = comboWith(w.findChild<AcousticSourceTab *>(),
                                project->acoustic().receivers.value(0).name);
    check(mats && recv, "long names", "the lists of the project's names are there");
    int before = 0;              // 呼ぶとその値を覚えるので、開く前に両方呼ぶ
    for (const QComboBox *c : { mats, recv })
        if (c) before = qMax(before, qMax(c->sizeHint().width(),
                                          c->minimumSizeHint().width()));
    open(hallLong);
    checkApplies(app, app.onWindow == 0, "long names",
                 "the same style sheet is not applied again");
    const auto fits = [&](const QComboBox *c) {
        const int need = c ? QFontMetrics(c->font()).horizontalAdvance(longName) : 0;
        return c && need > before && c->findText(longName, Qt::MatchContains) >= 0
            && c->sizeHint().width() >= need && c->minimumSizeHint().width() >= need;
    };
    check(fits(mats), "long names", "the list of materials is as wide as the names");
    check(fits(recv), "long names", "the list of receivers is as wide as the names");

    // ── ドメイン・テーマの切り替え : 今までどおり配色が変わる ───────────────
    app.reset();
    w.setDomain(Domain::Optical);
    settle();
    checkApplies(app, app.onWindow == kOneApply && app.perWidget() < kOneApplyPerWidget,
                 "switch domain", "the style sheet is applied once");
    checkAccent(w, Domain::Optical, UiTheme::Light, "switch domain");

    app.reset();
    w.setThemeOverride(UiStyle::Classic, UiTheme::Dark, Density::Normal);
    settle();
    // 明暗が変わると、Windows と macOS では Qt が窓だけをもう 1 回塗り直す (OS の
    // カラースキームの変更)。スタイルシートの分は、窓の中のボタンで数える
    checkApplies(app, app.onButton == kOneApply && app.perWidget() < kOneApplyPerWidget,
                 "switch theme", "the style sheet is applied once");
    checkAccent(w, Domain::Optical, UiTheme::Dark, "switch theme");
#if defined(Q_OS_WIN) && QT_VERSION >= QT_VERSION_CHECK(6, 8, 0)
    check(QGuiApplication::styleHints()->colorScheme() == Qt::ColorScheme::Dark,
          "switch theme", "the colour scheme of the system follows the theme");
#endif

    std::printf("%d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
