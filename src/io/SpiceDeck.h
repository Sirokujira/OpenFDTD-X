// SpiceDeck.h — 利用者の回路に PEEC の等価回路を挿し、ngspice の入力を作る
//
// 入力 : 利用者のネットリスト (.cir / .sp) と、OpenPEEC が spice = 1 で書いた
//        peec.cir (素子の羅列と「* port 1 : N3 N7」の注記)
// 出力 : 等価回路を .subckt にして、ポートの 2 端子を利用者の節点へつないだ 1 本
//
// **ngspice はネットリストの中のコマンドを実行する。** .control … .endc だけでなく
// `*#` で始まる行 (見た目はコメント) からもシェルを呼べる (ngspice 42 で確認)。
// よそから入手した回路をそのまま流さないよう、本体からは取り除いて警告し、
// .include / .lib で読むファイルに含まれていれば断る。
#ifndef OFD_IO_SPICEDECK_H
#define OFD_IO_SPICEDECK_H

#include <QPair>
#include <QString>
#include <QStringList>
#include <QVector>

namespace ofd {

struct SpiceRunOptions {
    bool    tran = true, ac = true;
    QString tstep, tstop;            // SPICE の表記のまま ("1n" など)
    QString acPoints, f0, f1;        // dec <点/桁> f0 f1
    QStringList probes;              // 電圧を見る節点
};

// ポート i の 2 端子をつなぐ利用者側の節点 (両方空ならつながない)
using SpiceConnection = QPair<QString, QString>;

// 利用者の回路から分かること
struct SpiceCircuitInfo {
    QStringList nodes;               // 最上位の素子の節点 (0 以外、出現順)
    SpiceRunOptions cards;           // .tran / .ac の値 (無ければ tran / ac = false)
};

struct PeecCircuit {
    QVector<SpiceConnection> ports;  // peec.cir の中の節点名
    QString body;                    // 素子の行
    bool    floating = true;         // 節点 0 が回路の基準ではない (挿すときに分ける)
    bool    valid() const { return !ports.isEmpty() && !body.isEmpty(); }
};

struct SpiceDeck {
    QString     text;                // 空なら reason に理由
    QString     reason;
    QStringList warnings;
};

enum class PeecInsert {
    None,       // 挿さない
    Extracted,  // 等価回路を挿す
    Ideal       // 同じ場所を 1 µΩ でつなぐ (寄生の無い場合との比較)
};

namespace SpiceDeckIO {

SpiceCircuitInfo inspect(const QString &netlist);
PeecCircuit parsePeec(const QString &peecCir);

// baseDir : 相対の .include / .lib の基準。結果は <out>_tran.dat / <out>_ac.dat
SpiceDeck build(const QString &netlist, const QString &baseDir, const PeecCircuit &peec,
                const QVector<SpiceConnection> &connections, PeecInsert insert,
                const SpiceRunOptions &opts, const QString &out);

// wrdata の表 (wr_singlescale)。行ごとに先頭が横軸、AC は実部・虚部の組
QVector<QVector<double>> readTable(const QString &text, int columns);

} // namespace SpiceDeckIO
} // namespace ofd

#endif // OFD_IO_SPICEDECK_H
