// KicadPcb.cpp — KiCad 基板 (.kicad_pcb、S 式) の読み手
//
// 読むもの: 層と層構成 (setup/stackup)、配線 (segment / arc)、ビア、パッド、
// 塗り (zone の filled_polygon)、導体層の図形、Edge.Cuts の外形。
// 読まないものは warnings に数を出す。KiCad の y は下向きなので反転する。
#include "PcbBoard.h"
#include "StrokePath.h"

#include <QFile>
#include <QHash>
#include <QSet>

#include <algorithm>
#include <cmath>
#include <cstring>
#include <vector>

using namespace ofd;

namespace {

constexpr double kPi = 3.14159265358979323846;

struct Node {
    QString atom;                 // 葉
    std::vector<Node> kids;       // 括弧 (先頭が名前)
    bool list = false;

    QString name() const
    {
        return list && !kids.empty() ? kids[0].atom : QString();
    }
    const Node *child(const char *n) const
    {
        for (const Node &k : kids)
            if (k.list && k.name() == QLatin1String(n)) return &k;
        return nullptr;
    }
    QString str(int i) const
    {
        return i < int(kids.size()) && !kids[i].list ? kids[i].atom : QString();
    }
    double num(int i, double dflt = 0) const
    {
        bool ok = false;
        const double v = str(i).toDouble(&ok);
        return ok ? v : dflt;
    }
    // mm の座標 → m (y 上向き)
    QPointF pt() const { return QPointF(num(1) * 1e-3, -num(2) * 1e-3); }
};

bool parseTree(const QByteArray &t, Node &root, QString *err)
{
    std::vector<Node> stack;
    int i = 0;
    const int n = t.size();
    while (i < n) {
        const char c = t[i];
        if (c == '(') {
            stack.emplace_back();
            stack.back().list = true;
            ++i;
        } else if (c == ')') {
            if (stack.empty()) break;
            Node done = std::move(stack.back());
            stack.pop_back();
            ++i;
            if (stack.empty()) { root = std::move(done); return true; }
            stack.back().kids.push_back(std::move(done));
        } else if (c == ' ' || c == '\n' || c == '\r' || c == '\t') {
            ++i;
        } else {
            QByteArray a;
            if (c == '"') {
                for (++i; i < n && t[i] != '"'; ++i) {
                    if (t[i] == '\\' && i + 1 < n) ++i;
                    a += t[i];
                }
                ++i;
            } else {
                while (i < n && !std::strchr("() \n\r\t", t[i])) a += t[i++];
            }
            if (stack.empty()) break;
            Node leaf;
            leaf.atom = QString::fromUtf8(a);
            stack.back().kids.push_back(std::move(leaf));
        }
    }
    if (err) *err = QStringLiteral("unbalanced parentheses at byte %1").arg(i);
    return false;
}

// 3 点を通る弧を折れ線に (弦の誤差 ≤ 0.5 µm)
// coarse は中心線用 (10° 刻み)
QVector<QPointF> arcPoints(const QPointF &a, const QPointF &m, const QPointF &b,
                           bool coarse = false)
{
    const double ax = a.x() - m.x(), ay = a.y() - m.y();
    const double bx = b.x() - m.x(), by = b.y() - m.y();
    const double d = 2 * (ax * by - ay * bx);
    if (std::fabs(d) < 1e-18) return { a, b };       // ほぼ直線
    const double a2 = ax * ax + ay * ay, b2 = bx * bx + by * by;
    const QPointF c(m.x() + (by * a2 - ay * b2) / d, m.y() + (ax * b2 - bx * a2) / d);
    const double r = std::hypot(a.x() - c.x(), a.y() - c.y());
    const double t0 = std::atan2(a.y() - c.y(), a.x() - c.x());
    double t1 = std::atan2(b.y() - c.y(), b.x() - c.x());
    // m を通る向き: a, m, b が反時計回り (d の符号) なら角度は増える
    const bool ccw = d < 0;
    if (ccw) while (t1 <= t0) t1 += 2 * kPi;
    else     while (t1 >= t0) t1 -= 2 * kPi;
    const double stepMax = coarse ? kPi / 18
        : 2 * std::acos(qMax(0.0, 1 - 5e-7 / qMax(r, 1e-6)));
    const int n = qBound(2, int(std::ceil(std::fabs(t1 - t0) / stepMax)), 720);
    QVector<QPointF> out{ a };
    for (int i = 1; i < n; ++i) {
        const double t = t0 + (t1 - t0) * i / n;
        out << c + QPointF(r * std::cos(t), r * std::sin(t));
    }
    return out << b;
}

QVector<QPointF> circlePoints(const QPointF &c, double r)
{
    const double stepMax = 2 * std::acos(qMax(0.0, 1 - 5e-7 / qMax(r, 1e-6)));
    const int n = qBound(16, int(std::ceil(2 * kPi / stepMax / 4)) * 4, 720);
    QVector<QPointF> out;
    for (int i = 0; i < n; ++i)
        out << c + QPointF(r * std::cos(2 * kPi * i / n), r * std::sin(2 * kPi * i / n));
    return out;
}

GdsPolygon poly(const QVector<QPointF> &pts)
{
    GdsPolygon p;
    for (const QPointF &q : pts) { p.x_m << q.x(); p.y_m << q.y(); }
    return p;
}

QVector<QPointF> ptsOf(const Node *n)
{
    QVector<QPointF> out;
    if (!n) return out;
    for (const Node &k : n->kids) {
        if (k.name() == QLatin1String("xy")) out << k.pt();
        else if (k.name() == QLatin1String("arc") && k.child("start")
                 && k.child("mid") && k.child("end"))
            out += arcPoints(k.child("start")->pt(), k.child("mid")->pt(),
                             k.child("end")->pt());
    }
    return out;
}

// 置き場所 (部品の位置と角度)。角度は反時計回り
struct Place {
    QPointF at;
    double  co = 1, si = 0;
    static Place from(const Node *at)
    {
        Place p;
        if (!at) return p;
        p.at = at->pt();
        p.setAngle(at->num(3));
        return p;
    }
    void setAngle(double deg)
    {
        const double k = deg / 90.0;
        if (std::fabs(k - std::round(k)) < 1e-9) {       // 90° の倍数は厳密に
            const int q = ((int(std::llround(k)) % 4) + 4) % 4;
            co = q == 0 ? 1 : q == 2 ? -1 : 0;
            si = q == 1 ? 1 : q == 3 ? -1 : 0;
        } else {
            co = std::cos(deg * kPi / 180);
            si = std::sin(deg * kPi / 180);
        }
    }
    QPointF map(const QPointF &p) const
    {
        return at + QPointF(co * p.x() - si * p.y(), si * p.x() + co * p.y());
    }
};

struct Reader {
    PcbBoard &b;
    QHash<QString, int> layerIndex;
    QHash<QString, QString> netName;                 // 番号 → 名前
    QVector<QVector<QPointF>> edge;
    QMap<QString, int> skipped;
    QMap<QString, int> padNames = {};
    int unfilled = 0, approxPads = 0;

