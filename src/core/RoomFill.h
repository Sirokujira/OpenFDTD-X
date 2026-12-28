// RoomFill.h — 直方体でない室 (.ofdx acoustic.room.fill — ADR-0017)。
//
// 室は .ofd のメッシュ範囲 (直方体) から、「室の一部」に指定した geometry
// (直方体・三角柱) を除いた残り。ここには
//   - 扇形・切妻・片流れ・隅切りの室を作る埋め草の計算 (室の形の入力補助)
//   - 点が埋め草の中にあるかの判定 (起動前の点検)
// を置く。GUI (Widgets) に依存しない純関数。
#pragma once
#include <QVector>
#include "Geometry.h"

namespace ofd {

class Project;

namespace roomfill {

enum class Shape { Fan, Gable, Shed, CornerCut };

struct Spec {
    Shape  shape = Shape::Fan;
    int    axis = 0;       // 0 = X / 1 = Y。扇形 = 奥行の向き、切妻 = 棟の向き、
                           // 片流れ = 傾く向き。隅切りでは使わない
    bool   flip = false;   // 扇形 = 狭い側 / 片流れ = 低い側を座標の大きい端にする
    double size = 0.0;     // 扇形 = 狭い側の幅、切妻 = 軒の高さ、片流れ = 低い側の
                           // 高さ、隅切り = 切り取る長さ (X・Y とも) [m]
};

struct Part {
    Geometry g;
    int      role = 0;     // 吸音表の行 (1 天井 / 2 側壁 = Y の両端 /
                           // 3 後壁 = X の両端 / 4 床)
};

// size の上限 (この値未満。下限は 0 より大きい)
double sizeLimit(const Spec &s, const double lo[3], const double hi[3]);

// 室の範囲 lo..hi を spec の形にする埋め草。size が範囲外なら空
QVector<Part> build(const Spec &s, const double lo[3], const double hi[3]);

// 入力補助が作った室の一部を入れ替える (前に作った分を消してから足す。
// 名前が "room-" で始まり、かつ室の一部に指定されている geometry だけを消す —
// 手で作った物は残す)。戻り値 = 足した数
int apply(Project &p, const QVector<Part> &parts);
// 入力補助が作った室の一部を消す。戻り値 = 消した数
int removeGenerated(Project &p);

// ソルバーが室の一部として受け付ける形か (直方体・三角柱)
bool shapeAllowed(int shape);

// 点が形状の内側にあるか (境界は含まない)。直方体・三角柱だけ
bool contains(const Geometry &g, double x, double y, double z);

// 計算モデルの室 (メッシュ範囲から「室の一部」を除いた残り) の容積と表面積。
// 普通の障害物は引かない (ソルバーの残響時間の推定と同じ数え方)。
// 重なった部分・壁に接する部分は二重に数えない。
struct Measure {
    enum class Status { Ok, NoMesh, BadPart, NoRoom };
    Status status = Status::NoMesh;
    int    geometry = 0;                // BadPart のとき : 使えない行 (1 起点)
    double size[3] = { 0, 0, 0 };       // メッシュ範囲の寸法 [m]
    double volume = 0.0;                // [m³]
    double surface = 0.0;               // [m²]
    bool ok() const { return status == Status::Ok; }
};
Measure measure(const Project &p);

} // namespace roomfill
} // namespace ofd
