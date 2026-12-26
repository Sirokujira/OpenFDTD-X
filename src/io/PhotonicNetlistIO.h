// PhotonicNetlistIO.h — 光回路のネットリストの読み手
//
//   - gdsfactory のネットリスト (YAML / JSON): instances + nets
//     (旧版の connections / routes も読む) と ports
//   - SiEPIC-Tools / INTERCONNECT の SPICE 形式 (.spi): .subckt の中の素子行
//     「名前 ネット… 型 key=value…」。端子名が無いので番号で表す
//
// 出力は SchematicTab の表 (From / To) と同じ行。ファイルの接続には向きが
// 無いので、外部端子の 1 つを入力とみなして光が進む向きに並べる。
#pragma once
#include <QString>
#include <QStringList>
#include <QVariant>
#include <QVector>

#include "../core/Project.h"

namespace ofd {

struct PhotonicNetlist {
    QVector<PhotonicNetRow> rows;
    QString     cell;             // 読んだ回路の名前 (無ければ空)
    QString     input;            // 入力とみなした外部端子 (無ければ空)
    int         instances = 0;
    QStringList warnings;         // 利用者向け
};

namespace PhotonicNetlistIO {
bool load(const QString &path, PhotonicNetlist &out, QString *err = nullptr);
bool parse(const QByteArray &text, PhotonicNetlist &out, QString *err = nullptr);

// YAML のうちネットリストに現れる範囲 (入れ子の対応・並び、{} / [] の
// 短縮形、引用符、注釈)。読めない書き方は false (推測で読まない)
bool parseYaml(const QByteArray &text, QVariant &out, QString *err = nullptr);
} // namespace PhotonicNetlistIO

} // namespace ofd
