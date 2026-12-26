// GerberIO.cpp — Gerber (RS-274X / X2) と Excellon ドリルの読み手
//
// 対応: 座標書式と単位、開口 C / R / O / P とマクロ (円・線・矩形・多角形)、
// 直線と円弧、領域 (G36/G37)、X2 の役割 (TF.FileFunction) とネット (TO.N)。
// 抜き (LPC)・繰り返し (SR)・ブロック開口 (AB) と、抜きを含むマクロは**読まずに
// 断る** — 無視すると抜いた所が導体のまま残り、短絡した基板になるため。
#include "PcbBoard.h"
#include "StrokePath.h"

#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QRegularExpression>

#include <algorithm>
#include <cmath>

using namespace ofd;

namespace {

constexpr double kPi = 3.14159265358979323846;

QVector<QPointF> circle(const QPointF &c, double r, int minN = 16)
{
    const double st = 2 * std::acos(qMax(0.0, 1 - 5e-7 / qMax(r, 1e-6)));
    const int n = qBound(minN, int(std::ceil(2 * kPi / st / 4)) * 4, 720);
    QVector<QPointF> o;
    for (int i = 0; i < n; ++i)
        o << c + QPointF(r * std::cos(2 * kPi * i / n), r * std::sin(2 * kPi * i / n));
    return o;
}

QVector<QPointF> box(double w, double h)
{
    return { { -w / 2, -h / 2 }, { w / 2, -h / 2 }, { w / 2, h / 2 }, { -w / 2, h / 2 } };
}

QVector<QPointF> rotated(QVector<QPointF> p, double deg)
{
    if (deg == 0) return p;
    const double c = std::cos(deg * kPi / 180), s = std::sin(deg * kPi / 180);
    for (QPointF &q : p) q = QPointF(c * q.x() - s * q.y(), s * q.x() + c * q.y());
    return p;
}

GdsPolygon poly(const QVector<QPointF> &pts)
{
    GdsPolygon p;
    for (const QPointF &q : pts) { p.x_m << q.x(); p.y_m << q.y(); }
    return p;
}

struct Aperture {
    QVector<QVector<QPointF>> flash;   // 置いたときの形
    double width = 0;                  // 線を引くときの太さ
    bool   round = true;               // 丸い開口か (線の端の形)
};

// マクロの式: 数、$n、+ − x / と括弧
class Expr {
public:
    Expr(const QString &s, const QVector<double> &v) : m_s(s), m_v(v) {}
    double value(bool *ok)
    {
        const double r = sum();
        *ok = m_ok && m_i == m_s.size();
        return r;
    }

private:
    double sum()
    {
        double r = product();
        while (m_i < m_s.size() && (m_s[m_i] == '+' || m_s[m_i] == '-')) {
            const bool add = m_s[m_i++] == '+';
            const double b = product();
            r = add ? r + b : r - b;
        }
        return r;
    }
    double product()
    {
        double r = atom();
        while (m_i < m_s.size()
               && (m_s[m_i] == 'x' || m_s[m_i] == 'X' || m_s[m_i] == '/')) {
            const bool mul = m_s[m_i++] != '/';
            const double b = atom();
            r = mul ? r * b : r / b;
        }
        return r;
    }
    double atom()
    {
        if (m_i >= m_s.size()) { m_ok = false; return 0; }
        const QChar c = m_s[m_i];
        if (c == '-') { ++m_i; return -atom(); }
        if (c == '+') { ++m_i; return atom(); }
        if (c == '(') {
            ++m_i;
            const double r = sum();
            if (m_i < m_s.size() && m_s[m_i] == ')') ++m_i; else m_ok = false;
            return r;
        }
        const bool var = c == '$';
        if (var) ++m_i;
        const int st = m_i;
        while (m_i < m_s.size() && (m_s[m_i].isDigit() || m_s[m_i] == '.')) ++m_i;
        bool ok = false;
        const double v = m_s.mid(st, m_i - st).toDouble(&ok);
        if (!ok) { m_ok = false; return 0; }
        return var ? m_v.value(int(v) - 1, 0.0) : v;
    }
    QString m_s;
    QVector<double> m_v;
    int m_i = 0;
    bool m_ok = true;
};

// マクロ + 引数 → 形。読めない部品・抜きがあれば false
bool expandMacro(const QStringList &body, QVector<double> v, double unit, Aperture &a,
                 QString *why)
{
    for (const QString &raw : body) {
        const QString line = raw.trimmed();
        if (line.isEmpty() || line.startsWith(QLatin1String("0 "))
            || line == QLatin1String("0")) continue;
        bool ok = false;
        if (line.startsWith('$')) {                    // $4=$1x0.5
            const int eq = line.indexOf('=');
            const int k = line.mid(1, eq - 1).toInt();
            const double x = Expr(line.mid(eq + 1), v).value(&ok);
            if (!ok || k < 1 || k > 1000) { *why = line; return false; }
            while (v.size() < k) v << 0.0;
            v[k - 1] = x;
            continue;
        }
        QVector<double> p;
        for (const QString &t : line.split(',')) {
            p << Expr(QString(t).remove(' '), v).value(&ok);
            if (!ok) { *why = line; return false; }
        }
        const int code = int(p[0]);
        auto need = [&](int n) { return p.size() >= n; };
        if ((code == 1 || code == 4 || code == 5 || code == 20 || code == 21)
            && need(2) && p[1] == 0) {
            *why = QStringLiteral("clear (exposure off) macro primitive");
            return false;
        }
        if (code == 1 && need(5)) {
            a.flash << rotated(circle({ p[3] * unit, p[4] * unit }, p[2] * unit / 2),
                               p.value(5));
        } else if (code == 20 && need(7)) {
            a.flash << rotated(strokePath({ { p[3] * unit, p[4] * unit },
                                            { p[5] * unit, p[6] * unit } },
                                          p[2] * unit / 2, StrokeCap::Flat), p.value(7));
        } else if (code == 21 && need(6)) {
            QVector<QPointF> r = box(p[2] * unit, p[3] * unit);
            for (QPointF &q : r) q += QPointF(p[4] * unit, p[5] * unit);
            a.flash << rotated(r, p.value(6));
        } else if (code == 4 && need(3) && need(5 + 2 * int(p[2]))) {
            QVector<QPointF> r;
            for (int i = 0; i < int(p[2]); ++i)
                r << QPointF(p[3 + 2 * i] * unit, p[4 + 2 * i] * unit);
            a.flash << rotated(r, p.value(5 + 2 * int(p[2])));
        } else if (code == 5 && need(6) && p[2] >= 3) {
            QVector<QPointF> r;
            for (int i = 0; i < int(p[2]); ++i) {
                const double t = 2 * kPi * i / int(p[2]);
                r << QPointF(p[3] * unit + p[5] * unit / 2 * std::cos(t),
                             p[4] * unit + p[5] * unit / 2 * std::sin(t));
            }
            a.flash << rotated(r, p.value(6));
        } else {
            *why = QStringLiteral("macro primitive %1").arg(code);
            return false;
        }
    }
    return true;
}

} // namespace

