#pragma once

#include <QList>
#include <QString>
#include <QStringList>

namespace vetka {

// Which program git uses to make SSH connections.
struct SshConfig {
    enum class Client {
        System, // the OpenSSH that git finds by itself (the default everywhere)
        Plink,  // PuTTY's command-line client, which works with keys loaded in Pageant
        Custom, // any command line the user types
    };
    Client client = Client::System;
    QString plinkPath;
    QString customCommand;

    // The value for git's GIT_SSH_COMMAND setting; empty means "let git decide".
    QString command() const;

    static SshConfig load();
    void save() const;
};

// One key pair found in the user's SSH folder.
struct SshKey {
    QString name;       // file name of the private key, for example "id_ed25519"
    QString publicPath; // full path of the ".pub" file
    QString type;       // "ssh-ed25519", "ssh-rsa", ...
    QString comment;    // usually an e-mail address or a machine name
    QString publicText; // the whole line to paste into GitHub, GitLab and so on
    bool hasPrivateKey = false;
};

namespace ssh {

// The folder where OpenSSH keeps keys: ".ssh" in the user's home folder.
QString defaultKeyFolder();
// Reads one ".pub" file; "type" stays empty when the file is not a public key.
SshKey readPublicKey(const QString &publicPath);
QList<SshKey> listKeys(const QString &folder);
// Finds ssh-keygen: on the PATH, next to Git for Windows, or in the Windows OpenSSH folder.
QString findKeygen(const QString &gitPath);
// Arguments that create a new Ed25519 key pair without asking questions.
QStringList keygenArguments(const QString &privatePath, const QString &comment, const QString &passphrase);

} // namespace ssh

} // namespace vetka
