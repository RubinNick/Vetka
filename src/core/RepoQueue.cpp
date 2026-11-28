#include "RepoQueue.h"

#include <QTimer>

namespace vetka {

RepoQueue::RepoQueue(GitContext context, QObject *parent)
    : QObject(parent), m_context(std::move(context))
{
    qRegisterMetaType<vetka::GitResult>();
}

GitOperation *RepoQueue::run(GitCommand command)
{
    auto *operation = new GitOperation(std::move(command), this);
    m_pending.append(operation);
    // Start on the next event loop turn, so the caller can connect signals first.
    QTimer::singleShot(0, this, &RepoQueue::pump);
    return operation;
}

void RepoQueue::pump()
{
    while (!m_pending.isEmpty()) {
        const QPointer<GitOperation> next = m_pending.first();
        if (!next || next->isDone()) { // deleted or cancelled while waiting
            m_pending.removeFirst();
            continue;
        }

        const bool isWrite = next->command().write;
        if (m_writeRunning)
            return;
        if (isWrite && m_runningReads > 0)
            return;
        if (!isWrite && m_runningReads >= MaxParallelReads)
            return;

        m_pending.removeFirst();
        if (isWrite)
            m_writeRunning = true;
        else
            ++m_runningReads;

        connect(next, &GitOperation::finished, this, [this, isWrite] { onFinished(isWrite, true); });
        next->start(m_context);
    }
}

void RepoQueue::onFinished(bool wasWrite, bool wasStarted)
{
    if (wasStarted) {
        if (wasWrite)
            m_writeRunning = false;
        else
            --m_runningReads;
    }
    pump();
}

} // namespace vetka
