// RoomTemplate.h — 曲がった壁・天井の室のひな形 (ADR-0019 段階 3)。
//
// 箱 [lo, hi] にぴったり収まる室を、三角形メッシュ (RoomMesh.h) で作る。曲面は
// 1 枚 5 度以下の平らな面に割り、「曲面」の印を付ける (幾何音響がなめらかな面と
// して反射させる)。Widgets に依存しない純関数。
#pragma once
#include "RoomMesh.h"

namespace ofd {
namespace roommesh {

struct Template {
    enum class Kind {                 // 並びは画面の選択肢と同じ
        ArcRear,                      // 後壁が円弧 (室の外へふくらむ)
        Vault,                        // かまぼこ天井
        Dome,                         // 円・楕円の平面にドーム天井
        Tilted                        // 天井が X・Y の 2 方向に傾く
    };
    Kind   kind = Kind::ArcRear;
    int    side = 0;                  // ArcRear : 曲げる壁 0 +X / 1 -X / 2 +Y / 3 -Y
                                      // Vault : かまぼこの軸 0 X / 1 Y
    double rise = 0.0;                // 曲面の高さ (矢高) [m]。Dome は 0 で平らな天井。
                                      // Tilted では X 方向の高低差 (正 = +X で高い)
    double riseY = 0.0;               // Tilted : Y 方向の高低差 (正 = +Y で高い)
};

// 矢高の上限 [m]。円弧は半円まで、Tilted は |rise| + |riseY| の上限
double riseLimit(const Template &t, const double size[3]);
// 室。大きさか矢高が使えない値なら空
Mesh   fromTemplate(const Template &t, const double lo[3], const double hi[3]);

} // namespace roommesh
} // namespace ofd
