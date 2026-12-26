// SpiceDeck.cpp — 利用者の回路に PEEC の等価回路を挿し、ngspice の入力を作る (実装)
#include "SpiceDeck.h"

#include "SpiceNetlist.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QSet>

namespace ofd {
namespace SpiceDeckIO {

namespace {

const QRegularExpression &spaces()
{
    static const QRegularExpression re(QStringLiteral("\\s+"));
    return re;
}

QStringList splitLines(const QString &text)
{
    static const QRegularExpression re(QStringLiteral("\r\n|\n|\r"));
    return text.split(re);
}

// 続き行 (+) をつないだ行。先頭はタイトル、コメント行は落とす
QStringList logicalLines(const QString &text)
{
    QStringList out;
    const QStringList raw = splitLines(text);
    out << raw.value(0).trimmed();
    for (int i = 1; i < raw.size(); ++i) {
        const QString t = raw[i].trimmed();
        if (t.isEmpty() || t.startsWith('*')) continue;
        if (t.startsWith('+') && out.size() > 1)
            out.last() += QLatin1Char(' ') + t.mid(1).trimmed();
        else
            out << t;
    }
    return out;
}

QString cardOf(const QString &line)
{
    return line.section(spaces(), 0, 0).toLower();
}

bool isInclude(const QString &card)
{
    // ngspice は前方一致で読む (.incl も .include"x" も読み込みになる)
    return card.startsWith(QLatin1String(".inc")) || card.startsWith(QLatin1String(".lib"));
}

// .include <file> / .lib <file> <区画>。ライブラリの区画の見出し (.lib <区画>) は空
QString includePath(const QString &line, const QString &baseDir, QString *rest)
{
    static const QRegularExpression re(
        QStringLiteral("^\\S+\\s+(?:\"([^\"]*)\"|'([^']*)'|(\\S+))\\s*(.*)$"));
    const auto m = re.match(line);
    if (!m.hasMatch()) return QString();
    const QString p = m.captured(1) + m.captured(2) + m.captured(3);
    if (rest) *rest = m.captured(4);
    if (cardOf(line) == QLatin1String(".lib") && m.captured(4).isEmpty()
        && !QFileInfo::exists(QDir(baseDir).absoluteFilePath(p)))
        return QString();
    return QDir::cleanPath(QDir(baseDir).absoluteFilePath(p));
}

bool runsCommand(const QString &trimmed)
{
    return trimmed.startsWith(QLatin1String("*#"))
           || trimmed.startsWith(QLatin1String("*ng_script"), Qt::CaseInsensitive)
           || trimmed.startsWith(QLatin1String(".control"), Qt::CaseInsensitive)
           // XSPICE の d_process は外部プログラムを起動する
           || trimmed.contains(QLatin1String("d_process"), Qt::CaseInsensitive);
}

// 読み込むファイルを (入れ子も) 調べる。空 = 問題なし
QString checkIncluded(const QString &path, QSet<QString> &seen)
{
    if (seen.contains(path)) return QString();
    seen.insert(path);
    if (seen.size() > 200) return QStringLiteral("読み込むファイルが多すぎます");
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QStringLiteral("読み込むファイルを開けません: %1").arg(QDir::toNativeSeparators(path));
    for (const QString &raw : splitLines(QString::fromUtf8(f.readAll()))) {
        const QString t = raw.trimmed();
        if (runsCommand(t))
            return QStringLiteral("%1 には ngspice のコマンドが含まれています (%2)。外部の"
                                  "プログラムを起動できるため実行しません")
                .arg(QDir::toNativeSeparators(path), t.left(40));
        if (isInclude(cardOf(t))) {
            const QString p = includePath(t, QFileInfo(path).absolutePath(), nullptr);
            // .lib <区画> (中身の見出し) だけは、読むファイルが無くてよい
            if (p.isEmpty() && (cardOf(t) != QLatin1String(".lib")
                                || t.split(spaces()).size() != 2))
                return QStringLiteral("%1 の読み込みの指定を解釈できません: %2")
                    .arg(QDir::toNativeSeparators(path), t.left(60));
            const QString why = p.isEmpty() ? QString() : checkIncluded(p, seen);
            if (!why.isEmpty()) return why;
        }
    }
    return QString();
}

// 節点名として .control の中へ書いてよいか (空白・括弧・引用符・; などを通さない)
bool safeNode(const QString &n)
{
    static const QRegularExpression re(QStringLiteral("^[A-Za-z0-9_./+\\-#:]+$"));
    return re.match(n).hasMatch();
}

int terminalCount(QChar type)
{
    switch (type.toUpper().unicode()) {
        case 'R': case 'L': case 'C': case 'V': case 'I': case 'D': case 'B':
        case 'F': case 'H': return 2;
        case 'Q': case 'J': case 'Z': return 3;
        case 'M': case 'E': case 'G': case 'S': case 'T': case 'O': return 4;
        default: return 0;
    }
}

} // namespace

SpiceCircuitInfo inspect(const QString &netlist)
{
    SpiceCircuitInfo out;
    out.cards.tran = out.cards.ac = false;
    const QStringList lines = logicalLines(netlist);
    int depth = 0;
    bool control = false;
    QSet<QString> seen{ QStringLiteral("0"), QStringLiteral("gnd") };
    for (int i = 1; i < lines.size(); ++i) {
        const QStringList t = lines[i].section(QLatin1Char(';'), 0, 0)
                                  .split(spaces(), Qt::SkipEmptyParts);
        if (t.isEmpty()) continue;
        const QString c = t[0].toLower();
        if (c == QLatin1String(".end")) break;
        if (c == QLatin1String(".control")) control = true;
        if (c == QLatin1String(".endc")) control = false;
        if (control) continue;
        if (c == QLatin1String(".subckt")) ++depth;
        if (c == QLatin1String(".ends")) depth = qMax(0, depth - 1);
        if (c == QLatin1String(".tran") && t.size() > 2) {
            out.cards.tran = true;
            out.cards.tstep = t[1];
            out.cards.tstop = t[2];
        }
        if (c == QLatin1String(".ac") && t.size() > 4 && t[1].toLower() == QLatin1String("dec")) {
            out.cards.ac = true;
            out.cards.acPoints = t[2];
            out.cards.f0 = t[3];
            out.cards.f1 = t[4];
        }
        if (depth > 0 || c.startsWith('.')) continue;
        int n = terminalCount(t[0][0]);
        if (t[0][0].toUpper() == QChar('X')) {     // X 名 節点… 部品名 [引数=値…]
            n = 0;
            for (int k = 1; k < t.size() && !t[k].contains('=')
                            && t[k].compare(QLatin1String("params:"), Qt::CaseInsensitive); ++k) ++n;
            --n;
        }
        for (int k = 1; k <= n && k < t.size(); ++k)
            if (!seen.contains(t[k].toLower())) {
                seen.insert(t[k].toLower());
                out.nodes << t[k];
            }
    }
    return out;
}

PeecCircuit parsePeec(const QString &peecCir)
{
    PeecCircuit out;
    static const QRegularExpression port(QStringLiteral("^\\* port \\d+ : (\\S+) (\\S+)"));
    for (const QString &line : splitLines(peecCir)) {
        const auto m = port.match(line);
        if (m.hasMatch()) out.ports.push_back({ m.captured(1), m.captured(2) });
        if (line.startsWith(QLatin1String("* reference node 0 =")))
            out.floating = line.contains(QLatin1String("circuit ground"));
        if (line.isEmpty() || line.startsWith('*') || line.startsWith('.')) continue;
        out.body += line + QLatin1Char('\n');
    }
    return out;
}

SpiceDeck build(const QString &netlist, const QString &baseDir, const PeecCircuit &peec,
                const QVector<SpiceConnection> &connections, PeecInsert insert,
                const SpiceRunOptions &opts, const QString &out)
{
    SpiceDeck d;
    auto fail = [&](const QString &why) { d.text.clear(); d.reason = why; return d; };

    // ── 解析の値 ──
    if (!opts.tran && !opts.ac) return fail(QStringLiteral("解析が選ばれていません"));
    auto positive = [](const QString &s, double *v) {
        static const QRegularExpression word(QStringLiteral("^[A-Za-z0-9.+\\-]+$"));
        return word.match(s).hasMatch() && SpiceIO::parseValue(s, v) && *v > 0;
    };
    double a = 0, b = 0, n = 0;
    if (opts.tran) {
        if (!positive(opts.tstep, &a) || !positive(opts.tstop, &b) || a >= b)
            return fail(QStringLiteral("過渡解析の刻みと終了時刻を確かめてください"));
        if (b / a > 2e6) return fail(QStringLiteral("過渡解析の点が多すぎます (200 万点まで)"));
    }
    if (opts.ac && (!positive(opts.acPoints, &n) || !positive(opts.f0, &a)
                    || !positive(opts.f1, &b) || a >= b || n > 10000))
        return fail(QStringLiteral("AC 解析の点数と周波数範囲を確かめてください"));

    // ── 利用者の回路 ──
    const SpiceCircuitInfo info = inspect(netlist);
    if (info.nodes.isEmpty()) return fail(QStringLiteral("ネットリストに素子がありません"));
    auto known = [&](const QString &q) {
        return q == QLatin1String("0") || !q.compare(QLatin1String("gnd"), Qt::CaseInsensitive)
               || info.nodes.contains(q, Qt::CaseInsensitive);
    };
    QStringList vectors;
    for (const QString &q : opts.probes) {
        if (!safeNode(q)) return fail(QStringLiteral("節点名に使えない文字があります: %1").arg(q));
        if (!known(q)) return fail(QStringLiteral("回路に無い節点です: %1").arg(q));
        vectors << QStringLiteral("v(%1)").arg(q);
    }
    if (vectors.isEmpty()) return fail(QStringLiteral("電圧を見る節点を書いてください"));

    static const QSet<QString> analyses{
        ".tran", ".ac", ".dc", ".op", ".noise", ".tf", ".pz", ".sens", ".disto", ".sp",
        ".print", ".plot", ".probe", ".save", ".four", ".meas", ".measure", ".backanno" };
    const QStringList lines = splitLines(netlist);
    d.text = QStringLiteral("OpenFDTD-X: %1\n").arg(lines.value(0).trimmed());
    bool control = false, dropped = false, hadCommands = false;
    for (int i = 1; i < lines.size(); ++i) {
        const QString t = lines[i].trimmed();
        const QString c = cardOf(t);
        if (control) {
            if (c == QLatin1String(".endc")) control = false;
            continue;
        }
        if (c == QLatin1String(".end")) break;
        if (runsCommand(t)) {
            if (t.contains(QLatin1String("d_process"), Qt::CaseInsensitive))
                return fail(QStringLiteral("d_process (外部プログラムの起動) を含む回路は実行しません"));
            hadCommands = true;
            control = c == QLatin1String(".control");
            continue;
        }
        if (t.isEmpty() || t.startsWith('*')) continue;
        if (t.startsWith('+')) {
            if (!dropped) d.text += t + QLatin1Char('\n');
            continue;
        }
        dropped = analyses.contains(c);
        if (dropped) continue;                 // 解析の指定は画面の値を使う
        if (isInclude(c)) {
            QString rest;
            const QString p = includePath(t, baseDir, &rest);
            if (p.isEmpty()) return fail(QStringLiteral("読み込むファイルが見つかりません: %1").arg(t));
            QSet<QString> seen;
            const QString why = checkIncluded(p, seen);
            if (!why.isEmpty()) return fail(why);
            d.text += QStringLiteral("%1 \"%2\" %3\n").arg(c, p, rest).trimmed() + QLatin1Char('\n');
            continue;
        }
        d.text += t + QLatin1Char('\n');
    }
    if (hadCommands)
        d.warnings << QStringLiteral("ネットリストの中の ngspice コマンド (.control など) は"
                                     "取り除きました");

    // ── 等価回路 ──
    if (insert != PeecInsert::None) {
        if (!peec.valid()) return fail(QStringLiteral("抽出した等価回路がありません"));
        QString pins, outer, ideal;
        int used = 0;
        for (int i = 0; i < peec.ports.size(); ++i) {
            const SpiceConnection q = connections.value(i);
            const bool none = q.first.isEmpty() && q.second.isEmpty();
            for (const QString &s : { q.first, q.second }) {
                if (none) continue;
                if (s.isEmpty())
                    return fail(QStringLiteral("ポート %1 は両方の端子をつないでください").arg(i + 1));
                if (!safeNode(s))
                    return fail(QStringLiteral("節点名に使えない文字があります: %1").arg(s));
                if (!known(s))
                    return fail(QStringLiteral("回路に無い節点です: %1").arg(s));
            }
            if (!none && !q.first.compare(q.second, Qt::CaseInsensitive))
                return fail(QStringLiteral("ポート %1 の 2 端子が同じ節点です").arg(i + 1));
            used += !none;
            // ポートどうしが導体の同じ節点を使うことがあるので、端子は 1 µΩ で引き出す
            pins += QStringLiteral(" p%1 m%1").arg(i + 1);
            outer += none ? QStringLiteral(" ofdx_nc%1p ofdx_nc%1m").arg(i + 1)
                          : QStringLiteral(" %1 %2").arg(q.first, q.second);
            if (!none)
                ideal += QStringLiteral("ROFDXIDEAL%1 %2 %3 1e-6\n").arg(i + 1).arg(q.first, q.second);
        }
        if (!used) return fail(QStringLiteral("等価回路のポートがどこにもつながっていません"));
        if (insert == PeecInsert::Ideal) {
            d.text += ideal;
        } else {
            // 容量を含まない等価回路の節点 0 はただの番号なので、回路の接地とつながない
            auto local = [&](const QString &s) {
                return s == QLatin1String("0") && peec.floating ? QStringLiteral("OFDXREF") : s;
            };
            QString body;
            for (const QString &line : peec.body.split('\n', Qt::SkipEmptyParts)) {
                QStringList t = line.split(QLatin1Char(' '), Qt::SkipEmptyParts);
                const int k = terminalCount(line[0]);
                for (int j = 1; j <= k && j < t.size(); ++j) t[j] = local(t[j]);
                body += t.join(QLatin1Char(' ')) + QLatin1Char('\n');
            }
            for (int i = 0; i < peec.ports.size(); ++i)
                body += QStringLiteral("ROFDXP%1 p%1 %2 1e-6\nROFDXM%1 m%1 %3 1e-6\n")
                            .arg(i + 1).arg(local(peec.ports[i].first), local(peec.ports[i].second));
            d.text += QStringLiteral(".subckt OFDX_PEEC%1\n%2.ends\nXOFDX_PEEC%3 OFDX_PEEC\n")
                          .arg(pins, body, outer);
        }
    }
    // つながっていない導体があっても直流動作点を決められるようにする
    d.text += QStringLiteral(".options rshunt=1e12\n.control\nset wr_singlescale\nset numdgt=12\n");
    const QString v = vectors.join(QLatin1Char(' '));
    if (opts.tran)
        d.text += QStringLiteral("tran %1 %2 0 %1\nwrdata %3_tran.dat %4\n")
                      .arg(opts.tstep, opts.tstop, out, v);
    if (opts.ac)
        d.text += QStringLiteral("ac dec %1 %2 %3\nwrdata %4_ac.dat %5\n")
                      .arg(opts.acPoints, opts.f0, opts.f1, out, v);
    d.text += QStringLiteral("quit\n.endc\n.end\n");
    return d;
}

QVector<QVector<double>> readTable(const QString &text, int columns)
{
    QVector<QVector<double>> out;
    for (const QString &line : splitLines(text)) {
        const QStringList t = line.split(spaces(), Qt::SkipEmptyParts);
        if (t.size() != columns) continue;
        QVector<double> row;
        bool ok = true;
        for (const QString &s : t) {
            bool one = false;
            row << s.toDouble(&one);
            ok = ok && one;
        }
        if (ok) out << row;
    }
    return out;
}

} // namespace SpiceDeckIO
} // namespace ofd
