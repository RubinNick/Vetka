#include "AskpassBroker.h"

#include "AskpassProtocol.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QLocalServer>
#include <QLocalSocket>
#include <QUuid>

namespace vetka {

AskpassBroker::AskpassBroker(QObject *parent) : QObject(parent), m_server(new QLocalServer(this))
{
    qRegisterMetaType<vetka::PromptRequest>();
    // Only the current user may connect.
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &AskpassBroker::onNewConnection);
}

AskpassBroker::~AskpassBroker() = default;

bool AskpassBroker::start()
{
    if (m_server->isListening())
        return true;
    // A random name, so other programs cannot guess it and two Vetka windows never collide.
    const QString name = QStringLiteral("vetka-askpass-%1-%2")
                             .arg(QCoreApplication::applicationPid())
                             .arg(QUuid::createUuid().toString(QUuid::Id128));
    return m_server->listen(name);
}

QString AskpassBroker::socketName() const
{
    return m_server->fullServerName();
}

PromptRequest::Kind AskpassBroker::classify(const QString &promptText)
{
    const QString text = promptText.toLower();
    if (text.contains(QLatin1String("yes/no")))
        return PromptRequest::Kind::HostKeyConfirm;
    if (text.contains(QLatin1String("passphrase")))
        return PromptRequest::Kind::Passphrase;
    if (text.contains(QLatin1String("password")))
        return PromptRequest::Kind::Password;
    if (text.contains(QLatin1String("username")))
        return PromptRequest::Kind::Username;
    return PromptRequest::Kind::Other;
}

void AskpassBroker::onNewConnection()
{
    while (QLocalSocket *socket = m_server->nextPendingConnection()) {
        connect(socket, &QLocalSocket::readyRead, this, [this, socket] { onReadyRead(socket); });
        connect(socket, &QLocalSocket::disconnected, this, [this, socket] {
            const quint64 id = m_waiting.key(socket, 0);
            if (id != 0) {
                m_waiting.remove(id);
                emit promptWithdrawn(id);
            }
            socket->deleteLater();
        });
    }
}

void AskpassBroker::onReadyRead(QLocalSocket *socket)
{
    if (m_waiting.key(socket, 0) != 0)
        return; // this helper already asked its one question

    QDataStream stream(socket);
    stream.setVersion(askpass::StreamVersion);
    stream.startTransaction();
    QString context;
    QString prompt;
    stream >> context >> prompt;
    if (!stream.commitTransaction())
        return; // the rest of the message has not arrived yet

    PromptRequest request;
    request.id = m_nextId++;
    request.kind = classify(prompt);
    request.text = prompt;
    request.context = context;
    m_waiting.insert(request.id, socket);
    emit promptRequested(request);
}

void AskpassBroker::answer(quint64 id, const QString &text)
{
    reply(id, true, text);
}

void AskpassBroker::reject(quint64 id)
{
    reply(id, false, QString());
}

void AskpassBroker::reply(quint64 id, bool answered, const QString &text)
{
    QLocalSocket *socket = m_waiting.take(id);
    if (!socket)
        return;
    QDataStream stream(socket);
    stream.setVersion(askpass::StreamVersion);
    stream << answered << text;
    socket->flush();
    socket->disconnectFromServer();
}

} // namespace vetka