bool GerberIO::parseGerber(const QByteArray &bytes, Layer &out, QString *err)
{
    const QString t = QString::fromLatin1(bytes);
    auto fail = [&](const QString &why) {
        if (err) *err = why;
        return false;
    };
    double unit = 1e-3;                 // 1 単位の長さ [m]
    int decimals = -1, digits = 0;
    bool trailing = false;              // 末尾のゼロを省く書式
    QHash<int, Aperture> ap;
    QHash<QString, QStringList> macros;
    int cur = -1, interp = 1, op = 0;
    bool region = false, single = false, any = false;
    QString net;
    QPointF pos;
    QVector<QPointF> track;             // 続けて引いている線 / 領域の輪郭

    auto addShape = [&](const QVector<QPointF> &p) {
        if (p.size() < 3) return;
        PcbShape s;
        s.net = net;
        s.poly = poly(p);
        out.shapes << s;
    };
    auto flush = [&] {
        if (region) {
            if (track.size() >= 3) addShape(track);
        } else if (track.size() >= 2) {
            out.lines << track;
            const Aperture a = ap.value(cur);
            // 折れ線は線分ごとに分ける (鋭角でも形が崩れない)
            for (int i = 0; i + 1 < track.size() && a.width > 0; ++i) {
                const QPointF d = track[i + 1] - track[i];
                const bool axis = std::fabs(d.x()) < 1e-10 || std::fabs(d.y()) < 1e-10;
                const auto o = strokePath({ track[i], track[i + 1] }, a.width / 2,
                                          axis || !a.round ? StrokeCap::Square
                                                           : StrokeCap::Round);
                addShape(o.isEmpty() ? circle(track[i], a.width / 2) : o);
            }
        }
        track.clear();
    };
    auto coord = [&](const QString &s, double *v) {
        bool ok = false;
        if (s.contains('.')) { *v = s.toDouble(&ok) * unit; return ok; }
        QString d = s;
        const bool neg = d.startsWith('-');
        if (neg || d.startsWith('+')) d.remove(0, 1);
        if (trailing) while (d.size() < digits + decimals) d += '0';
        *v = d.toDouble(&ok) * std::pow(10.0, -decimals) * unit * (neg ? -1 : 1);
        return ok;
    };

    int i = 0;
    const int n = t.size();
    while (i < n) {
        if (t[i].isSpace()) { ++i; continue; }
        if (t[i] == '%') {                              // 拡張命令
            const int e = t.indexOf('%', i + 1);
            if (e < 0) return fail(QStringLiteral("unterminated %"));
            QStringList cmds = t.mid(i + 1, e - i - 1).remove('\n').remove('\r')
                                   .split('*');
            i = e + 1;
            if (!cmds.isEmpty() && cmds.last().isEmpty()) cmds.removeLast();
            if (cmds.isEmpty()) continue;
            const QString c = cmds.first();
            if (c.startsWith(QLatin1String("AM"))) {
                macros.insert(c.mid(2), cmds.mid(1));
                continue;
            }
            for (const QString &cmd : cmds) {
                const QString k = cmd.left(2);
                if (k == QLatin1String("FS")) {
                    static const QRegularExpression re(
                        QStringLiteral("^FS([LTD])([AI])X(\\d)(\\d)Y(\\d)(\\d)"));
                    const auto m = re.match(cmd);
                    if (!m.hasMatch() || m.captured(2) == QLatin1String("I"))
                        return fail(QStringLiteral("coordinate format %1").arg(cmd));
                    trailing = m.captured(1) == QLatin1String("T");
                    digits = m.captured(3).toInt();
                    decimals = m.captured(4).toInt();
                } else if (k == QLatin1String("MO")) {
                    unit = cmd.contains(QLatin1String("IN")) ? 25.4e-3 : 1e-3;
                } else if (k == QLatin1String("AD")) {
                    static const QRegularExpression re(
                        QStringLiteral("^ADD(\\d+)([^,]+)(?:,(.*))?$"));
                    const auto m = re.match(cmd);
                    if (!m.hasMatch()) return fail(cmd);
                    QVector<double> v;
                    for (const QString &x : m.captured(3).split('X', Qt::SkipEmptyParts))
                        v << x.toDouble();
                    const QString kind = m.captured(2);
                    Aperture a;
                    const double w = v.value(0) * unit, h = v.value(1) * unit;
                    if (kind == QLatin1String("C")) {
                        a.width = w;
                        if (w > 0) a.flash << circle({}, w / 2);
                    } else if (kind == QLatin1String("R")) {
                        a.width = qMin(w, h);
                        a.round = false;
                        a.flash << box(w, h);
                    } else if (kind == QLatin1String("O")) {
                        a.width = qMin(w, h);
                        const double d = std::fabs(w - h) / 2;
                        const QPointF e2 = w > h ? QPointF(d, 0) : QPointF(0, d);
                        a.flash << (d > 1e-9 ? strokePath({ -e2, e2 }, a.width / 2,
                                                          StrokeCap::Round, 0, 0, 16)
                                             : circle({}, w / 2));
                    } else if (kind == QLatin1String("P")) {
                        a.width = w;
                        QVector<QPointF> p;
                        for (int q = 0; q < int(v.value(1)); ++q) {
                            const double g = 2 * kPi * q / v[1] + v.value(2) * kPi / 180;
                            p << QPointF(w / 2 * std::cos(g), w / 2 * std::sin(g));
                        }
                        a.flash << p;
                    } else if (macros.contains(kind)) {
                        QString why;
                        if (!expandMacro(macros.value(kind), v, unit, a, &why))
                            return fail(QStringLiteral("aperture macro %1: %2")
                                            .arg(kind, why));
                    } else {
                        return fail(QStringLiteral("aperture %1").arg(kind));
                    }
                    ap.insert(m.captured(1).toInt(), a);
                } else if (k == QLatin1String("LP")) {
                    flush();
                    if (cmd != QLatin1String("LPD"))
                        return fail(QStringLiteral("clear polarity (LPC)"));
                } else if (k == QLatin1String("LM") || k == QLatin1String("LR")
                           || k == QLatin1String("LS")) {
                    static const QRegularExpression id(
                        QStringLiteral("^(LMN|LR[+-]?0*\\.?0*|LS0*1\\.?0*)$"));
                    if (!id.match(cmd).hasMatch())
                        return fail(QStringLiteral("aperture transform %1").arg(cmd));
                } else if (k == QLatin1String("SR") || k == QLatin1String("AB")) {
                    static const QRegularExpression one(
                        QStringLiteral("^SR(X1Y1.*)?$"));
                    if (k == QLatin1String("AB") || !one.match(cmd).hasMatch())
                        return fail(QStringLiteral("%1 (repeat / block)").arg(k));
                } else if (cmd.startsWith(QLatin1String("TF.FileFunction,"))) {
                    const QStringList f = cmd.split(',');
                    const QString r = f.value(1);
                    if (r == QLatin1String("Copper")) {
                        out.role = Layer::Role::Copper;
                        out.copperIndex = f.value(2).mid(1).toInt();
                    } else if (r == QLatin1String("Profile")) {
                        out.role = Layer::Role::Outline;
                    } else {
                        out.role = Layer::Role::Other;
                    }
                } else if (cmd.startsWith(QLatin1String("TO.N,"))) {
                    flush();
                    net = cmd.mid(5);
                } else if (cmd == QLatin1String("TD")
                           || cmd.startsWith(QLatin1String("TD.N"))) {
                    flush();
                    net.clear();
                }
            }
            continue;
        }
        const int e = t.indexOf('*', i);
        if (e < 0) break;
        QString w = t.mid(i, e - i).remove('\n').remove('\r').remove(' ');
        i = e + 1;
        if (w.startsWith(QLatin1String("G04"))) {       // 注釈 (X2 を注釈に書く版)
            if (w.startsWith(QLatin1String("G04#@!TF.FileFunction,Copper,L"))) {
                out.role = Layer::Role::Copper;
                out.copperIndex = w.section(',', 2, 2).mid(1).toInt();
            } else if (w.startsWith(QLatin1String("G04#@!TF.FileFunction,Profile"))) {
                out.role = Layer::Role::Outline;
            } else if (w.startsWith(QLatin1String("G04#@!TF.FileFunction,"))) {
                out.role = Layer::Role::Other;
            } else if (w.startsWith(QLatin1String("G04#@!TO.N,"))) {
                flush();
                net = w.mid(11);
            } else if (w == QLatin1String("G04#@!TD")) {
                flush();
                net.clear();
            }
            continue;
        }
        if (w == QLatin1String("M02") || w == QLatin1String("M00")) break;
        static const QRegularExpression g(QStringLiteral("^G(\\d+)"));
        for (auto m = g.match(w); m.hasMatch(); m = g.match(w)) {
            const int c = m.captured(1).toInt();
            if (c >= 1 && c <= 3) interp = c;
            else if (c == 36) { flush(); region = true; }
            else if (c == 37) { flush(); region = false; }
            else if (c == 74) single = true;
            else if (c == 75) single = false;
            else if (c == 70) unit = 25.4e-3;
            else if (c == 71) unit = 1e-3;
            else if (c == 91) return fail(QStringLiteral("incremental coordinates"));
            w.remove(0, m.capturedLength());
        }
        if (w.isEmpty()) continue;
        static const QRegularExpression xy(QStringLiteral(
            "^(?:X([+-]?[\\d.]+))?(?:Y([+-]?[\\d.]+))?(?:I([+-]?[\\d.]+))?"
            "(?:J([+-]?[\\d.]+))?(?:D(\\d+))?$"));
        const auto m = xy.match(w);
        if (!m.hasMatch()) continue;                    // 使わない命令
        const int d = m.captured(5).isEmpty() ? -1 : m.captured(5).toInt();
        if (d >= 10) { flush(); cur = d; continue; }
        if (d > 0) op = d;
        if (decimals < 0) return fail(QStringLiteral("no coordinate format (FS)"));
        QPointF to = pos;
        double v = 0, ci = 0, cj = 0;
        if (!m.captured(1).isEmpty()) { if (!coord(m.captured(1), &v)) return fail(w); to.setX(v); }
        if (!m.captured(2).isEmpty()) { if (!coord(m.captured(2), &v)) return fail(w); to.setY(v); }
        if (!m.captured(3).isEmpty() && !coord(m.captured(3), &ci)) return fail(w);
        if (!m.captured(4).isEmpty() && !coord(m.captured(4), &cj)) return fail(w);
        any = true;
        if (op == 2) {
            flush();
        } else if (op == 3) {
            flush();
            for (QVector<QPointF> f : ap.value(cur).flash) {
                for (QPointF &q : f) q += to;
                addShape(f);
            }
        } else if (op == 1) {
            if (track.isEmpty()) track << pos;
            if (!region && !(ap.value(cur).width > 0) && ap.value(cur).flash.size())
                return fail(QStringLiteral("drawing with a macro aperture"));
            if (interp == 1) {
                track << to;
            } else {
                const double sg = interp == 3 ? 1 : -1;
                QPointF c = pos + QPointF(ci, cj);
                if (single) {          // 90° 以内: I / J は符号なし
                    double best = 1e300;
                    for (int q = 0; q < 4; ++q) {
                        const QPointF k = pos + QPointF(q & 1 ? -ci : ci, q & 2 ? -cj : cj);
                        const double a0 = std::atan2(pos.y() - k.y(), pos.x() - k.x());
                        double a1 = std::atan2(to.y() - k.y(), to.x() - k.x());
                        double sw = sg * (a1 - a0);
                        while (sw < -1e-9) sw += 2 * kPi;
                        const double er = std::fabs(
                            std::hypot(pos.x() - k.x(), pos.y() - k.y())
                            - std::hypot(to.x() - k.x(), to.y() - k.y()));
                        if (sw <= kPi / 2 + 1e-3 && er < best) { best = er; c = k; }
                    }
                }
                const double r = std::hypot(pos.x() - c.x(), pos.y() - c.y());
                const double a0 = std::atan2(pos.y() - c.y(), pos.x() - c.x());
                double sw = sg * (std::atan2(to.y() - c.y(), to.x() - c.x()) - a0);
                while (sw <= 1e-9) sw += 2 * kPi;       // 始点 = 終点は 1 周
                const double st = 2 * std::acos(qMax(0.0, 1 - 5e-7 / qMax(r, 1e-6)));
                const int k = qBound(1, int(std::ceil(sw / st)), 720);
                for (int q = 1; q < k; ++q) {
                    const double a = a0 + sg * sw * q / k;
                    track << c + QPointF(r * std::cos(a), r * std::sin(a));
                }
                track << to;
            }
        }
        pos = to;
    }
    flush();
    if (!any) return fail(QStringLiteral("no drawing commands"));
    return true;
}

