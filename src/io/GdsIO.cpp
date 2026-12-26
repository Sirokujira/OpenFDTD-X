// GdsIO.cpp
#include "GdsIO.h"
#include "StrokePath.h"

#include <QDataStream>
#include <QFile>
#include <QHash>
#include <QSet>

#include <cmath>

namespace ofd {
namespace GdsIO {

namespace {

// レコード型
enum Rec : quint8 {
    HEADER = 0x00, BGNLIB = 0x01, LIBNAME = 0x02, UNITS = 0x03, ENDLIB = 0x04,
    BGNSTR = 0x05, STRNAME = 0x06, ENDSTR = 0x07, BOUNDARY = 0x08,
    PATH = 0x09, SREF = 0x0A, AREF = 0x0B, TEXT = 0x0C,
    LAYER = 0x0D, DATATYPE = 0x0E, WIDTH = 0x0F, XY = 0x10, ENDEL = 0x11,
    SNAME = 0x12, COLROW = 0x13, NODE = 0x15, STRANS = 0x1A, MAG = 0x1B,
    ANGLE = 0x1C, PATHTYPE = 0x21, BOX = 0x2D, BGNEXTN = 0x30, ENDEXTN = 0x31,
};
// データ型
enum Dt : quint8 {
    NODATA = 0x00, INT2 = 0x02, INT4 = 0x03, REAL8 = 0x05, ASCII = 0x06,
};

void putU16(QByteArray &b, quint16 v)
{
    b.append(char((v >> 8) & 0xFF));
    b.append(char(v & 0xFF));
}
void putI32(QByteArray &b, qint32 v)
{
    const quint32 u = quint32(v);
    b.append(char((u >> 24) & 0xFF));
    b.append(char((u >> 16) & 0xFF));
    b.append(char((u >> 8) & 0xFF));
    b.append(char(u & 0xFF));
}
void putU64(QByteArray &b, quint64 v)
{
    for (int i = 7; i >= 0; --i) b.append(char((v >> (i * 8)) & 0xFF));
}

// レコード 1 個を書く (長さはヘッダ 4B を含む)
void putRecord(QByteArray &out, quint8 rec, quint8 dt, const QByteArray &data)
{
    // GDSII のレコードは偶数長。奇数なら 0 で詰める (ASCII で起きる)
    QByteArray d = data;
    if (d.size() % 2) d.append('\0');
    putU16(out, quint16(d.size() + 4));
    out.append(char(rec));
    out.append(char(dt));
    out.append(d);
}

void putAscii(QByteArray &out, quint8 rec, const QString &s)
{
    putRecord(out, rec, ASCII, s.toLatin1());
}

quint16 getU16(const QByteArray &b, int off)
{
    return quint16((quint8(b[off]) << 8) | quint8(b[off + 1]));
}
qint32 getI32(const QByteArray &b, int off)
{
    const quint32 u = (quint32(quint8(b[off])) << 24)
                    | (quint32(quint8(b[off + 1])) << 16)
                    | (quint32(quint8(b[off + 2])) << 8)
                    |  quint32(quint8(b[off + 3]));
    return qint32(u);
}
quint64 getU64(const QByteArray &b, int off)
{
    quint64 v = 0;
    for (int i = 0; i < 8; ++i) v = (v << 8) | quint8(b[off + i]);
    return v;
}

} // namespace

// ── REAL8 (excess-64 / 基数 16) ─────────────────────────────────────────────
// 値 = (-1)^s · (仮数 / 2^56) · 16^(指数 − 64)
// 仮数は正規化されて 1/16 <= 仮数/2^56 < 1 になる。
quint64 toReal8(double v)
{
    if (v == 0.0) return 0;
    const bool neg = (v < 0.0);
    double a = std::fabs(v);

    // 16^(e-64) で割って仮数を [1/16, 1) に収める
    int e = 64;
    while (a >= 1.0)      { a /= 16.0; ++e; }
    while (a < 1.0 / 16.0) { a *= 16.0; --e; }
    if (e < 0) e = 0;
    if (e > 127) e = 127;

    // 仮数を 56 bit へ。丸めで 1.0 に達したら桁上げする
    quint64 mant = quint64(std::llround(a * 72057594037927936.0));   // 2^56
    if (mant >> 56) { mant >>= 4; ++e; }

    quint64 bits = quint64(neg ? 0x80 : 0x00) | quint64(e & 0x7F);
    bits <<= 56;
    bits |= (mant & 0x00FFFFFFFFFFFFFFULL);
    return bits;
}

double fromReal8(quint64 bits)
{
    const bool neg = (bits >> 63) & 1;
    const int  e   = int((bits >> 56) & 0x7F);
    const quint64 mant = bits & 0x00FFFFFFFFFFFFFFULL;
    if (mant == 0) return 0.0;
    const double m = double(mant) / 72057594037927936.0;   // / 2^56
    const double v = m * std::pow(16.0, double(e - 64));
    return neg ? -v : v;
}

// ── 書き出し ───────────────────────────────────────────────────────────────
QByteArray serialize(const GdsLibrary &lib)
{
    QByteArray out;
    // HEADER: バージョン 600 (= GDSII 6.0)。広く受け付けられる値。
    QByteArray ver;
    putU16(ver, 600);
    putRecord(out, HEADER, INT2, ver);

    // BGNLIB / BGNSTR は 12 個の INT2 (最終更新・最終アクセス日時)。
    // 再現性のため 0 で埋める (同じ入力 → 同じバイト列)。
    QByteArray zeros12(24, '\0');
    putRecord(out, BGNLIB, INT2, zeros12);
    putAscii(out, LIBNAME, lib.name);

    QByteArray units;
    putU64(units, toReal8(lib.userUnit));
    putU64(units, toReal8(lib.dbUnit_m));
    putRecord(out, UNITS, REAL8, units);

    const double db = (lib.dbUnit_m > 0.0) ? lib.dbUnit_m : 1e-9;
    for (const GdsStructure &st : lib.structures) {
        putRecord(out, BGNSTR, INT2, zeros12);
        putAscii(out, STRNAME, st.name);
        for (const GdsPolygon &p : st.polygons) {
            if (p.x_m.size() < 3 || p.x_m.size() != p.y_m.size()) continue;
            putRecord(out, BOUNDARY, NODATA, QByteArray());
            QByteArray lay;  putU16(lay, quint16(p.layer));
            putRecord(out, LAYER, INT2, lay);
            QByteArray dtp;  putU16(dtp, quint16(p.datatype));
            putRecord(out, DATATYPE, INT2, dtp);

            QByteArray xy;
            const int n = p.x_m.size();
            for (int i = 0; i < n; ++i) {
                putI32(xy, qint32(std::llround(p.x_m[i] / db)));
                putI32(xy, qint32(std::llround(p.y_m[i] / db)));
            }
            // BOUNDARY は閉じている必要がある — 末尾が始点でなければ足す
            if (p.x_m.first() != p.x_m.last()
                || p.y_m.first() != p.y_m.last()) {
                putI32(xy, qint32(std::llround(p.x_m.first() / db)));
                putI32(xy, qint32(std::llround(p.y_m.first() / db)));
            }
            putRecord(out, XY, INT4, xy);
            putRecord(out, ENDEL, NODATA, QByteArray());
        }
        putRecord(out, ENDSTR, NODATA, QByteArray());
    }
    putRecord(out, ENDLIB, NODATA, QByteArray());
    return out;
}

bool save(const QString &path, const GdsLibrary &lib, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly)) {
        if (err) *err = QStringLiteral("cannot write %1: %2")
                            .arg(path, f.errorString());
        return false;
    }
    const QByteArray b = serialize(lib);
    if (f.write(b) != b.size()) {
        if (err) *err = QStringLiteral("short write to %1").arg(path);
        return false;
    }
    return true;
}

