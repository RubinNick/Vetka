#pragma once

#include "GitContext.h"
#include "GitOperation.h"

#include <QList>
#include <QObject>
#include <QPointer>

namespace vetka {

// Runs git commands for one repository without blocking the UI.
//
// Commands start in the order they were queued. A write runs alone; reads run side by side.
// Each open repository tab owns one queue, so a slow fetch in one tab never holds up another.
class RepoQueue : public QObject {
    Q_OBJECT
public:
    explicit RepoQueue(GitContext context, QObject *parent = nullptr);

    const GitContext &context() const { return m_context; }
    void setContext(const GitContext &context) { m_context = context; }

    // Queues a command and returns its handle. See GitOperation for its lifetime.
    GitOperation *run(GitCommand command);

    // Convenience: run a command in workDir and receive the result in a callback.
    // The callback is dropped if receiver is destroyed first.
    template <typename Callback>
    GitOperation *run(GitCommand command, QObject *receiver, Callback callback)
    {
        GitOperation *operation = run(std::move(command));
        connect(operation, &GitOperation::finished, receiver, std::move(callback));
        return operation;
    }

    int pendingCount() const { return static_cast<int>(m_pending.size()); }
    int runningCount() const { return m_runningReads + (m_writeRunning ? 1 : 0); }

    static constexpr int MaxParallelReads = 4;

private:
    void pump();
    void onFinished(bool wasWrite, bool wasStarted);

    GitContext m_context;
    QList<QPointer<GitOperation>> m_pending;
    int m_runningReads = 0;
    bool m_writeRunning = false;
};

} // namespace vetka
