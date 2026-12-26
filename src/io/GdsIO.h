// GdsIO.h — GDSII (Calma Stream Format) の最小限の読み書き。
//
// 外部ライブラリを足さない方針 (CLAUDE.md 規則 5) のため自前で実装する。
// GDSII は公開されたレコード形式なので、必要な部分集合だけなら小さい。
//
// レコード構造:
//   [2B 長さ (ビッグエンディアン、ヘッダ 4B を含む)]
//   [1B レコード型] [1B データ型] [データ …]
//
// 扱うレコード (これで多角形レイアウトは表現できる):
//   HEADER 0x00 / BGNLIB 0x01 / LIBNAME 0x02 / UNITS 0x03 / ENDLIB 0x04
//   BGNSTR 0x05 / STRNAME 0x06 / ENDSTR 0x07
//   BOUNDARY 0x08 / LAYER 0x0D / DATATYPE 0x0E / XY 0x10 / ENDEL 0x11
// 読むだけ (書き出しは多角形のみ):
//   PATH 0x09 (幅と端の形から多角形にする) / SREF 0x0A / AREF 0x0B と
//   SNAME・COLROW・STRANS・MAG・ANGLE (セル参照。flatten() で展開する)
//
// 座標は **データベース単位の整数**。UNITS レコードが
//   [ユーザー単位/データベース単位, データベース単位の meter 値]
// を REAL8 で持つ。既定はレイアウト業界の慣用値 (1 µm ユーザー単位 /
// 1 nm データベース単位 → 1e-3, 1e-9)。
//
// REAL8 は IEEE754 ではなく **excess-64 の 16 進指数形式**:
//   値 = (-1)^s · (仮数 / 2^56) · 16^(指数 − 64)
// ここが GDSII 実装で最も間違えやすいので、selftest で既知のビット列と
// 突き合わせている。
//
// 未対応: TEXT / BOX / NODE。読み飛ばして GdsLibrary::skipped に数える。
#pragma once
#include <QString>
#include <QStringList>
#include <QVector>

namespace ofd {

// 多角形 1 個 (閉じた輪郭)。座標は meter。
struct GdsPolygon {
    int             layer = 0;
    int             datatype = 0;
    QVector<double> x_m, y_m;      // 同じ長さ。最終点 = 始点 (閉じている)
};

// セルの配置 (SREF / AREF)。x 軸での反転 → 拡大 → 回転 → 移動 の順に掛ける
struct GdsRef {
    QString name;
    double  x_m = 0, y_m = 0;
    double  angle_deg = 0, mag = 1;
    bool    mirror = false;
    int     cols = 1, rows = 1;             // AREF の繰り返し (SREF は 1×1)
    double  colX_m = 0, colY_m = 0;         // 列方向の 1 つぶんの移動
    double  rowX_m = 0, rowY_m = 0;         // 行方向
};

// 構造 (セル) 1 個
struct GdsStructure {
    QString             name;
    QVector<GdsPolygon> polygons;
    QVector<GdsRef>     refs;      // 他のセルの配置
};

struct GdsLibrary {
    QString                 name = QStringLiteral("LIB");
    double                  userUnit = 1e-3;   // ユーザー単位 / データベース単位
    double                  dbUnit_m = 1e-9;   // データベース単位の meter 値
    QVector<GdsStructure>   structures;
    int                     skipped = 0;       // 読み飛ばした要素 (TEXT など)

    int polygonCount() const
    {
        int n = 0;
        for (const GdsStructure &s : structures) n += s.polygons.size();
        return n;
    }
};

namespace GdsIO {

// 読み書き。失敗理由は err へ。
bool load(const QString &path, GdsLibrary &lib, QString *err = nullptr);
bool save(const QString &path, const GdsLibrary &lib, QString *err = nullptr);

// バイト列で直接扱う版 (selftest がファイル I/O を挟まずに往復させる)
bool parse(const QByteArray &bytes, GdsLibrary &lib, QString *err = nullptr);
QByteArray serialize(const GdsLibrary &lib);

// どこからも参照されていないセル (最上位セルの候補)
QStringList topCells(const GdsLibrary &lib);

// top 以下の参照をすべて展開した多角形。top が空か見つからなければ、展開後の
// 多角形が最も多い最上位セルを使い、その名前を usedTop へ入れる。
// 閉路・未定義のセル・多角形の数が上限を超える場合は空を返して理由を err へ
QVector<GdsPolygon> flatten(const GdsLibrary &lib, const QString &top = QString(),
                            QString *usedTop = nullptr, QString *err = nullptr);

// GDSII の REAL8 (excess-64 / 基数 16) と double の相互変換。
// 実装で最も間違えやすい箇所なので公開して直接検証する。
quint64 toReal8(double v);
double  fromReal8(quint64 bits);

} // namespace GdsIO
} // namespace ofd
