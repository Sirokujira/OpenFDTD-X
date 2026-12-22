// PcbBoard.h — プリント基板 (KiCad .kicad_pcb / Gerber + ドリル) の中身と、
// FDTD / PEEC の形状 (直方体) への変換。
// PEEC で解くときは形状を経由せず io/PcbPeec が導体の網を直接作る。
//
// 座標は m・y は上向き (どちらの書式もここへ合わせる)。z = 0 は最下層の
// 導体の下面。基板の平面形状は斜め・円を含むので、形状へは GDS と同じ
// 水平スラブ (io/GdsGeometry) で直方体に分ける。
#pragma once
#include <QMap>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <QVector>

#include "GdsIO.h"
#include "../core/Geometry.h"
#include "../core/Material.h"

namespace ofd {

struct PcbCopperLayer {          // 上から順
    QString name;
    double  thick_m = 35e-6;
    double  z0_m = 0, z1_m = 0;
};

struct PcbDielectric {           // 導体層の間 (上から順)
    QString name;
    double  thick_m = 0;
    double  epsr = 4.5, tand = 0.02;
    double  z0_m = 0, z1_m = 0;
};

struct PcbShape {                // 導体の平面形状 1 個
    int        layer = 0;        // copper の添字
    QString    net;              // 空 = 不明
    GdsPolygon poly;
    // 何の形か。Area = ゾーンの塗りなどの面
    enum Kind { Area, Track, Pad, Via } kind = Area;
};

struct PcbTrack {                // 配線の中心線 (弧は 10° 以下の折れ線)
    int              layer = 0;
    QString          net;
    double           width_m = 0;
    QVector<QPointF> pts;
};

struct PcbPad {                  // 部品のパッド (KiCad のみ)
    QString             name;    // "U1.3" (重なれば "U1.3#2")
    QString             net;
    QPointF             at;
    QVector<int>        layers;  // copper の添字
    QVector<GdsPolygon> polys;
};

struct PcbVia {                  // ビア・スルーホールの筒 (中まで導体とみなす)
    double  x_m = 0, y_m = 0, drill_m = 0;
    double  size_m = 0;          // ランドの直径 (0 = 不明・パッドの穴)
    int     top = 0, bottom = 0; // copper の添字
    QString net;
};

struct PcbBoard {
    QVector<PcbCopperLayer>     copper;
    QVector<PcbDielectric>      dielectric;     // copper.size() − 1 個
    QVector<PcbShape>           shapes;
    QVector<PcbVia>             vias;
    QVector<PcbTrack>           tracks;         // 形は shapes にもある
    QVector<PcbPad>             pads;
    QVector<QVector<QPointF>>   outline;        // 外形 (先頭) と切り抜き
    bool                        stackupFromFile = false;
    QStringList                 warnings;       // 読めなかったもの (利用者向け)

    // thick_m から z を決める (層構成を変えたら呼ぶ)
    void layoutStackup();
    double totalThickness() const;
};

struct PcbConvertOptions {
    QStringList nets;                // 空 = すべて
    double      step_m = 1e-4;       // 斜め・曲線を階段にする刻み
    bool        flatCopper = false;  // 導体を厚み 0 の面にする (FDTD 向け)
    bool        dielectric = true;
    bool        vias = true;
    double      freq_Hz = 1e9;       // tanδ → 導電率 の周波数
    int         firstMaterialId = 2; // 足す材料の先頭の番号
};

struct PcbGeometry {
    QVector<Geometry> units;
    QVector<Material> materials;     // firstMaterialId から順に足す
    int  copperBoxes = 0, viaBoxes = 0, dielectricBoxes = 0;
    int  slanted = 0;                // 階段にした形の数
    QString error;                   // 作れない理由 (units は空)
};

PcbGeometry pcbToGeometry(const PcbBoard &b, const PcbConvertOptions &o);

// 線分の集まりを閉じた輪郭につなぐ。余った線分があれば open に数を入れる
QVector<QVector<QPointF>> chainLoops(QVector<QVector<QPointF>> parts,
                                     double tol_m, int *open = nullptr);

namespace KicadPcb {
bool load(const QString &path, PcbBoard &b, QString *err = nullptr);
bool parse(const QByteArray &text, PcbBoard &b, QString *err = nullptr);
} // namespace KicadPcb

namespace GerberIO {
// 1 枚の Gerber (RS-274X / X2) または Excellon ドリルの中身
struct Layer {
    QString  path;
    enum class Role { Unknown, Copper, Outline, Drill, Other } role = Role::Unknown;
    int      copperIndex = 0;        // 1 = 表。裏は大きい番号
    bool     bottom = false;         // 番号の分からない裏面
    QVector<PcbShape> shapes;        // 導体 (layer は使わない)
    QVector<QVector<QPointF>> lines; // 線の中心 (外形用)
    QVector<PcbVia> holes;
    bool     plated = true;          // ドリル: めっきあり
    int      unplatedHoles = 0;
    int      spanTop = 0, spanBottom = 0;   // ドリル: つなぐ層 (1 始まり、0 = 不明)
};
bool parseGerber(const QByteArray &text, Layer &out, QString *err = nullptr);
bool parseDrill(const QByteArray &text, Layer &out, QString *err = nullptr);
// ファイル名から役割を決める (X2 属性が無いとき)
void guessRole(Layer &layer);
// 1 組のファイル → 基板。厚さと誘電率は Gerber に無いので呼び出し側が与える
bool loadSet(const QStringList &paths, double boardThick_m, double copperThick_m,
             double epsr, double tand, PcbBoard &b, QString *err = nullptr);
} // namespace GerberIO

} // namespace ofd
