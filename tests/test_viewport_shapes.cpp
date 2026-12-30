// test_viewport_shapes.cpp — 3D 表示の三角柱 (31〜33)・角錐台 (41〜43)・円錐台 (51〜53)
// が、計算に使われるのと同じ位置・大きさ・向きで描かれること。
//
// 以前は種類と軸に関係なく g[0..1] = x, g[2..3] = y, g[4..7] = z とみなした箱で
// 描いていた。期待値は、別の種類の形状で表した同じ立体の絵から取る :
//   両端の幅が同じ角錐台          = 直方体
//   片方の幅だけ 0 まで細る角錐台 = 別の軸の三角柱
//   両端の幅が同じ円錐台          = 楕円柱 (軸の向きから見ると直方体の π/4 の面積)
#include <QApplication>
#include <QImage>
#include <QRect>
#include <algorithm>
#include <cmath>
#include <cstdio>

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

static Geometry shape(int code, const double (&g)[8])
{
    Geometry s;
    s.shape = code;
    s.name = " ";                                 // 空のままだと番号が書かれる
    std::copy(g, g + 8, s.g);
    return s;
}

struct Camera { double az, el; };                 // el = 0 が真上から

static QImage draw(const QVector<Geometry> &shapes, ViewStyle style, Camera cam)
{
    Project p;
    for (int a = 0; a < 3; ++a) {
        p.mesh(a).nodes = { -1.0, 1.0 };
        p.mesh(a).divs = { 10 };
    }
    p.geometries() = shapes;
    Viewport3D view(&p);
    view.resize(600, 450);
    view.setGridVisible(false);
    view.setViewStyle(style);
    view.setAzimuth(cam.az);
    view.setElevation(cam.el);
    return view.grab().toImage().convertToFormat(QImage::Format_RGB32);
}

static int distance(QRgb a, QRgb b)
{
    return std::max({ std::abs(qRed(a) - qRed(b)), std::abs(qGreen(a) - qGreen(b)),
                      std::abs(qBlue(a) - qBlue(b)) });
}

// 同じ絵か (線を引く順番が違うと、重なった所の丸めだけが変わる)
static bool same(const QImage &a, const QImage &b)
{
    if (a.size() != b.size()) return false;
    for (int y = 0; y < a.height(); ++y)
        for (int x = 0; x < a.width(); ++x)
            if (distance(a.pixel(x, y), b.pixel(x, y)) > 8) return false;
    return true;
}

// 輪郭 : 形状だけに由来する画素の、行ごとの左端と右端 (どの形状も凸)
struct Outline {
    QVector<int> left, right;
    double area = 0;
    QRect extent;                                 // 描かれた範囲
    Outline(const Geometry &g, Camera cam)
    {
        const QImage img = draw({ g }, ViewStyle::Wireframe, cam);
        const QImage empty = draw({}, ViewStyle::Wireframe, cam);
        for (int y = 0; y < img.height(); ++y) {
            int l = img.width(), r = -1;
            for (int x = 0; x < img.width(); ++x) {
                if (distance(img.pixel(x, y), empty.pixel(x, y)) < 60) continue;
                l = std::min(l, x);
                r = x;
            }
            left << l;
            right << r;
            area += std::max(0, r - l + 1);
            if (r >= l) extent |= QRect(QPoint(l, y), QPoint(r, y));
        }
    }
};

// 描かれた範囲が同じか (仰角 89 度の傾きと線の太さで、2 画素ほど違うことがある)
static bool sameExtent(const QRect &a, const QRect &b)
{
    return std::max({ std::abs(a.left() - b.left()), std::abs(a.right() - b.right()),
                      std::abs(a.top() - b.top()), std::abs(a.bottom() - b.bottom()) }) <= 3;
}

// 2 つの輪郭の食い違う面積の割合
static double mismatch(const Outline &a, const Outline &b)
{
    double both = 0;
    for (int y = 0; y < a.left.size(); ++y)
        both += std::max(0, std::min(a.right[y], b.right[y])
                                - std::max(a.left[y], b.left[y]) + 1);
    return (a.area + b.area - 2 * both) / std::max(1.0, std::min(a.area, b.area));
}

