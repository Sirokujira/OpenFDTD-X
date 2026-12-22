// CadConverter.cpp — 仕様は CadConverter.h
#include "CadConverter.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QHash>
#include <QStandardPaths>

using namespace ofd;

QStringList CadConverter::extensions()
{
    return { QStringLiteral("step"), QStringLiteral("stp"), QStringLiteral("iges"),
             QStringLiteral("igs"), QStringLiteral("brep"), QStringLiteral("brp") };
}

bool CadConverter::isCadFile(const QString &path)
{
    return extensions().contains(QFileInfo(path).suffix().toLower());
}

QString CadConverter::toolPath()
{
    const QString env = qEnvironmentVariable("OFDX_STEP2MESH");
    // 指定があるのに実体が無いときに別の版を黙って使わない
    if (!env.isEmpty()) return QFileInfo(env).isFile() ? env : QString();

    QString exe = QStringLiteral("ofdx_step2mesh");
#ifdef Q_OS_WIN
    exe += QStringLiteral(".exe");
#endif
    const QString app = QCoreApplication::applicationDirPath();
    // 最後は macOS の .app バンドルの隣 (ビルドディレクトリ)
    for (const QString &d : { app, app + QStringLiteral("/kernel"),
                              app + QStringLiteral("/../../..") }) {
        const QFileInfo fi(QDir(d).filePath(exe));
        if (fi.isFile()) return fi.canonicalFilePath();
    }
    return QStandardPaths::findExecutable(exe);
}

QStringList CadConverter::arguments(const QString &in, const QString &outObj,
                                    const CadConvertOptions &opt)
{
    QStringList a{ QStringLiteral("--in"), in, QStringLiteral("--out"), outObj,
                   QStringLiteral("--deflection"),
                   QString::number(opt.deflectionMm, 'g', 12),
                   QStringLiteral("--angle"), QString::number(opt.angleDeg, 'g', 12) };
    if (!opt.parallel) a << QStringLiteral("--no-parallel");
    return a;
}

CadReport CadConverter::parseReport(const QByteArray &out)
{
    QHash<QByteArray, QByteArray> kv;
    QHash<QString, QRgb> colors;
    for (const QByteArray &raw : out.split('\n')) {
        const QByteArray line = raw.trimmed();
        const int eq = line.indexOf('=');
        if (!line.startsWith("ofdx:") || eq < 0) continue;
        const QByteArray key = line.mid(5, eq - 5), val = line.mid(eq + 1);
        if (key != "color") {
            kv.insert(key, val);
            continue;
        }
        // "#RRGGBB 部品名" — 部品の数だけ並ぶ
        bool hex = false;
        const uint rgb = val.mid(1, 6).toUInt(&hex, 16);
        if (hex && val.size() > 8 && val[0] == '#' && val[7] == ' ')
            colors.insert(QString::fromUtf8(val.mid(8)), 0xff000000u | rgb);
    }
    CadReport r;
    if (kv.value("format") != "1") return r;      // 版が違う / 途中で落ちた
    bool ok[5] = { false, false, false, false, false };
    r.unit        = QString::fromUtf8(kv.value("unit"));
    r.solids      = kv.value("solids").toInt(&ok[0]);
    r.surfaces    = kv.value("surfaces").toInt(&ok[1]);
    r.triangles   = kv.value("triangles").toInt(&ok[2]);
    r.failedFaces = kv.value("failed_faces").toInt(&ok[3]);
    r.volumeM3    = kv.value("volume_m3").toDouble(&ok[4]);
    r.colors = colors;
    r.valid = ok[0] && ok[1] && ok[2] && ok[3] && ok[4];
    return r;
}