bool GerberIO::parseDrill(const QByteArray &bytes, Layer &out, QString *err)
{
    out.role = Layer::Role::Drill;
    double unit = 1e-3;
    int intDigits = 3, decDigits = 3;
    bool leadingKept = false;            // LZ = 先頭のゼロを残す書式
    QHash<int, double> tool;
    QHash<int, bool> plated;
    double cur = 0;
    bool toolPlated = true, curPlated = true;
    QPointF pos;
    bool head = false, rout = false;
    static const QRegularExpression tdef(QStringLiteral("^T(\\d+).*?C([\\d.]+)"));
    static const QRegularExpression tsel(QStringLiteral("^T(\\d+)$"));
    static const QRegularExpression xy(QStringLiteral(
        "^(?:G85)?(?:X([+-]?[\\d.]+))?(?:Y([+-]?[\\d.]+))?"
        "(?:G85(?:X([+-]?[\\d.]+))?(?:Y([+-]?[\\d.]+))?)?$"));
    static const QRegularExpression fmt(QStringLiteral("(\\d+)[:.](\\d+)"));
    auto coord = [&](const QString &s) {
        if (s.contains('.')) return s.toDouble() * unit;
        QString d = s;
        const bool neg = d.startsWith('-');
        if (neg || d.startsWith('+')) d.remove(0, 1);
        if (leadingKept) while (d.size() < intDigits + decDigits) d += '0';
        return d.toDouble() * std::pow(10.0, -decDigits) * unit * (neg ? -1 : 1);
    };
    for (const QString &raw : QString::fromLatin1(bytes).split('\n')) {
        const QString l = raw.trimmed();
        if (l.isEmpty()) continue;
        if (l.startsWith(';')) {
            // めっきの有無はファイル全体 (TF) か工具ごと (TA) に書かれる
            if (l.contains(QLatin1String("TF.FileFunction,"))) {
                const QStringList f = l.section(QLatin1String("TF.FileFunction,"), 1)
                                          .split(',');
                out.plated = f.value(0) != QLatin1String("NonPlated");
                out.spanTop = f.value(1).toInt();
                out.spanBottom = f.value(2).toInt();
            } else if (l.contains(QLatin1String("TA.AperFunction,"))) {
                toolPlated = !l.contains(QLatin1String("NonPlated"));
            } else if (l.contains(QLatin1String("TYPE=NON_PLATED"))) {
                out.plated = toolPlated = false;
            } else if (l.contains(QLatin1String("TYPE=PLATED"))) {
                toolPlated = true;
            }
            if (l.contains(QLatin1String("FILE_FORMAT")) || l.contains(QLatin1String("FORMAT={"))) {
                const auto m = fmt.match(l);
                if (m.hasMatch()) {
                    intDigits = m.captured(1).toInt();
                    decDigits = m.captured(2).toInt();
                }
            }
            continue;
        }
        if (l == QLatin1String("M48")) { head = true; continue; }
        if (l == QLatin1String("%") || l == QLatin1String("M95")) continue;
        if (l.startsWith(QLatin1String("METRIC")) || l.startsWith(QLatin1String("INCH"))
            || l == QLatin1String("M71") || l == QLatin1String("M72")) {
            const bool inch = l.startsWith(QLatin1String("INCH")) || l == QLatin1String("M72");
            unit = inch ? 25.4e-3 : 1e-3;
            if (inch) { intDigits = 2; decDigits = 4; }
            if (l.contains(QLatin1String("LZ"))) leadingKept = true;
            if (l.contains(QLatin1String("TZ"))) leadingKept = false;
            const int dot = l.indexOf('.');       // METRIC,LZ,000.000
            if (dot > 0) {
                intDigits = l.mid(0, dot).count('0');
                decDigits = l.mid(dot + 1).count('0');
            }
            continue;
        }
        if (l == QLatin1String("M30") || l == QLatin1String("M00")) break;
        if (l == QLatin1String("G00") || l.startsWith(QLatin1String("G00X"))) {
            rout = true;
            continue;
        }
        if (l == QLatin1String("G05") || l == QLatin1String("G81")) { rout = false; continue; }
        auto m = tdef.match(l);
        if (m.hasMatch()) {
            tool.insert(m.captured(1).toInt(), m.captured(2).toDouble() * unit);
            plated.insert(m.captured(1).toInt(), toolPlated);
            continue;
        }
        m = tsel.match(l);
        if (m.hasMatch()) {
            cur = tool.value(m.captured(1).toInt(), 0.0);
            curPlated = plated.value(m.captured(1).toInt(), true);
            continue;
        }
        if (rout) continue;                       // 削り出しの経路は穴ではない
        m = xy.match(l);
        if (!m.hasMatch() || !l.contains(QRegularExpression(QStringLiteral("[XY]"))))
            continue;
        if (!m.captured(1).isEmpty()) pos.setX(coord(m.captured(1)));
        if (!m.captured(2).isEmpty()) pos.setY(coord(m.captured(2)));
        if (!(cur > 0)) {
            if (err) *err = QStringLiteral("hole without a tool diameter");
            return false;
        }
        if (!curPlated || !out.plated) { ++out.unplatedHoles; continue; }
        PcbVia v;
        v.x_m = pos.x();
        v.y_m = pos.y();
        v.drill_m = cur;
        out.holes << v;
    }
    if (!head) {
        if (err) *err = QStringLiteral("not an Excellon drill file");
        return false;
    }
    return true;
}

