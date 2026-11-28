#pragma once

#include <QByteArray>
#include <QMetaType>
#include <QString>
#include <QStringList>

namespace vetka {

// One git invocation: "git <args>" run inside workDir.
struct GitCommand {
    QStringList args;
    QString workDir;
    // Writes change the repository (commit, checkout, fetch...). They run one at a time.
    // Reads (status, log, diff...) may run side by side.
    bool write = false;
    QByteArray stdinData;
};

struct GitResult {
    int exitCode = -1;
    QByteArray out;
    QByteArray err;
    bool cancelled = false;
    bool startFailed = false; // git could not be started at all

    bool ok() const { return exitCode == 0 && !cancelled && !startFailed; }
};

} // namespace vetka

Q_DECLARE_METATYPE(vetka::GitResult)
