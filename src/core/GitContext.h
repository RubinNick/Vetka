#pragma once

#include "GitTypes.h"

#include <QProcessEnvironment>
#include <QString>

namespace vetka {

// Everything needed to start git the Vetka way: which git, and how prompts get back to the app.
struct GitContext {
    QString gitPath;
    QString askpassPath;   // path of the vetka-askpass helper; empty disables prompt routing
    QString askpassSocket; // name of the AskpassBroker server
    QString sshCommand;    // optional external SSH client, passed as GIT_SSH_COMMAND

    // Environment variables for one git invocation.
    QProcessEnvironment environmentFor(const GitCommand &command) const;
};

} // namespace vetka
