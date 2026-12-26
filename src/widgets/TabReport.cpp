// TabReport.cpp
#include "TabReport.h"
#include "../I18n.h"
#include "../core/Project.h"

#include <QAbstractButton>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QCoreApplication>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPageLayout>
#include <QPageSize>
#include <QPdfWriter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QSaveFile>
#include <QScrollArea>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTextDocument>
#include <QTextEdit>
#include <QAbstractSpinBox>
#include <QVBoxLayout>

using namespace ofd;

namespace {

const bool kReg = [] {
    I18n::reg("trp_note",
              "この計算書は、画面に表示中の入力と計算結果をそのまま書き出した"
              "ものです。官公庁や認証機関へ提出する所定の様式ではありません。",
              "This sheet records the inputs and results shown on screen. It is "
              "not an official form for authorities or certification bodies.");
    I18n::reg("trp_project", "プロジェクト", "Project");
    I18n::reg("trp_file", "ファイル", "File");
    I18n::reg("trp_created", "作成日時", "Created");
    I18n::reg("trp_app", "作成ソフト", "Software");
    I18n::reg("trp_filter", "PDF (*.pdf);;HTML (*.html)",
              "PDF (*.pdf);;HTML (*.html)");
    I18n::reg("trp_ok", "計算書を書き出しました: %1",
              "Calculation sheet written: %1");
    I18n::reg("trp_pdf_fail", "PDF を作成できませんでした",
              "The PDF could not be created");
    return true;
}();

constexpr int kMaxImageWidth = 620;    // A4 の本文幅 (96 dpi 換算) に収める

// 画面の文字列 → HTML に入れてよい文字列
QString esc(const QString &s)
{
    return s.trimmed().toHtmlEscaped().replace(QLatin1Char('\n'),
                                               QStringLiteral("<br>"));
}

// ボタンや節の見出し: "&&" は画面では "&"、単独の "&" は表示されない
QString escMnemonic(const QString &s)
{
    QString t;
    for (int i = 0; i < s.size(); ++i) {
        if (s[i] == QLatin1Char('&') && ++i >= s.size()) break;
        t += s[i];
    }
    return esc(t);
}

QString escLabel(const QLabel *l)
{
    QString t = l->text();
    const Qt::TextFormat f = l->textFormat();
    if (f == Qt::RichText || (f == Qt::AutoText && Qt::mightBeRichText(t))) {
        QTextDocument d;             // リッチテキストは地の文に直す
        d.setHtml(t);
        return esc(d.toPlainText());
    }
    return l->buddy() ? escMnemonic(t) : esc(t);
}

bool skipped(const QWidget *w)
{
    return !w || w->isHidden() || w->property("ofdxNotImplemented").toBool();
}

bool isImage(const QWidget *w)
{
    // 部品を持たず自前で描く Widget (MiniPlot などの図)
    return !w->layout() && !qobject_cast<const QLabel *>(w)
           && !qobject_cast<const QLineEdit *>(w)
           && !qobject_cast<const QComboBox *>(w)
           && !qobject_cast<const QAbstractButton *>(w)
           && !qobject_cast<const QAbstractSpinBox *>(w)
           && !qobject_cast<const QAbstractScrollArea *>(w)
           && !qobject_cast<const QFrame *>(w)
           && w->metaObject() != &QWidget::staticMetaObject
           && w->findChildren<QWidget *>(Qt::FindDirectChildrenOnly).isEmpty();
}

QString inlineLayout(QLayout *l);

// 1 行に収まる部品の値。値を持たないもの (押しボタンなど) は空
QString inlineWidget(QWidget *w)
{
    if (skipped(w)) return QString();
    if (auto *l = qobject_cast<QLabel *>(w)) return escLabel(l);
    if (auto *e = qobject_cast<QLineEdit *>(w)) {
        // 計算書は人に渡すものなので、手元のフォルダ構成までは書かない
        const QString t = e->text().trimmed();
        if (t.isEmpty()) return QStringLiteral("—");    // 空欄は空と分かるように
        return esc(QFileInfo(t).isAbsolute() ? QFileInfo(t).fileName() : t);
    }
    if (auto *c = qobject_cast<QComboBox *>(w)) return esc(c->currentText());
    if (auto *s = qobject_cast<QAbstractSpinBox *>(w)) return esc(s->text());
    if (auto *c = qobject_cast<QCheckBox *>(w))
        return (c->isChecked() ? QStringLiteral("☑ ") : QStringLiteral("☐ "))
               + escMnemonic(c->text());
    if (auto *b = qobject_cast<QAbstractButton *>(w)) {
        // 切替ボタンは選ばれているものだけ。押すだけのボタンは値ではない
        if (!b->isCheckable() || !b->isChecked()) return QString();
        return QStringLiteral("<b>%1</b>").arg(escMnemonic(b->text()));
    }
    if (w->layout()) return inlineLayout(w->layout());
    return QString();
}

QString inlineItem(QLayoutItem *it)
{
    if (!it) return QString();
    if (it->widget()) return inlineWidget(it->widget());
    return it->layout() ? inlineLayout(it->layout()) : QString();
}

QString inlineLayout(QLayout *l)
{
    QStringList parts;
    for (int i = 0; i < l->count(); ++i) {
        const QString t = inlineItem(l->itemAt(i));
        if (!t.isEmpty()) parts << t;
    }
    return parts.join(QStringLiteral(" &nbsp;"));
}

// 1 行に収まらないもの (表・図・節・縦並び) を含むか
bool hasBlock(QLayoutItem *it)
{
    if (!it) return false;
    QLayout *l = it->layout();
    if (QWidget *w = it->widget()) {
        if (skipped(w)) return false;
        if (qobject_cast<QGroupBox *>(w) || qobject_cast<QStackedWidget *>(w)
            || qobject_cast<QAbstractScrollArea *>(w) || isImage(w))
            return true;
        l = w->layout();
    }
    if (!l) return false;
    if (qobject_cast<QFormLayout *>(l) || qobject_cast<QVBoxLayout *>(l))
        return true;
    for (int i = 0; i < l->count(); ++i)
        if (hasBlock(l->itemAt(i))) return true;
    return false;
}

QString tableHtml(QTableWidget *t)
{
    QVector<int> cols;
    for (int c = 0; c < t->columnCount(); ++c)
        if (!t->isColumnHidden(c)) cols << c;
    if (cols.isEmpty() || t->rowCount() == 0) return QString();
    QString h = QStringLiteral(
        "<table class=\"data\" border=\"1\" cellspacing=\"0\" cellpadding=\"3\">"
        "<tr>");
    for (int c : cols) {
        const auto *it = t->horizontalHeaderItem(c);
        h += QStringLiteral("<th>%1</th>").arg(it ? esc(it->text()) : QString());
    }
    h += QStringLiteral("</tr>\n");
    for (int r = 0; r < t->rowCount(); ++r) {
        if (t->isRowHidden(r)) continue;
        h += QStringLiteral("<tr>");
        for (int c : cols) {
            QString v;
            if (const auto *it = t->item(r, c)) {
                v = esc(it->text());
                if (it->flags() & Qt::ItemIsUserCheckable
                    && it->data(Qt::CheckStateRole).isValid())
                    v.prepend(it->checkState() == Qt::Checked
                                  ? QStringLiteral("☑ ") : QStringLiteral("☐ "));
            }
            if (QWidget *w = t->cellWidget(r, c)) v += inlineWidget(w);
            h += QStringLiteral("<td>%1</td>").arg(v);
        }
        h += QStringLiteral("</tr>\n");
    }
    return h + QStringLiteral("</table>\n");
}

QString imageHtml(QWidget *w)
{
    if (w->width() < 1 || w->height() < 1) return QString();
    QPixmap pm(w->size() * 2);         // 印刷でも粗くならないよう 2 倍で描く
    pm.setDevicePixelRatio(2);
    pm.fill(w->palette().color(QPalette::Window));
    w->render(&pm);
    QByteArray png;
    QBuffer buf(&png);
    buf.open(QIODevice::WriteOnly);
    if (!pm.save(&buf, "PNG")) return QString();
    return QStringLiteral("<p><img width=\"%1\" src=\"data:image/png;base64,%2\">"
                          "</p>\n")
        .arg(qMin(w->width(), kMaxImageWidth))
        .arg(QString::fromLatin1(png.toBase64()));
}

QString blockLayout(QLayout *l, int level);

QString blockWidget(QWidget *w, int level)
{
    if (skipped(w)) return QString();
    if (auto *g = qobject_cast<QGroupBox *>(w)) {
        const QString body = g->layout() ? blockLayout(g->layout(), level + 1)
                                         : QString();
        if (body.isEmpty()) return QString();    // ボタンだけの節は書かない
        const int h = qMin(level, 4);
        return QStringLiteral("<h%1>%2</h%1>\n").arg(h).arg(escMnemonic(g->title())) + body;
    }
    if (auto *s = qobject_cast<QStackedWidget *>(w))
        return blockWidget(s->currentWidget(), level);
    if (auto *t = qobject_cast<QTableWidget *>(w)) return tableHtml(t);
    if (auto *t = qobject_cast<QPlainTextEdit *>(w))
        return t->toPlainText().trimmed().isEmpty() ? QString()
            : QStringLiteral("<p>%1</p>\n").arg(
                  t->toPlainText().toHtmlEscaped().replace('\n', "<br>"));
    if (auto *t = qobject_cast<QTextEdit *>(w))
        return t->toPlainText().trimmed().isEmpty() ? QString()
            : QStringLiteral("<p>%1</p>\n").arg(
                  t->toPlainText().toHtmlEscaped().replace('\n', "<br>"));
    if (auto *a = qobject_cast<QScrollArea *>(w))
        return blockWidget(a->widget(), level);
    if (isImage(w)) return imageHtml(w);
    if (w->layout()) return blockLayout(w->layout(), level);
    const QString t = inlineWidget(w);
    return t.isEmpty() ? QString() : QStringLiteral("<p>%1</p>\n").arg(t);
}

QString blockItem(QLayoutItem *it, int level)
{
    if (!it) return QString();
    if (it->widget()) return blockWidget(it->widget(), level);
    return it->layout() ? blockLayout(it->layout(), level) : QString();
}

QString formHtml(QFormLayout *f, int level)
{
    QString out, rows;
    auto flush = [&] {
        if (!rows.isEmpty())
            out += QStringLiteral("<table class=\"form\" cellpadding=\"2\">\n%1"
                                  "</table>\n").arg(rows);
        rows.clear();
    };
    for (int r = 0; r < f->rowCount(); ++r) {
        if (QLayoutItem *s = f->itemAt(r, QFormLayout::SpanningRole)) {
            flush();
            out += blockItem(s, level);
            continue;
        }
        QLayoutItem *field = f->itemAt(r, QFormLayout::FieldRole);
        const QString label = inlineItem(f->itemAt(r, QFormLayout::LabelRole));
        if (hasBlock(field)) {
            const QString b = blockItem(field, level);
            if (b.isEmpty()) continue;
            flush();
            if (!label.isEmpty()) out += QStringLiteral("<p>%1</p>\n").arg(label);
            out += b;
            continue;
        }
        const QString v = inlineItem(field);
        if (v.isEmpty()) continue;   // 値の無い行 (未実装・ボタンだけ) は書かない
        rows += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>\n")
                    .arg(label, v);
    }
    flush();
    return out;
}

QString blockLayout(QLayout *l, int level)
{
    if (auto *f = qobject_cast<QFormLayout *>(l)) return formHtml(f, level);
    bool blocks = qobject_cast<QVBoxLayout *>(l) != nullptr;
    for (int i = 0; !blocks && i < l->count(); ++i) blocks = hasBlock(l->itemAt(i));
    if (!blocks) {
        const QString t = inlineLayout(l);
        return t.isEmpty() ? QString() : QStringLiteral("<p>%1</p>\n").arg(t);
    }
    QString out;
    for (int i = 0; i < l->count(); ++i) out += blockItem(l->itemAt(i), level);
    return out;
}

} // namespace

