// PcbPeec.h — 基板 (KiCad) の選んだネットから OpenPEEC の入力を直接作る。
//
// 形状 (直方体) を経由すると、分割した配線は端の座標が一致せず 1 本に
// つながらない。ここでは配線の中心線・ビア・ベタ面・パッドから、端点を
// 共有する導体の網を組む。
//   配線   → bar  (T 字の合流・交差で分ける)
//   ビア   → wire (筒の外径。導電率は、めっき厚の筒と同じ直流抵抗になる値)
//   面     → 格子状の bar (ビア・パッド・配線の端を通る格子線を必ず引く)
//   パッド → 代表点 1 つ (パッドの中の配線の端は短い bar でつなぐ)
#pragma once
#include "PcbBoard.h"

namespace ofd {

struct PcbTerminalPair {         // パッドの間に置くもの
    enum Kind { Port, Resistor } kind = Port;
    QString a, b;                // PcbPad::name
    double  ohm = 50;            // Port: 基準抵抗、Resistor: 値 (0 = 短絡)
};

struct PcbPeecOptions {
    QStringList nets;            // 空 = すべて
    double mesh_m = 1e-3;        // 導体の分割幅・面の格子
    double sigma = 5.8e7;
    double plating_m = 25e-6;    // ビアのめっき厚
    bool   capacitance = false, skinEffect = true, retardation = false;
    double fmin_Hz = 1e6, fmax_Hz = 1e9;
    int    fdiv = 10;
    bool   logSweep = false;
    bool   spice = false;        // 等価回路 (peec.cir) も書かせる
    int    maxCells = 2500;      // これを超える分割は断る (密行列を解くため)
    int    maxSpiceCells = 600;  // 相互結合の行数が分割の 2 乗で増えるため
};

struct PcbPeecInput {
    QString     text;            // .peec (空 = 作れない)
    QString     reason;          // 作れない理由
    QStringList warnings;
    int bars = 0, wires = 0, cells = 0, ports = 0;
};

PcbPeecInput pcbToPeec(const PcbBoard &b, const QVector<PcbTerminalPair> &pairs,
                       const PcbPeecOptions &o);

// 選んだネットのパッドを、導体でつながった組に分ける (KiCad の接続判定との
// 突き合わせと、つながっていない端子の説明に使う)
QVector<QStringList> pcbPadGroups(const PcbBoard &b, const PcbPeecOptions &o);

} // namespace ofd
