#pragma once

#include "GitContext.h"
#include "GitTypes.h"

#include <QObject>

class QProcess;

namespace vetka {

// One queued or running git command. Created by RepoQueue::run().
//
// Connect to finished() to get the result. The object deletes itself after finished() is
// emitted, so do not keep the pointer afterwards (use QPointer if you need to hold on to it).
class GitOperation : public QObject {
    Q_OBJECT
public:
    explicit GitOperation(GitCommand command, QObject *parent = nullptr);

    const GitCommand &command() const { return m_command; }
    bool isRunning() const { return m_process != nullptr && !m_done; }
    bool isDone() const { return m_done; }

    // Stops the command. finished() still arrives, with cancelled set.
    void cancel();

signals:
    // One line of git's progress output, for example "Receiving objects:  42% (420/1000)".
    void progress(const QString &line);
    void finished(const vetka::GitResult &result);

private:
    friend class RepoQueue;
    void start(const GitContext &context);
    void readProgress();
    void finish();

    GitCommand m_command;
    GitResult m_result;
    QProcess *m_process = nullptr;
    QByteArray m_progressBuffer;
    bool m_done = false;
};

} // namespace vetka
