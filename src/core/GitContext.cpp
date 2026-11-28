#include "GitContext.h"

#include "AskpassProtocol.h"

namespace vetka {

QProcessEnvironment GitContext::environmentFor(const GitCommand &command) const
{
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();

    // Untranslated output, so parsing does not depend on the user's language.
    env.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
    // Git must never wait for input on a terminal that does not exist.
    env.insert(QStringLiteral("GIT_TERMINAL_PROMPT"), QStringLiteral("0"));

    if (!command.write) {
        // Background reads must not take the index lock away from a write.
        env.insert(QStringLiteral("GIT_OPTIONAL_LOCKS"), QStringLiteral("0"));
    }

    if (!askpassPath.isEmpty() && !askpassSocket.isEmpty()) {
        env.insert(QStringLiteral("GIT_ASKPASS"), askpassPath);
        env.insert(QStringLiteral("SSH_ASKPASS"), askpassPath);
        // OpenSSH 8.4 and newer: use the helper even though no terminal is attached.
        env.insert(QStringLiteral("SSH_ASKPASS_REQUIRE"), QStringLiteral("force"));
        env.insert(QString::fromLatin1(askpass::SocketEnvVar), askpassSocket);
        env.insert(QString::fromLatin1(askpass::ContextEnvVar), command.workDir);
#ifndef Q_OS_WIN
        // Older OpenSSH only calls the helper when DISPLAY is set.
        if (!env.contains(QStringLiteral("DISPLAY")))
            env.insert(QStringLiteral("DISPLAY"), QStringLiteral(":0"));
#endif
    }

    if (!sshCommand.isEmpty())
        env.insert(QStringLiteral("GIT_SSH_COMMAND"), sshCommand);

    return env;
}

} // namespace vetka