// ── 読み込み ───────────────────────────────────────────────────────────────
bool parse(const QByteArray &bytes, GdsLibrary &lib, QString *err)
{
    lib = GdsLibrary();
    int off = 0;
    bool sawHeader = false, sawEndlib = false;
    GdsStructure cur;
    bool inStruct = false;
    // 読んでいる途中の要素
    enum class El { None, Boundary, Path, Ref, Skip } el = El::None;
    GdsPolygon poly;                 // 多角形の輪郭 / パスの中心線 / 参照の座標
    GdsRef ref;
    double width = 0, extB = 0, extE = 0;
    int pathType = 0;
    const auto db = [&lib] { return lib.dbUnit_m > 0.0 ? lib.dbUnit_m : 1e-9; };
    auto begin = [&](El e) {
        el = e;
        poly = GdsPolygon();
        ref = GdsRef();
        width = extB = extE = 0;
        pathType = 0;
    };

    while (off + 4 <= bytes.size()) {
        const int len = int(getU16(bytes, off));
        if (len < 4 || off + len > bytes.size()) {
            if (err) *err = QStringLiteral("truncated record at byte %1")
                                .arg(off);
            return false;
        }
        const quint8 rec = quint8(bytes[off + 2]);
        const int dataOff = off + 4, dataLen = len - 4;

        switch (rec) {
        case HEADER: sawHeader = true; break;
        case LIBNAME:
            lib.name = QString::fromLatin1(bytes.mid(dataOff, dataLen))
                           .remove(QLatin1Char('\0'));
            break;
        case UNITS:
            if (dataLen >= 16) {
                lib.userUnit = fromReal8(getU64(bytes, dataOff));
                lib.dbUnit_m = fromReal8(getU64(bytes, dataOff + 8));
            }
            break;
        case BGNSTR:
            cur = GdsStructure();
            inStruct = true;
            break;
        case STRNAME:
            cur.name = QString::fromLatin1(bytes.mid(dataOff, dataLen))
                           .remove(QLatin1Char('\0'));
            break;
        case ENDSTR:
            // $$$CONTEXT_INFO$$$ は KLayout が PCell の設定を控える内部用のセル。
            // 全セルを参照するので、残すと最上位と取り違えて図形が重複する
            if (inStruct && cur.name != QLatin1String("$$$CONTEXT_INFO$$$"))
                lib.structures.push_back(cur);
            inStruct = false;
            break;
        case BOUNDARY: begin(El::Boundary); break;
        case PATH:     begin(El::Path); break;
        case SREF:
        case AREF:     begin(El::Ref); break;
        case TEXT:
        case BOX:
        case NODE:     begin(El::Skip); ++lib.skipped; break;
        case SNAME:
            ref.name = QString::fromLatin1(bytes.mid(dataOff, dataLen))
                           .remove(QLatin1Char('\0'));
            break;
        case STRANS:
            if (dataLen >= 2) ref.mirror = (getU16(bytes, dataOff) & 0x8000) != 0;
            break;
        case MAG:
            if (dataLen >= 8) ref.mag = fromReal8(getU64(bytes, dataOff));
            break;
        case ANGLE:
            if (dataLen >= 8) ref.angle_deg = fromReal8(getU64(bytes, dataOff));
            break;
        case COLROW:
            if (dataLen >= 4) {
                ref.cols = qMax(1, int(qint16(getU16(bytes, dataOff))));
                ref.rows = qMax(1, int(qint16(getU16(bytes, dataOff + 2))));
            }
            break;
        case WIDTH:        // 負は「拡大の影響を受けない幅」
            if (dataLen >= 4) width = std::fabs(getI32(bytes, dataOff) * db());
            break;
        case PATHTYPE:
            if (dataLen >= 2) pathType = int(qint16(getU16(bytes, dataOff)));
            break;
        case BGNEXTN:
            if (dataLen >= 4) extB = getI32(bytes, dataOff) * db();
            break;
        case ENDEXTN:
            if (dataLen >= 4) extE = getI32(bytes, dataOff) * db();
            break;
        case LAYER:
            if (dataLen >= 2)
                poly.layer = int(qint16(getU16(bytes, dataOff)));
            break;
        case DATATYPE:
            if (dataLen >= 2)
                poly.datatype = int(qint16(getU16(bytes, dataOff)));
            break;
        case XY:
            for (int i = 0; i + 8 <= dataLen; i += 8) {
                poly.x_m.push_back(getI32(bytes, dataOff + i) * db());
                poly.y_m.push_back(getI32(bytes, dataOff + i + 4) * db());
            }
            break;
        case ENDEL:
            if (el == El::Boundary) {
                if (poly.x_m.size() >= 3) cur.polygons.push_back(poly);
            } else if (el == El::Path) {
                QVector<QPointF> line;
                for (int i = 0; i < poly.x_m.size(); ++i)
                    line << QPointF(poly.x_m[i], poly.y_m[i]);
                const StrokeCap cap = pathType == 1 ? StrokeCap::Round
                                    : pathType == 2 ? StrokeCap::Square
                                                    : StrokeCap::Flat;
                const bool ext = pathType == 4;
                const QVector<QPointF> o = strokePath(line, 0.5 * width, cap,
                                                      ext ? extB : 0.0,
                                                      ext ? extE : 0.0);
                poly.x_m.clear();
                poly.y_m.clear();
                for (const QPointF &q : o) {
                    poly.x_m << q.x();
                    poly.y_m << q.y();
                }
                if (o.size() >= 3) cur.polygons.push_back(poly);
                else ++lib.skipped;             // 幅 0 の線など
            } else if (el == El::Ref && !poly.x_m.isEmpty()) {
                ref.x_m = poly.x_m[0];
                ref.y_m = poly.y_m[0];
                if (poly.x_m.size() >= 3) {     // AREF: 原点, 列の端, 行の端
                    ref.colX_m = (poly.x_m[1] - ref.x_m) / ref.cols;
                    ref.colY_m = (poly.y_m[1] - ref.y_m) / ref.cols;
                    ref.rowX_m = (poly.x_m[2] - ref.x_m) / ref.rows;
                    ref.rowY_m = (poly.y_m[2] - ref.y_m) / ref.rows;
                } else {
                    ref.cols = ref.rows = 1;
                }
                cur.refs.push_back(ref);
            }
            el = El::None;
            break;
        case ENDLIB:
            sawEndlib = true;
            break;
        default:
            break;   // ほかのレコード (属性など) は読み飛ばす
        }
        off += len;
        if (sawEndlib) break;
    }

    if (!sawHeader) {
        if (err) *err = QStringLiteral("not a GDSII stream (no HEADER record)");
        lib = GdsLibrary();
        return false;
    }
    return true;
}

