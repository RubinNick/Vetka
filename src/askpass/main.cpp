// vetka-askpass: started by git or ssh when they need an answer from the user.
//
// It receives the question as its first argument, forwards it to the running Vetka window over a
// local socket, and prints the answer on standard output, which is where git and ssh read it.
// Exit code 0 means "answered"; anything else means "cancelled".

#include "core/AskpassProtocol.h"

#include <QCoreApplication>
#include <QDataStream>
#include <QLocalSocket>

#include <cstdio>

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);

    const QString socketName = qEnvironmentVariable(vetka::askpass::SocketEnvVar);
    if (socketName.isEmpty()) {
        std::fputs("vetka-askpass: not started by Vetka\n", stderr);
        return 2;
    }
    const QString context = qEnvironmentVariable(vetka::askpass::ContextEnvVar);
    const QStringList arguments = app.arguments();
    const QString prompt = arguments.size() > 1 ? arguments.at(1) : QString();

    QLocalSocket socket;
    socket.connectToServer(socketName);
    if (!socket.waitForConnected(5000)) {
        std::fputs("vetka-askpass: cannot reach Vetka\n", stderr);
        return 2;
    }

    QDataStream stream(&socket);
    stream.setVersion(vetka::askpass::StreamVersion);
    stream << context << prompt;
    socket.flush();

    // Wait as long as the user needs. The loop ends when Vetka answers or goes away.
    bool answered = false;
    QString answer;
    for (;;) {
        stream.startTransaction();
        stream >> answered >> answer;
        if (stream.commitTransaction())
            break;
        if (socket.state() != QLocalSocket::ConnectedState && socket.bytesAvailable() == 0)
            return 1;
        socket.waitForReadyRead(1000);
    }

    if (!answered)
        return 1;

    const QByteArray bytes = answer.toUtf8();
    std::fwrite(bytes.constData(), 1, static_cast<size_t>(bytes.size()), stdout);
    std::fputc('\n', stdout);
    return 0;
}