    QString net(const Node &n) const
    {
        const Node *k = n.child("net");
        if (!k) return QString();
        if (!k->str(2).isEmpty()) return k->str(2);  // パッド: (net 1 "GND")
        return netName.value(k->str(1), netName.isEmpty() || !k->str(1).toInt()
                                            ? k->str(1) : QString());
    }
    // "*.Cu" / "F&B.Cu" を含む層の一覧 → copper の添字
    QVector<int> copperOf(const Node &n) const
    {
        QVector<int> out;
        const Node *l = n.child("layers");
        if (!l) l = n.child("layer");
        if (!l) return out;
        for (int i = 1; i < int(l->kids.size()); ++i) {
            const QString s = l->str(i);
            if (s == QLatin1String("*.Cu"))
                for (int k = 0; k < b.copper.size(); ++k) out << k;
            else if (s == QLatin1String("F&B.Cu"))
                out << 0 << b.copper.size() - 1;
            else if (layerIndex.contains(s))
                out << layerIndex.value(s);
        }
        return out;
    }
    void add(int layer, const QString &netn, const QVector<QPointF> &pts,
             PcbShape::Kind kind = PcbShape::Area)
    {
        if (pts.size() < 3) return;
        PcbShape s;
        s.layer = layer;
        s.net = netn;
        s.poly = poly(pts);
        s.kind = kind;
        b.shapes << s;
    }
    void addTrack(int layer, const QString &netn, const QVector<QPointF> &pts, double w)
    {
        // 軸に平行な配線は四角い端にする (直方体 1 個で済み、角も埋まる)
        const bool axis = pts.size() == 2
                          && (std::fabs(pts[0].x() - pts[1].x()) < 1e-10
                              || std::fabs(pts[0].y() - pts[1].y()) < 1e-10);
        const auto o = strokePath(pts, 0.5 * w,
                                  axis ? StrokeCap::Square : StrokeCap::Round);
        if (o.isEmpty() && !pts.isEmpty()) add(layer, netn, circlePoints(pts[0], w / 2),
                                                PcbShape::Track);
        else add(layer, netn, o, PcbShape::Track);
    }