void GerberIO::guessRole(Layer &l)
{
    if (l.role != Layer::Role::Unknown) return;
    const QString name = QFileInfo(l.path).fileName().toLower();
    const QString ext = QFileInfo(l.path).suffix().toLower();
    using R = Layer::Role;
    static const QRegularExpression inner(QStringLiteral("^gp?(\\d+)$"));
    const auto m = inner.match(ext);
    if (ext == QLatin1String("gtl") || name.contains(QLatin1String("f_cu"))
        || name.contains(QLatin1String("f.cu"))) {
        l.role = R::Copper;
        l.copperIndex = 1;
    } else if (ext == QLatin1String("gbl") || name.contains(QLatin1String("b_cu"))
               || name.contains(QLatin1String("b.cu"))) {
        l.role = R::Copper;
        l.bottom = true;
        l.copperIndex = 10000;
    } else if (m.hasMatch()) {                   // .g1 .g2 / .gp1 (内層)
        l.role = R::Copper;
        l.copperIndex = 1 + m.captured(1).toInt();
    } else if (ext == QLatin1String("gko") || ext == QLatin1String("gm1")
               || ext == QLatin1String("gml") || name.contains(QLatin1String("edge_cuts"))
               || name.contains(QLatin1String("edge.cuts"))
               || name.contains(QLatin1String("outline"))) {
        l.role = R::Outline;
    }
}

