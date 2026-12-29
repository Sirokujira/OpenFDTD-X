// RoomMeshSection.h — 形状タブの「室をモデルから作る (音響)」(ADR-0019)。
//
// 取り込んだ 3D モデルを、三角形メッシュの室 (.ofdx acoustic.room.mesh) にする。
// 閉じた形かの点検、部位の役割・曲面の印・吸音率の表、室に合わせたメッシュ範囲を
// 受け持つ。計算は core/RoomMesh にあり、ここは Project の View (表の編集は
// そのまま Project に書く)。
#pragma once
#include <QVector>

#include <functional>
#include <memory>

#include "../core/RoomMesh.h"
#include "../core/RoomTemplate.h"
#include "../io/MeshImporter.h"
#include "../widgets/SectionBox.h"

class QComboBox;
class QDoubleSpinBox;
class QLabel;
class QPushButton;
class QTableWidget;

namespace ofd {

class RoomMeshSection : public SectionBox {
    Q_OBJECT
public:
    // 取り込んで配置したモデル (単位 m)。まだ無ければ三角形 0 枚。
    // 使わない部品を除いたら、その数を skipped に入れる
    typedef std::function<ImportedMesh(int *skipped)> Source;
    RoomMeshSection(Project *project, Source source, QWidget *parent = nullptr);

    // 取り込んだモデル / ひな形から室を作る。作れなければ何も変えず false (理由は
    // 表示する)
    bool makeRoom();
    bool makeTemplate();
    void clearRoom();
    // メッシュ範囲を、室の外側に 1 セルずつ足した箱にする
    bool fitRange();
    void refresh();

signals:
    // 表で選んだ部位 (3D 表示で目立たせる。-1 = 無し)
    void partSelected(int part);

protected:
    void showEvent(QShowEvent *e) override;

private:
    void changed();                       // Project が変わった
    bool refuseWithFills();               // 「室の一部」があれば理由を出して true
    // できた室と、それを囲む格子を Project に入れる。details = 結果の文に足す文
    bool install(const roommesh::Mesh &mesh, const roommesh::Check &check,
                 const QString &details);
    roommesh::Template templateSpec(double size[3]) const;
    void updateTemplateUi(bool newKind);
    // ひな形の大きさの初めの値 : 今の室を囲む箱 (無ければソルバ領域)
    void updateTemplateSize();
    void applyTable(int row, int column);
    void fillTable();
    void updateCellInfo();
    double cellFor(const double lo[3], const double hi[3]) const;
    void setNote(const QString &text, bool ok);

    Project *m_p;
    Source m_source;
    QComboBox      *m_split = nullptr;
    // ひな形
    QComboBox      *m_kind = nullptr, *m_side = nullptr;
    QDoubleSpinBox *m_size[3] = {nullptr, nullptr, nullptr};
    QDoubleSpinBox *m_rise = nullptr, *m_riseY = nullptr;
    QLabel         *m_sideLabel = nullptr, *m_riseLabel = nullptr,
                   *m_riseYLabel = nullptr;
    double          m_box[6] = {0, 0, 0, 0, 0, 0};    // 大きさの欄に入れた箱
    QDoubleSpinBox *m_cell = nullptr;     // 0 = 自動
    QLabel         *m_cellInfo = nullptr;
    QPushButton    *m_fit = nullptr, *m_clear = nullptr;
    QLabel         *m_note = nullptr;     // 直前の操作の結果
    QLabel         *m_state = nullptr;    // 室の大きさ・問題・注意
    QTableWidget   *m_table = nullptr;
    QLabel         *m_more = nullptr;
    bool m_updating = false;
    bool m_stale = true;                  // 見えていない間に変わった

    // 形の点検は重い (20 万枚で 0.4 秒) ので、室が変わったときだけやり直す
    std::unique_ptr<roommesh::Model> m_model;
    QVector<roommesh::PartInfo> m_info;
    QVector<double> m_seen;               // 点検に使った音源・受音点・範囲
};

} // namespace ofd