// ── 階層の展開 ─────────────────────────────────────────────────────────────
namespace {

constexpr qint64 kMaxPolygons = 500000;   // これを超える展開はしない

// アフィン変換 (a b; c d) + (x, y)
struct Xf {
    double a = 1, b = 0, c = 0, d = 1, x = 0, y = 0;
};

struct Flattener {
    const GdsLibrary &lib;
    QHash<QString, int> index;
    QHash<int, qint64>  counts;      // セルごとの展開後の数 (−1 = 計算中)
    QString error;

    explicit Flattener(const GdsLibrary &l) : lib(l)
    {
        for (int i = 0; i < l.structures.size(); ++i)
            index.insert(l.structures[i].name, i);
    }

    qint64 count(int s)
    {
        const auto it = counts.constFind(s);
        if (it != counts.constEnd()) {
            if (it.value() < 0)
                error = QStringLiteral("cell %1 contains itself")
                            .arg(lib.structures[s].name);
            return qMax<qint64>(0, it.value());
        }
        counts.insert(s, -1);
        qint64 n = lib.structures[s].polygons.size();
        for (const GdsRef &r : lib.structures[s].refs) {
            const int t = index.value(r.name, -1);
            if (t < 0) {
                error = QStringLiteral("cell %1 is not in the file").arg(r.name);
                break;
            }
            n = qMin<qint64>(n + count(t) * r.cols * r.rows, qint64(1) << 40);
            if (!error.isEmpty()) break;
        }
        counts.insert(s, n);
        return n;
    }

