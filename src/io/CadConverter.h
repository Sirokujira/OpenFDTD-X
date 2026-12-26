// CadConverter.h — STEP / IGES / BREP を外部ツール ofdx_step2mesh で OBJ に
// 変換するときの引数づくり・報告の読み取り・ツールの探索。
//
// GUI は CAD カーネル (OpenCASCADE) をリンクしない。変換は別プロセスで行い、
// できた OBJ を MeshImporter が読む (docs/adr/0016-step-import.md)。
// ここはプロセスを起動しない純関数だけを置く (起動は形状タブ)。
#pragma once
#include <QByteArray>
#include <QHash>
#include <QRgb>
#include <QString>
#include <QStringList>

namespace ofd {

struct CadConvertOptions {
    double deflectionMm = 0.01;   // 線形偏差 (弦高) [mm]
    double angleDeg     = 15.0;   // 角度偏差 [°]
    bool   parallel     = true;
};

// ツールの stdout ("ofdx:キー=値") を読んだもの
struct CadReport {
    bool    valid = false;
    QString unit;                 // ファイルの長さの単位 (空 = 不明)
    int     solids = 0;
    int     surfaces = 0;         // ソリッドに属さない「面だけ」の部品
    int     triangles = 0;
    int     failedFaces = 0;      // 三角形化できなかった面 (穴になる)
    QHash<QString, QRgb> colors;  // 部品名 → 色 (色のある部品だけ)
    double  volumeM3 = 0.0;       // 三角形にする前の CAD 形状の体積 [m³]
};

class CadConverter {
public:
    static QStringList extensions();              // 小文字、ドット無し
    static bool isCadFile(const QString &path);   // 拡張子で判定
    // 見つからなければ空。探す順: 環境変数 OFDX_STEP2MESH (実行ファイルの
    // パス) → アプリと同じ場所 → その kernel/ → PATH
    static QString toolPath();
    static QStringList arguments(const QString &in, const QString &outObj,
                                 const CadConvertOptions &opt);
    static CadReport parseReport(const QByteArray &out);
};

} // namespace ofd
