// TabReport.h — タブに表示中の入力と計算結果を 1 つの計算書にまとめる
// (EMC・屋外騒音・遮音設計の「計算書」ボタン)。
//
// **画面に出ているものをそのまま書く。** 数値を計算し直さないので画面と
// 食い違わない。画面に無いもの (別シナリオのページ、未実装で無効化した
// 部品) は書かない — 使われていない設定を条件として残すと誤解を招く。
//
// 官公庁・認証機関へ提出する様式ではない (そのことを文書の先頭に書く)。
// PDF は QtGui の QPdfWriter で作る (Qt PrintSupport は要らない)。
#pragma once
#include <QByteArray>
#include <QDateTime>
#include <QString>

class QScrollArea;
class QWidget;

namespace ofd {

class Project;

namespace tabreport {

struct Meta {
    QString   title;        // 文書の表題
    QString   project;      // プロジェクト名 (空可)
    QString   file;         // .ofd のファイル名 (空可)
    QDateTime created;      // 作成日時 (無効なら書かない)
};

// root 以下に表示中の内容 → 自己完結した HTML (画像は data: URI)
QString buildHtml(QWidget *root, const Meta &meta);

// 上の HTML → A4 の PDF。作れなければ空
QByteArray toPdf(const QString &html, const QString &title);

// 保存先を選ばせて書き出す (.pdf なら PDF、それ以外は HTML)。
// 書けたときだけファイルのパスを返す
QString exportTab(QScrollArea *tab, const Project &project,
                  const QString &title, const QString &suggestedBase);

} // namespace tabreport
} // namespace ofd
