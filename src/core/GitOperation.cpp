#include "GitOperation.h"

#include <QProcess>
#include <QTimer>

namespace vetka {

GitOperation::GitOperation(GitCommand command, QObject *parent)
    : QObject(parent), m_command(std::move(command))
{
}

void GitOperation::start(const GitContext &context)
{
    if (m_done)
        return;

    m_process = new QProcess(this);
    m_process->setProgram(context.gitPath);
    m_process->setArguments(m_command.args);
    if (!m_command.workDir.isEmpty())
        m_process->setWorkingDirectory(m_command.workDir);
    m_process->setProcessEnvironment(context.environmentFor(m_command));

    connect(m_process, &QProcess::readyReadStandardOutput, this,
            [this] { m_result.out += m_process->readAllStandardOutput(); });
    connect(m_process, &QProcess::readyReadStandardError, this, &GitOperation::readProgress);
    connect(m_process, &QProcess::finished, this, [this](int exitCode, QProcess::ExitStatus status) {
        m_result.exitCode = status == QProcess::NormalExit ? exitCode : -1;
        finish();
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
        // Only a failed start ends the operation here; a crash or kill also emits finished().
        if (error == QProcess::FailedToStart) {
            m_result.startFailed = true;
            m_result.err = m_process->errorString().toUtf8();
            finish();
        }
    });
    connect(m_process, &QProcess::started, this, [this] {
        if (!m_command.stdinData.isEmpty())
            m_process->write(m_command.stdinData);
        m_process->closeWriteChannel();
    });

    m_process->start();
}

void GitOperation::cancel()
{
    if (m_done)
        return;
    m_result.cancelled = true;

    if (!m_process) {
        // Still waiting in the queue. Report asynchronously so callers always get
        // finished() after cancel() returns.
        QTimer::singleShot(0, this, &GitOperation::finish);
        return;
    }

#ifdef Q_OS_WIN
    // Console programs on Windows ignore the polite request, so stop git directly.
    m_process->kill();
#else
    m_process->terminate();
    QTimer::singleShot(2000, m_process, &QProcess::kill);
#endif
}

void GitOperation::readProgress()
{
    const QByteArray chunk = m_process->readAllStandardError();
    m_result.err += chunk;
    m_progressBuffer += chunk;

    // Git redraws progress with carriage returns, so both \r and \n end a line.
    qsizetype start = 0;
    for (qsizetype i = 0; i < m_progressBuffer.size(); ++i) {
        const char c = m_progressBuffer.at(i);
        if (c != '\r' && c != '\n')
            continue;
        const QByteArray line = m_progressBuffer.mid(start, i - start).trimmed();
        if (!line.isEmpty())
            emit progress(QString::fromUtf8(line));
        start = i + 1;
    }
    m_progressBuffer.remove(0, start);
}

void GitOperation::finish()
{
    if (m_done)
        return;
    m_done = true;

    if (m_process) {
        m_result.out += m_process->readAllStandardOutput();
        m_result.err += m_process->readAllStandardError();
    }
    emit finished(m_result);
    deleteLater();
}

} // namespace vetka
