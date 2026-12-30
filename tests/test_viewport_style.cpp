// test_viewport_style.cpp — 3D 表示の表示形式 : 選択欄に出ている形式と実際の描画が、
// 起動直後から合うこと。
//
// 塗るかどうかを形式とは別の変数に持っていたため、起動直後は「Solid」と出ているのに
// 塗られず、別の形式を選んで戻すと塗られた。起動直後の画像を、別の形式を経由して
// 選び直した後の画像と比べる。
#include <QApplication>
#include <QComboBox>
#include <QImage>
#include <QSettings>
#include <QTemporaryDir>
#include <cstdio>

#include "CenterPane.h"
#include "I18n.h"
#include "core/Project.h"
#include "widgets/Viewport3D.h"

using namespace ofd;

static int g_checks = 0, g_failures = 0;
static void check(bool ok, const QString &what)
{
    ++g_checks;
    if (ok) return;
    ++g_failures;
    std::fprintf(stderr, "FAIL: %s\n", qPrintable(what));
}

// 地の色のままの画素の数 (面を塗った分だけ減る)
static int blank(const QImage &img)
{
    int n = 0;
    for (int y = 0; y < img.height(); ++y)
        for (int x = 0; x < img.width(); ++x)
            n += img.pixelColor(x, y) == QColor("#1d2430");
    return n;
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    // 選んだ形式は設定に残る。利用者の設定を読み書きしないように隔離する
    QTemporaryDir settings;
    QApplication::setOrganizationName("OpenFDTD");
    QApplication::setApplicationName("test_viewport_style");
    QSettings::setDefaultFormat(QSettings::IniFormat);
    for (auto scope : { QSettings::UserScope, QSettings::SystemScope })
        QSettings::setPath(QSettings::IniFormat, scope, settings.path());

    Project p;
    p.setActiveDomain(Domain::Optical);          // 4 つの形式を全部選べるドメイン
    Geometry box;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { -0.05, 0.05 };
        p.mesh(a).divs = { 10 };
        box.g[2 * a] = -0.03;
        box.g[2 * a + 1] = 0.03;
    }
    p.geometries() = { box };

    // 3D 表示だけ (OpenUWA は選択欄の無いまま使う)
    {
        Viewport3D view(&p);
        view.resize(600, 450);
        const QImage start = view.grab().toImage();
        view.setViewStyle(ViewStyle::Wireframe);
        const QImage wire = view.grab().toImage();
        view.setViewStyle(ViewStyle::Solid);
        const QImage solid = view.grab().toImage();
        check(blank(solid) + 5000 < blank(wire), "Solid fills the shape, Wireframe does not");
        check(start == solid, "a new view is drawn as Solid");
    }

    // 中央ペイン : 初めての起動 (-1) と、前回の形式が残っている起動
    for (int saved = -1; saved <= int(ViewStyle::Rays); ++saved) {
        if (saved >= 0) QSettings().setValue("ui/viewStyle", saved);
        else            QSettings().remove("ui/viewStyle");
        const QString when = QString("saved style %1: ").arg(saved);

        CenterPane pane(&p);
        pane.resize(1000, 700);
        pane.show();
        QApplication::processEvents();
        QComboBox *style = nullptr;
        for (auto *b : pane.findChildren<QComboBox *>())
            if (b->findText(I18n::tr("vp_style_solid")) >= 0) style = b;
        const int shown = saved >= 0 ? saved : int(ViewStyle::Solid);
        check(style && style->currentIndex() == shown, when + "the box shows the style");
        if (!style) continue;

        const auto shot = [&pane] { return pane.viewport()->grab().toImage(); };
        const QImage start = shot();
        style->setCurrentIndex(int(shown == int(ViewStyle::Wireframe)
                                       ? ViewStyle::Solid : ViewStyle::Wireframe));
        const QImage other = shot();
        style->setCurrentIndex(shown);
        check(start != other && start == shot(),
              when + "the first drawing is the style in the box");
    }

    std::printf("viewport_style: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