    void emitCell(int s, const Xf &m, QVector<GdsPolygon> &out) const
    {
        for (const GdsPolygon &p : lib.structures[s].polygons) {
            GdsPolygon q = p;
            for (int i = 0; i < p.x_m.size(); ++i) {
                q.x_m[i] = m.a * p.x_m[i] + m.b * p.y_m[i] + m.x;
                q.y_m[i] = m.c * p.x_m[i] + m.d * p.y_m[i] + m.y;
            }
            out.push_back(q);
        }
        for (const GdsRef &r : lib.structures[s].refs) {
            // 90° の倍数は誤差なしで回す (軸に平行な辺を平行のまま保つ)
            double co, si;
            const double k = r.angle_deg / 90.0;
            if (std::fabs(k - std::round(k)) < 1e-9) {
                const int q = ((int(std::llround(k)) % 4) + 4) % 4;
                co = q == 0 ? 1 : q == 2 ? -1 : 0;
                si = q == 1 ? 1 : q == 3 ? -1 : 0;
            } else {
                const double t = r.angle_deg * 3.14159265358979323846 / 180.0;
                co = std::cos(t);
                si = std::sin(t);
            }
            const double f = r.mirror ? -1.0 : 1.0;
            const double a = r.mag * co, b = -r.mag * si * f;
            const double c = r.mag * si, d = r.mag * co * f;
            const int t = index.value(r.name);
            for (int j = 0; j < r.rows; ++j)
                for (int i = 0; i < r.cols; ++i) {
                    const double x = r.x_m + i * r.colX_m + j * r.rowX_m;
                    const double y = r.y_m + i * r.colY_m + j * r.rowY_m;
                    Xf n;
                    n.a = m.a * a + m.b * c;
                    n.b = m.a * b + m.b * d;
                    n.c = m.c * a + m.d * c;
                    n.d = m.c * b + m.d * d;
                    n.x = m.a * x + m.b * y + m.x;
                    n.y = m.c * x + m.d * y + m.y;
                    emitCell(t, n, out);
                }
        }
    }
};

} // namespace

