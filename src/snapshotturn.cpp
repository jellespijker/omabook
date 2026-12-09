#include "snapshotturn.h"

#include <QDir>

using namespace Qt::StringLiterals;

SnapshotTurn::SnapshotTurn([[maybe_unused]] Taking taking, const QString &file) : m_lock(file) {
    // A snapshot may take long; the turn of one whose program died is seen to be stale by its process.
    m_lock.setStaleLockTime(0);
}

std::expected<std::unique_ptr<SnapshotTurn>, Failure> SnapshotTurn::take(const QString &state, const std::function<void()> &waiting) {
    if (!QDir().mkpath(state))
        return std::unexpected(Failure(Failure::Code::FolderUnmade, {state}));
    auto turn = std::make_unique<SnapshotTurn>(Taking{}, state + u"/turn.lock"_s);
    if (turn->m_lock.tryLock(0))
        return turn;
    if (waiting)
        waiting();
    // Not taken however long it waits only when the file can't be made there.
    if (!turn->m_lock.lock())
        return std::unexpected(Failure(Failure::Code::FolderUnmade, {state}));
    return turn;
}