QString tabreport::buildHtml(QWidget *root, const Meta &m)
{
    QString h = QStringLiteral(
        "<!DOCTYPE html>\n<html><head><meta charset=\"utf-8\">\n<title>%1</title>\n"
        "<style>\nbody { font-family: sans-serif; font-size: 10pt; color: #000; "
        "background: #fff; }\nh1 { font-size: 16pt; }\nh2 { font-size: 13pt; }\n"
        "h3, h4 { font-size: 11pt; }\ntable { margin-bottom: 8px; }\n"
        "table.data { border-collapse: collapse; }\nth { background: #eee; }\n"
        "</style></head><body>\n<h1>%1</h1>\n<p>%2</p>\n"
        "<table class=\"form\" cellpadding=\"2\">\n")
        .arg(esc(m.title), esc(I18n::tr("trp_note")));
    auto row = [&](const char *key, const QString &v) {
        if (!v.trimmed().isEmpty())
            h += QStringLiteral("<tr><td>%1</td><td>%2</td></tr>\n")
                     .arg(esc(I18n::tr(key)), esc(v));
    };
    row("trp_project", m.project);
    row("trp_file", m.file);
    if (m.created.isValid())
        row("trp_created", m.created.toString(QStringLiteral("yyyy-MM-dd HH:mm")));
    row("trp_app", (QCoreApplication::applicationName() + QLatin1Char(' ')
                    + QCoreApplication::applicationVersion()));
    h += QStringLiteral("</table>\n");
    if (root && root->layout()) {
        // 一度も表示していないタブでも図の大きさが決まるように
        root->layout()->activate();
        h += blockLayout(root->layout(), 2);
    }
    return h + QStringLiteral("</body></html>\n");
}

