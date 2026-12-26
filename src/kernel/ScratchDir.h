// ScratchDir.h — 未保存のプロジェクトを計算する一時フォルダー。
//
// 保存済みのプロジェクトはファイルの隣で計算するが、未保存なら置き場所が無いので
// 一時領域の決まったフォルダーを使う。アプリを同時に 2 つ以上開くと同じ場所に
// なり、互いの入力と結果を上書きして誤った値を読んでしまう。そこでプロセスごとに
// ロックファイルで番号を取り、2 つ目以降は "-2"、"-3" … を付けた別の場所にする。
// 1 つだけなら従来と同じ場所。終了 (異常終了も) すれば番号は再利用される。
#pragma once
#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QLockFile>
#include <QStandardPaths>
#include <QString>

#include <memory>

namespace ofd {

class ScratchSlot {
public:
    explicit ScratchSlot(const QString &root) : m_root(root)
    {
        QDir().mkpath(root);
        for (int n = 1; n <= 64; ++n) {
            m_suffix = n == 1 ? QString() : QStringLiteral("-%1").arg(n);
            // 他の利用者が作ったフォルダーには書けない
            const QFileInfo a(dir(QStringLiteral("openfdtd-x")));
            const QFileInfo b(dir(QStringLiteral("openfdtd-x-acoustics")));
            if ((a.exists() && !a.isWritable()) || (b.exists() && !b.isWritable())) continue;
            m_lock = std::make_unique<QLockFile>(dir(QStringLiteral("openfdtd-x"))
                                                 + QStringLiteral(".lock"));
            // 開いたままの時間では無効にしない (持ち主が居なくなれば無効になる)
            m_lock->setStaleLockTime(0);
            if (m_lock->tryLock(0)) return;
        }
        m_lock.reset();
        m_suffix = QStringLiteral("-p%1").arg(QCoreApplication::applicationPid());
    }
    QString dir(const QString &name) const
    {
        return m_root + QLatin1Char('/') + name + m_suffix;
    }

private:
    QString m_root, m_suffix;
    std::unique_ptr<QLockFile> m_lock;
};

// このプロセスの一時フォルダー。name = "openfdtd-x" / "openfdtd-x-acoustics"
inline QString scratchDir(const QString &name = QStringLiteral("openfdtd-x"))
{
    static const ScratchSlot slot(
        QStandardPaths::writableLocation(QStandardPaths::TempLocation));
    return slot.dir(name);
}

} // namespace ofd