    // 図形 (gr_* / fp_*) の中心線または輪郭
    bool graphic(const Node &n, const Place &pl, QVector<QPointF> &pts, bool &closed)
    {
        const QString kind = n.name().mid(3);
        closed = false;
        const Node *s = n.child("start"), *e = n.child("end");
        if (kind == QLatin1String("line") && s && e) {
            pts = { s->pt(), e->pt() };
        } else if (kind == QLatin1String("rect") && s && e) {
            const QPointF a = s->pt(), c = e->pt();
            pts = { a, QPointF(c.x(), a.y()), c, QPointF(a.x(), c.y()) };
            closed = true;
        } else if (kind == QLatin1String("circle") && n.child("center") && e) {
            const QPointF c = n.child("center")->pt(), r = e->pt();
            pts = circlePoints(c, std::hypot(r.x() - c.x(), r.y() - c.y()));
            closed = true;
        } else if (kind == QLatin1String("arc") && s && e && n.child("mid")) {
            pts = arcPoints(s->pt(), n.child("mid")->pt(), e->pt());
        } else if (kind == QLatin1String("poly")) {
            pts = ptsOf(n.child("pts"));
            closed = true;
        } else {
            return false;
        }
        for (QPointF &p : pts) p = pl.map(p);
        return pts.size() >= 2;
    }
    void readGraphic(const Node &n, const Place &pl)
    {
        const Node *l = n.child("layer");
        const QString layer = l ? l->str(1) : QString();
        const bool isEdge = layer == QLatin1String("Edge.Cuts");
        const QVector<int> cu = copperOf(n);
        if (!isEdge && cu.isEmpty()) return;          // シルクなどは対象外
        QVector<QPointF> pts;
        bool closed = false;
        if (!graphic(n, pl, pts, closed)) { ++skipped[n.name()]; return; }
        if (isEdge) {
            if (closed) pts << pts.first();
            edge << pts;
            return;
        }
        const Node *f = n.child("fill");
        const bool fill = f && f->str(1) != QLatin1String("no")
                          && f->str(1) != QLatin1String("none");
        double w = n.child("width") ? n.child("width")->num(1) * 1e-3 : 0;
        if (const Node *st = n.child("stroke"))
            if (st->child("width")) w = st->child("width")->num(1) * 1e-3;
        for (int k : cu) {
            if (closed && fill) add(k, net(n), pts);
            if (!(w > 0)) continue;
            for (int i = 0; closed && i < pts.size(); ++i)
                addTrack(k, net(n), { pts[i], pts[(i + 1) % pts.size()] }, w);
            if (!closed) addTrack(k, net(n), pts, w);
        }
    }