QByteArray tabreport::toPdf(const QString &html, const QString &title)
{
    QByteArray out;
    QBuffer buf(&out);
    if (!buf.open(QIODevice::WriteOnly)) return QByteArray();
    {
        QPdfWriter w(&buf);
        w.setTitle(title);
        w.setCreator(QCoreApplication::applicationName());
        w.setResolution(300);
        w.setPageSize(QPageSize(QPageSize::A4));
        // 余白 2 cm とページ番号は QTextDocument::print が付ける (二重にしない)
        w.setPageMargins(QMarginsF(0, 0, 0, 0), QPageLayout::Millimeter);
        QTextDocument d;
        d.setDocumentMargin(0);
        d.setHtml(html);
        d.print(&w);
    }
    return out.startsWith("%PDF") ? out : QByteArray();
}

QString tabreport::exportTab(QScrollArea *tab, const Project &p,
                             const QString &title, const QString &base)
{
    if (!tab) return QString();
    QString filter;
    QString path = QFileDialog::getSaveFileName(
        tab, title, base + QStringLiteral(".pdf"), I18n::tr("trp_filter"), &filter);
    if (path.isEmpty()) return QString();       // 取り消し
    if (QFileInfo(path).suffix().isEmpty())
        path += filter.contains(QStringLiteral("html")) ? QStringLiteral(".html")
                                                        : QStringLiteral(".pdf");
    Meta m;
    m.title = title;
    m.project = p.general().title;
    m.file = QFileInfo(p.filePath()).fileName();
    m.created = QDateTime::currentDateTime();
    const QString html = buildHtml(tab->widget(), m);
    const bool pdf = QFileInfo(path).suffix().compare(QStringLiteral("pdf"),
                                                      Qt::CaseInsensitive) == 0;
    const QByteArray data = pdf ? toPdf(html, title) : html.toUtf8();
    if (data.isEmpty()) {
        QMessageBox::warning(tab, title, I18n::tr("trp_pdf_fail"));
        return QString();
    }
    // 途中で失敗しても、前にあったファイルを壊さない
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly) || f.write(data) != data.size()
        || !f.commit()) {
        QMessageBox::warning(tab, title, f.errorString());
        return QString();
    }
    QMessageBox::information(tab, title,
                             I18n::tr("trp_ok").arg(QFileInfo(path).fileName()));
    return path;
}
