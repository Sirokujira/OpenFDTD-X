// WorkDirLock.h — 計算フォルダーを、計算しているあいだだけ 1 つの実行で占有する。
//
// 保存済みのプロジェクトはファイルの隣で計算し、カーネルの出力名は決まっている。
// 同じファイル (や同じフォルダーの別のファイル) を 2 つのアプリで同時に計算すると
// 互いの入力と結果を上書きするので、2 つ目は始めない。前回の結果を消したり入力を
// 書いたりする**前に** acquire すること。
#pragma once
#include <QDir>
#include <QLockFile>
#include <QString>

#include <memory>

namespace ofd {

class WorkDirLock {
public:
    // 占有できたら true。同じ場所を持っていれば何もしない。別の実行が使用中なら
    // false (busyDir() がその場所)。書けない場所ではロックを作れないだけなので
    // true — 入力を書く段で本来のエラーが出る。
    // tag は、同じフォルダーで並べて動かしてよい計算どうしを分ける名前。
    bool acquire(const QString &dir, const QString &tag = QString())
    {
        const QString path = QDir(QDir(dir).absolutePath())
            .filePath(QStringLiteral(".openfdtd-x%1.lock").arg(tag));
        if (m_lock && m_lock->fileName() == path) return true;
        release();
        m_busy.clear();
        QDir().mkpath(dir);
        auto lock = std::make_unique<QLockFile>(path);
        // 計算の長さでは無効にしない (持ち主が居なくなれば無効になる)
        lock->setStaleLockTime(0);
        if (lock->tryLock(0)) {
            m_lock = std::move(lock);
            return true;
        }
        if (lock->error() != QLockFile::LockFailedError) return true;
        m_busy = QDir(dir).absolutePath();
        return false;
    }
    void release() { m_lock.reset(); }
    bool held() const { return m_lock != nullptr; }
    // 直前の acquire が使用中で断られた場所 (それ以外は空)
    QString busyDir() const { return m_busy; }

private:
    std::unique_ptr<QLockFile> m_lock;
    QString m_busy;
};

} // namespace ofd