    void readPad(const Node &n, const Place &fp, const QString &ref)
    {
        const QString type = n.str(2), shape = n.str(3);
        const Node *at = n.child("at"), *size = n.child("size");
        if (!at || !size) return;
        Place pl;
        pl.at = fp.map(at->pt());
        pl.setAngle(at->num(3));                      // 部品の角度を含んだ値
        const Node *dr = n.child("drill");
        QPointF off;
        if (dr && dr->child("offset")) off = dr->child("offset")->pt();
        const double w = size->num(1) * 1e-3, h = size->num(2) * 1e-3;
        const QString netn = net(n);
        QVector<QVector<QPointF>> outs;
        auto rect = [&] {
            QVector<QPointF> r;
            for (const QPointF &c : { QPointF(-w / 2, -h / 2), QPointF(w / 2, -h / 2),
                                      QPointF(w / 2, h / 2), QPointF(-w / 2, h / 2) })
                r << c + off;
            return r;
        };
        if (shape == QLatin1String("circle")) {
            outs << circlePoints(off, w / 2);
        } else if (shape == QLatin1String("oval")) {
            const double d = std::fabs(w - h) / 2;
            const QPointF v = w > h ? QPointF(d, 0) : QPointF(0, d);
            outs << (d > 1e-9 ? strokePath({ off - v, off + v }, qMin(w, h) / 2,
                                           StrokeCap::Round, 0, 0, 16)
                              : circlePoints(off, w / 2));
        } else {
            const Node *opt = n.child("options");
            const Node *anchor = opt ? opt->child("anchor") : nullptr;
            if (shape == QLatin1String("custom") && anchor
                && anchor->str(1) == QLatin1String("circle"))
                outs << circlePoints(off, w / 2);
            else
                outs << rect();
            if (shape == QLatin1String("trapezoid") && n.child("rect_delta")) {
                // KiCad の規約: delta は (y 方向の辺の差, x 方向の辺の差)
                const double dy = n.child("rect_delta")->num(1) * 5e-4;
                const double dx = n.child("rect_delta")->num(2) * 5e-4;
                // y 上向きの (左下, 右下, 右上, 左上)
                outs.last() = { off + QPointF(-w / 2 - dx, -h / 2 - dy),
                                off + QPointF(w / 2 + dx, -h / 2 + dy),
                                off + QPointF(w / 2 - dx, h / 2 - dy),
                                off + QPointF(-w / 2 + dx, h / 2 + dy) };
            } else if (shape == QLatin1String("roundrect")) {
                const double r = qMin(w, h)
                    * qBound(0.0, n.child("roundrect_rratio")
                                      ? n.child("roundrect_rratio")->num(1) : 0.25, 0.5);
                if (r > 1e-9) {          // 角ごとの 1/4 円
                    const QVector<QPointF> c = circlePoints({}, r);
                    const int q = c.size() / 4;
                    QVector<QPointF> o;
                    const double cx = w / 2 - r, cy = h / 2 - r;
                    const QPointF mid[4] = { { cx, cy }, { -cx, cy }, { -cx, -cy },
                                             { cx, -cy } };
                    for (int k = 0; k < 4; ++k)
                        for (int i = 0; i <= q; ++i)
                            o << off + mid[k] + c[(k * q + i) % c.size()];
                    outs.last() = o;
                }
                if (n.child("chamfer_ratio") && n.child("chamfer")) ++approxPads;
            }
            if (const Node *prim = n.child("primitives"))
                for (const Node &g : prim->kids) {
                    if (!g.list) continue;
                    QVector<QPointF> pts;
                    bool closed = false;
                    if (!graphic(g, Place(), pts, closed)) {
                        ++skipped[QStringLiteral("pad ") + g.name()];
                        continue;
                    }
                    const Node *f = g.child("fill");
                    const double gw = g.child("width") ? g.child("width")->num(1) * 1e-3
                                                       : 0;
                    // 塗りの指定が無い多角形は塗る。円は線幅 0 のとき塗る
                    if (closed && (f ? f->str(1) != QLatin1String("no")
                                           && f->str(1) != QLatin1String("none")
                                     : g.name() == QLatin1String("gr_poly") || !(gw > 0)))
                        outs << pts;
                    if (!(gw > 0)) continue;
                    if (closed) pts << pts.first();
                    for (int i = 0; i + 1 < pts.size(); ++i) {
                        const auto o = strokePath({ pts[i], pts[i + 1] }, gw / 2,
                                                  StrokeCap::Round);
                        if (!o.isEmpty()) outs << o;
                    }
                }
        }
        const bool npth = type == QLatin1String("np_thru_hole");
        if (!npth) {
            PcbPad pad;
            pad.name = ref + QLatin1Char('.') + n.str(1);
            const int same = ++padNames[pad.name];
            if (same > 1) pad.name += QStringLiteral("#%1").arg(same);
            pad.net = netn;
            pad.at = pl.map(off);
            // 穴のあるパッドは穴の位置を代表点にする (筒とそこでつながる)
            if (type == QLatin1String("thru_hole")) pad.at = pl.at;
            pad.layers = copperOf(n);
            for (QVector<QPointF> o : outs) {
                for (QPointF &p : o) p = pl.map(p);
                pad.polys << poly(o);
                for (int k : pad.layers) add(k, netn, o, PcbShape::Pad);
            }
            if (!pad.layers.isEmpty() && !n.str(1).isEmpty()) b.pads << pad;
            else if (!pad.layers.isEmpty()) --padNames[ref + QLatin1Char('.')];
        }
        if (type == QLatin1String("thru_hole") && dr && b.copper.size() > 1) {
            const bool oval = dr->str(1) == QLatin1String("oval");
            PcbVia v;
            v.x_m = pl.at.x();
            v.y_m = pl.at.y();
            v.drill_m = (oval ? qMin(dr->num(2), dr->num(3, dr->num(2))) : dr->num(1))
                        * 1e-3;
            v.top = 0;
            v.bottom = b.copper.size() - 1;
            v.net = netn;
            if (v.drill_m > 0) b.vias << v;
        }
    }