int main(int argc, char **argv)
{
    QApplication app(argc, argv);
    const Camera oblique{ -60, 25 }, low{ 35, 60 };
    // x, y, z 軸の向きから (仰角は 89 度までなので、奥行きが 1 画素ほど混じる)
    const Camera along[3] = { { 90, 89 }, { 0, 89 }, { 0, 0 } };
    // 3 軸とも位置と長さが違う範囲 (軸や寸法を取り違えると合わない)
    const double lo[3] = { -0.8, -0.2, 0.1 }, hi[3] = { 0.1, 0.8, 0.8 };
    const Geometry box = shape(1, { lo[0], hi[0], lo[1], hi[1], lo[2], hi[2] });

    for (int own = 0; own < 3; ++own) {
        const int u = (own + 1) % 3, w = (own + 2) % 3;
        const double a0 = lo[own], a1 = hi[own];
        const double cu = (lo[u] + hi[u]) / 2, cw = (lo[w] + hi[w]) / 2;
        const double du = hi[u] - lo[u], dw = hi[w] - lo[w];
        const QString axis = QString("axis %1: ").arg(QLatin1Char("xyz"[own]));

        // 両端の幅が同じ角錐台は直方体。線・塗り・名前の位置まで同じになる
        Geometry boxes[3] = { box, shape(41 + own, { a0, a1, cu, cw, du, dw, du, dw }),
                              shape(41 + own, { a1, a0, cu, cw, du, dw, du, dw }) };
        for (Geometry &g : boxes) g.name = "a";
        for (Camera cam : { oblique, low })
            for (ViewStyle st : { ViewStyle::Wireframe, ViewStyle::Solid }) {
                const QImage want = draw({ boxes[0] }, st, cam);
                check(same(draw({ boxes[1] }, st, cam), want),
                      axis + "a frustum with equal ends is drawn as the box");
                check(same(draw({ boxes[2] }, st, cam), want),
                      axis + "so is one whose axis range is reversed");
            }

        // 両端の幅が同じ円錐台は楕円柱
        const Geometry cyl = shape(51 + own, { a0, a1, cu, cw, du, dw, du, dw });
        const double round = Outline(cyl, along[own]).area / Outline(box, along[own]).area;
        check(std::abs(round - 0.7854) < 0.03, axis + "the section of a cone is an ellipse");

        // 片方の幅だけ g[1] 側で 0 まで細る角錐台は、もう一方の幅の軸を柱軸とする
        // 三角柱。円錐台も、その軸の向きから見た輪郭は同じ三角形になる
        for (int taper : { u, w }) {
            const int k = 3 - own - taper;                        // 三角柱の柱軸
            const double base[3] = { a0, a0, a1 };
            const double span[3] = { lo[taper], hi[taper], (lo[taper] + hi[taper]) / 2 };
            const double *first = (k + 1) % 3 == own ? base : span;
            const double *second = (k + 1) % 3 == own ? span : base;
            const Geometry pri = shape(31 + k, { lo[k], hi[k], first[0], first[1], first[2],
                                                 second[0], second[1], second[2] });
            const double eu = taper == u ? 0 : du, ew = taper == w ? 0 : dw;
            const Geometry fru = shape(41 + own, { a0, a1, cu, cw, du, dw, eu, ew });
            const Geometry con = shape(51 + own, { a0, a1, cu, cw, du, dw, eu, ew });
            for (Camera cam : { oblique, low, along[k] })
                check(mismatch(Outline(fru, cam), Outline(pri, cam)) < 0.03,
                      axis + "a wedge is the same prism about another axis");
            check(mismatch(Outline(con, along[k]), Outline(pri, along[k])) < 0.1,
                  axis + "a cone tapers the same way as the wedge");

            // どれも直方体 box にぴったり収まる
            for (const Geometry &g : { pri, fru, con })
                for (Camera cam : along)
                    check(sameExtent(Outline(g, cam).extent, Outline(box, cam).extent),
                          axis + QString("shape %1 spans its bounding box").arg(g.shape));
        }
    }

    // 塗り : 真上から見ると、どの形状も輪郭の中が直方体の上面と同じ色で埋まる。
    // 上へ細る錐台は、斜めから見ても側面が全部上を向くので同じ
    const Camera top = along[2];
    const QImage boxTop = draw({ box }, ViewStyle::Solid, top);
    const Outline boxAt(box, top);
    const int mid = boxTop.height() / 2;
    const QRgb fill = boxTop.pixel((boxAt.left[mid] + boxAt.right[mid]) / 2, mid);
    const auto painted = [&](const Geometry &g, Camera cam) {     // 塗られた画素の数
        const QImage img = draw({ g }, ViewStyle::Solid, cam);
        double n = 0;
        for (int y = 0; y < img.height(); ++y)
            for (int x = 0; x < img.width(); ++x) n += img.pixel(x, y) == fill;
        return n;
    };
    const auto filled = [&](const Geometry &g, Camera cam) {
        return painted(g, cam) / Outline(g, cam).area;
    };
    check(filled(box, top) > 0.9, "the box is filled when seen from above");
    for (int own = 0; own < 3; ++own) {
        const Geometry solids[3] = {
            shape(31 + own, { -0.6, 0.5, -0.7, 0.6, 0.1, -0.5, -0.4, 0.7 }),
            shape(41 + own, { -0.6, 0.5, 0.1, -0.1, 1.4, 1.2, 0.5, 0.4 }),
            shape(51 + own, { -0.6, 0.5, 0.1, -0.1, 1.4, 1.2, 0.5, 0.4 }) };
        for (Geometry g : solids) {
            const QString what = QString("shape %1: ").arg(g.shape);
            check(filled(g, top) > 0.85, what + "is filled when seen from above");
            if (own == 2 && g.shape > 40)
                check(filled(g, low) > 0.85, what + "narrowing upwards, is filled from the side");

            // 同じ立体なら、頂点の回る向きや軸の範囲の向きが違っても同じ絵
            const QImage want = draw({ g }, ViewStyle::Solid, low);
            std::swap(g.g[0], g.g[1]);
            if (g.shape < 40) {
                check(same(draw({ g }, ViewStyle::Solid, low), want), what + "reversed axis range");
                std::swap(g.g[3], g.g[4]);
                std::swap(g.g[6], g.g[7]);
            } else {
                std::swap(g.g[4], g.g[6]);
                std::swap(g.g[5], g.g[7]);
            }
            check(same(draw({ g }, ViewStyle::Solid, low), want), what + "the same solid, reversed");
        }
    }

    // 縦の面は塗らない : 側面が縦で上面が水平な形では、塗られるのは上面だけなので、
    // 仰角 60 度の面積は真上から見たときの cos 60° = 1/2 (線に隠れる分だけ、それより
    // 少し小さい)。縦の面の判定が丸めに左右されると、積和演算 (FMA) を使うビルドでだけ、
    // 軸の範囲の向きによって手前か奥の側面まで塗られる。奥の側面は上面の裏に隠れるので、
    // 両方の向きで見る
    for (const Geometry &g : { shape(33, { -0.6, 0.5, -0.7, 0.6, 0.1, -0.5, -0.4, 0.7 }),
                               shape(33, { 0.5, -0.6, -0.7, 0.6, 0.1, -0.5, -0.4, 0.7 }),
                               shape(41, { -0.6, 0.5, 0.1, -0.1, 1.4, 0.7, 0.5, 0.7 }),
                               shape(41, { 0.5, -0.6, 0.1, -0.1, 0.5, 0.7, 1.4, 0.7 }),
                               shape(42, { -0.6, 0.5, 0.1, -0.1, 0.7, 1.4, 0.7, 0.5 }),
                               shape(42, { 0.5, -0.6, 0.1, -0.1, 0.7, 0.5, 0.7, 1.4 }) })
        check(painted(g, low) < 0.55 * painted(g, top),
              QString("shape %1: vertical faces are left unpainted").arg(g.shape));

    std::printf("viewport_shapes: %d checks, %d failures\n", g_checks, g_failures);
    return g_failures ? 1 : 0;
}