bool GerberIO::loadSet(const QStringList &paths, double boardThick_m,
                       double copperThick_m, double epsr, double tand, PcbBoard &b,
                       QString *err)
{
    b = PcbBoard();
    QVector<Layer> layers;
    QStringList unknown;
    for (const QString &path : paths) {
        QFile f(path);
        const QString name = QFileInfo(path).fileName();
        if (!f.open(QIODevice::ReadOnly)) {
            if (err) *err = name + QStringLiteral(": ") + f.errorString();
            return false;
        }
        const QByteArray t = f.readAll();
        Layer l;
        l.path = path;
        QString why;
        const bool drill = t.left(4096).contains("M48");
        guessRole(l);                             // 属性があれば下で上書きされる
        const Layer byName = l;
        const bool ok = drill ? parseDrill(t, l, &why) : parseGerber(t, l, &why);
        if (!ok) {
            // シルクやレジストは使わないので、読めなくても構わない
            if (!drill && byName.role == Layer::Role::Unknown
                && l.role != Layer::Role::Copper && l.role != Layer::Role::Outline) {
                unknown << name;
                continue;
            }
            if (err) *err = name + QStringLiteral(": ") + why;
            return false;
        }
        if (l.role == Layer::Role::Unknown) unknown << name;
        layers << l;
    }
    std::stable_sort(layers.begin(), layers.end(), [](const Layer &x, const Layer &y) {
        return x.copperIndex < y.copperIndex;
    });
    QVector<QVector<QPointF>> edge;
    for (const Layer &l : layers) {
        if (l.role == Layer::Role::Copper) {
            PcbCopperLayer c;
            c.name = QFileInfo(l.path).fileName();
            c.thick_m = copperThick_m;
            for (PcbShape s : l.shapes) {
                s.layer = b.copper.size();
                b.shapes << s;
            }
            b.copper << c;
        } else if (l.role == Layer::Role::Outline) {
            edge += l.lines;
            if (l.lines.isEmpty())                // 領域で描いた外形
                for (const PcbShape &s : l.shapes) {
                    QVector<QPointF> p;
                    for (int i = 0; i < s.poly.x_m.size(); ++i)
                        p << QPointF(s.poly.x_m[i], s.poly.y_m[i]);
                    p << p.first();
                    edge << p;
                }
        }
    }
    if (b.copper.isEmpty()) {
        if (err) *err = QStringLiteral("no copper layer among the selected files");
        return false;
    }
    int nonPlated = 0;
    for (const Layer &l : layers) {
        if (l.role != Layer::Role::Drill) continue;
        nonPlated += l.unplatedHoles;
        for (PcbVia v : l.holes) {
            // 貫通していない穴は、属性の層の範囲 (1 始まり) に合わせる
            const bool span = l.spanTop >= 1 && l.spanBottom > l.spanTop
                              && l.spanBottom <= b.copper.size();
            v.top = span ? l.spanTop - 1 : 0;
            v.bottom = span ? l.spanBottom - 1 : b.copper.size() - 1;
            if (b.copper.size() > 1) b.vias << v;
        }
    }
    b.dielectric.resize(b.copper.size() - 1);
    for (PcbDielectric &d : b.dielectric) {
        d.name = QStringLiteral("board");
        d.epsr = epsr;
        d.tand = tand;
        d.thick_m = qMax(1e-6, (boardThick_m - b.copper.size() * copperThick_m)
                                   / b.dielectric.size());
    }
    b.layoutStackup();
    int open = 0;
    b.outline = chainLoops(edge, 2e-6, &open);
    if (open) b.warnings << QStringLiteral(
        "外形に閉じていない線が %1 本あります").arg(open);
    if (b.outline.isEmpty()) b.warnings << QStringLiteral(
        "閉じた外形が無いので、誘電体は作れません");
    if (nonPlated) b.warnings << QStringLiteral(
        "めっきの無い穴 %1 個は使いません").arg(nonPlated);
    if (!unknown.isEmpty())
        b.warnings << QStringLiteral("使わなかったファイル: ") + unknown.join(QStringLiteral(", "));
    return true;
}
