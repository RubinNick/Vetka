#pragma once

#include <QHash>
#include <QObject>
#include <QString>

class QLocalServer;
class QLocalSocket;

namespace vetka {

// A question from git or ssh that the user has to answer.
struct PromptRequest {
    enum class Kind {
        Username,
        Password,
        Passphrase,     // for an SSH key
        HostKeyConfirm, // "Are you sure you want to continue connecting (yes/no)?"
        Other,
    };

    quint64 id = 0;
    Kind kind = Kind::Other;
    QString text;    // the prompt exactly as git or ssh wrote it
    QString context; // the repository folder the command runs in

    // True when the answer must not be shown while typing.
    bool secret() const { return kind == Kind::Password || kind == Kind::Passphrase; }
};

// Receives prompts from the vetka-askpass helper and hands them to the UI.
//
// Git and ssh cannot ask questions in a terminal when a GUI starts them. Instead they start the
// helper program, which connects here over a local socket and waits for the answer.
class AskpassBroker : public QObject {
    Q_OBJECT
public:
    explicit AskpassBroker(QObject *parent = nullptr);
    ~AskpassBroker() override;

    // Starts listening. Returns false when the local server could not be created.
    bool start();
    QString socketName() const;

    // The UI calls one of these for every promptRequested().
    void answer(quint64 id, const QString &text);
    void reject(quint64 id);

    static PromptRequest::Kind classify(const QString &promptText);

signals:
    void promptRequested(const vetka::PromptRequest &request);
    // The helper went away before an answer was given (for example the command was cancelled).
    void promptWithdrawn(quint64 id);

private:
    void onNewConnection();
    void onReadyRead(QLocalSocket *socket);
    void reply(quint64 id, bool answered, const QString &text);

    QLocalServer *m_server;
    QHash<quint64, QLocalSocket *> m_waiting;
    quint64 m_nextId = 1;
};

} // namespace vetka

Q_DECLARE_METATYPE(vetka::PromptRequest)