    void readZone(const Node &n)
    {
        if (n.child("keepout")) return;
        QString netn = n.child("net_name") ? n.child("net_name")->str(1) : QString();
        if (netn.isEmpty()) netn = net(n);
        const QVector<int> own = copperOf(n);
        int got = 0;
        for (const Node &k : n.kids) {
            if (k.name() != QLatin1String("filled_polygon")) continue;
            ++got;
            const QVector<int> on = k.child("layer") ? copperOf(k) : own;
            for (int l : on) add(l, netn, ptsOf(k.child("pts")));
        }
        if (!got && !own.isEmpty()) ++unfilled;
    }

    void readStackup(const Node &root)
    {
        double total = 1.6e-3;
        if (const Node *g = root.child("general"))
            if (g->child("thickness")) total = g->child("thickness")->num(1, 1.6) * 1e-3;
        const Node *setup = root.child("setup");
        const Node *st = setup ? setup->child("stackup") : nullptr;
        b.dielectric.resize(qMax(0, b.copper.size() - 1));
        if (st) {
            int cu = -1;
            bool mixed = false;
            for (const Node &l : st->kids) {
                if (l.name() != QLatin1String("layer")) continue;
                double t = 0, er = -1, td = -1;
                // 副層 (addsublayer) は厚さを足す
                for (const Node &k : l.kids) {
                    if (k.name() == QLatin1String("thickness")) t += k.num(1) * 1e-3;
                    if (k.name() == QLatin1String("epsilon_r")) {
                        mixed = mixed || (er > 0 && er != k.num(1));
                        if (er < 0) er = k.num(1);
                    }
                    if (k.name() == QLatin1String("loss_tangent") && td < 0) td = k.num(1);
                }
                if (layerIndex.contains(l.str(1))) {
                    cu = layerIndex.value(l.str(1));
                    if (t > 0) b.copper[cu].thick_m = t;
                } else if (cu >= 0 && cu < b.dielectric.size()
                           && l.str(1).startsWith(QLatin1String("dielectric"))) {
                    PcbDielectric &d = b.dielectric[cu];
                    d.name = l.child("material") ? l.child("material")->str(1)
                                                 : l.str(1);
                    d.thick_m += t;
                    if (er > 0) d.epsr = er;
                    if (td >= 0) d.tand = td;
                }
            }
            if (mixed)
                b.warnings << QStringLiteral("副層で比誘電率が違う誘電体は、最初の値で"
                                             "代表しました");
            b.stackupFromFile = true;
            for (const PcbDielectric &d : b.dielectric)
                if (!(d.thick_m > 0)) b.stackupFromFile = false;
        }
        if (!b.stackupFromFile && !b.dielectric.isEmpty()) {
            double cu = 0;
            for (const PcbCopperLayer &c : b.copper) cu += c.thick_m;
            for (PcbDielectric &d : b.dielectric) {
                d = PcbDielectric();
                d.name = QStringLiteral("FR4");
                d.thick_m = qMax(1e-6, (total - cu) / b.dielectric.size());
            }
            b.warnings << QStringLiteral(
                "層構成がファイルに無いので、全体の厚さ %1 mm を等分し、銅 35 µm・"
                "εr 4.5・tanδ 0.02 を仮定しました").arg(total * 1e3);
        }
        b.layoutStackup();
    }