QStringList topCells(const GdsLibrary &lib)
{
    QSet<QString> used;
    for (const GdsStructure &s : lib.structures)
        for (const GdsRef &r : s.refs) used.insert(r.name);
    QStringList out;
    for (const GdsStructure &s : lib.structures)
        if (!used.contains(s.name)) out << s.name;
    return out;
}

QVector<GdsPolygon> flatten(const GdsLibrary &lib, const QString &top,
                            QString *usedTop, QString *err)
{
    QVector<GdsPolygon> out;
    if (lib.structures.isEmpty()) return out;
    Flattener f(lib);
    int s = top.isEmpty() ? -1 : f.index.value(top, -1);
    if (s < 0) {
        qint64 best = -1;
        for (const QString &name : topCells(lib)) {
            const int i = f.index.value(name);
            const qint64 n = f.count(i);
            if (n > best) { best = n; s = i; }
        }
        if (s < 0) s = 0;            // 全部が互いに参照し合っている (下で閉路)
    }
    const qint64 n = f.count(s);
    if (f.error.isEmpty() && n > kMaxPolygons)
        f.error = QStringLiteral("cell %1 expands to %2 polygons (limit %3)")
                      .arg(lib.structures[s].name).arg(n).arg(kMaxPolygons);
    if (!f.error.isEmpty()) {
        if (err) *err = f.error;
        return out;
    }
    if (usedTop) *usedTop = lib.structures[s].name;
    out.reserve(int(n));
    f.emitCell(s, Xf(), out);
    return out;
}

bool load(const QString &path, GdsLibrary &lib, QString *err)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        if (err) *err = QStringLiteral("cannot open %1: %2")
                            .arg(path, f.errorString());
        return false;
    }
    return parse(f.readAll(), lib, err);
}

} // namespace GdsIO
} // namespace ofd