    bool run(const Node &root, QString *err)
    {
        const Node *ls = root.child("layers");
        if (root.name() != QLatin1String("kicad_pcb") || !ls) {
            if (err) *err = QStringLiteral("not a KiCad board file");
            return false;
        }
        for (const Node &l : ls->kids)
            if (l.list && l.str(1).endsWith(QLatin1String(".Cu"))) {
                PcbCopperLayer c;
                c.name = l.str(1);
                b.copper << c;
            }
        // 番号の順は版で違う (新しい版は F=0, B=2, In1=4 …) ので名前で並べる
        std::stable_sort(b.copper.begin(), b.copper.end(),
                         [](const PcbCopperLayer &x, const PcbCopperLayer &y) {
            auto key = [](const QString &n) {
                return n == QLatin1String("F.Cu") ? 0
                     : n == QLatin1String("B.Cu") ? 1000
                     : n.mid(2, n.size() - 5).toInt();
            };
            return key(x.name) < key(y.name);
        });
        for (int i = 0; i < b.copper.size(); ++i) layerIndex[b.copper[i].name] = i;
        if (b.copper.isEmpty()) {
            if (err) *err = QStringLiteral("no copper layer");
            return false;
        }
        for (const Node &n : root.kids)
            if (n.name() == QLatin1String("net")) netName[n.str(1)] = n.str(2);
        readStackup(root);

        for (const Node &n : root.kids) {
            const QString k = n.name();
            if (k == QLatin1String("segment") || k == QLatin1String("arc")) {
                const QVector<int> on = copperOf(n);
                const Node *s = n.child("start"), *e = n.child("end");
                if (on.isEmpty() || !s || !e || !n.child("width")) continue;
                const QVector<QPointF> pts =
                    n.child("mid") ? arcPoints(s->pt(), n.child("mid")->pt(), e->pt())
                                   : QVector<QPointF>{ s->pt(), e->pt() };
                addTrack(on.first(), net(n), pts, n.child("width")->num(1) * 1e-3);
                PcbTrack t;
                t.layer = on.first();
                t.net = net(n);
                t.width_m = n.child("width")->num(1) * 1e-3;
                t.pts = n.child("mid") ? arcPoints(s->pt(), n.child("mid")->pt(),
                                                   e->pt(), true) : pts;
                b.tracks << t;
            } else if (k == QLatin1String("via")) {
                const QVector<int> on = copperOf(n);
                if (!n.child("at") || on.isEmpty()) continue;
                PcbVia v;
                const QPointF c = n.child("at")->pt();
                v.x_m = c.x();
                v.y_m = c.y();
                v.drill_m = n.child("drill") ? n.child("drill")->num(1) * 1e-3 : 0;
                v.top = *std::min_element(on.cbegin(), on.cend());
                v.bottom = *std::max_element(on.cbegin(), on.cend());
                v.net = net(n);
                const double sz = n.child("size") ? n.child("size")->num(1) * 1e-3 : 0;
                if (!(v.drill_m > 0)) v.drill_m = sz / 2;
                v.size_m = sz;
                b.vias << v;
                for (int l = v.top; l <= v.bottom; ++l)
                    if (sz > 0) add(l, v.net, circlePoints(c, sz / 2), PcbShape::Via);
            } else if (k == QLatin1String("footprint") || k == QLatin1String("module")) {
                const Place pl = Place::from(n.child("at"));
                // 部品番号: 版 7 までは fp_text reference、8 からは property
                QString ref;
                for (const Node &c : n.kids)
                    if ((c.name() == QLatin1String("fp_text")
                         && c.str(1) == QLatin1String("reference"))
                        || (c.name() == QLatin1String("property")
                            && c.str(1) == QLatin1String("Reference")))
                        ref = c.str(2);
                for (const Node &c : n.kids) {
                    if (c.name() == QLatin1String("pad")) readPad(c, pl, ref);
                    else if (c.name() == QLatin1String("zone")) readZone(c);
                    else if (c.name().startsWith(QLatin1String("fp_"))
                             || c.name() == QLatin1String("property"))
                        readGraphic(c, pl);     // 銅箔の文字は「読めない図形」に数える
                }
            } else if (k == QLatin1String("zone")) {
                readZone(n);
            } else if (k.startsWith(QLatin1String("gr_"))) {
                readGraphic(n, Place());
            }
        }

        int open = 0;
        b.outline = chainLoops(edge, 1e-6, &open);
        if (open)
            b.warnings << QStringLiteral("外形 (Edge.Cuts) に閉じていない線が %1 本"
                                         "あります").arg(open);
        if (b.outline.isEmpty())
            b.warnings << QStringLiteral("閉じた外形が無いので、誘電体は作れません");
        if (unfilled)
            b.warnings << QStringLiteral(
                "塗りつぶしが計算されていないゾーンが %1 個あります。KiCad で塗りつぶして"
                " (B キー) 保存し直してください").arg(unfilled);
        if (approxPads)
            b.warnings << QStringLiteral("角を落としたパッド %1 個は、落とす前の形で近似しました")
                              .arg(approxPads);
        for (auto it = skipped.cbegin(); it != skipped.cend(); ++it)
            b.warnings << QStringLiteral("読めない図形 %1: %2 個").arg(it.key())
                              .arg(it.value());
        return true;
    }
};

} // namespace

bool KicadPcb::parse(const QByteArray &text, PcbBoard &b, QString *err)
{
    b = PcbBoard();
    Node root;
    if (!parseTree(text, root, err)) return false;
    Reader r{ b, {}, {}, {}, {} };
    return r.run(root, err);
}

bool KicadPcb::load(const QString &path, PcbBoard &b, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err) *err = f.errorString();
        return false;
    }
    return parse(f.readAll(), b, err);
}
