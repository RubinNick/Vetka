#pragma once

#include <QDataStream>

// Shared between the app (AskpassBroker) and the vetka-askpass helper.
//
// Helper -> app:  QString context (repository folder), QString prompt
// App -> helper:  bool answered, QString answer
namespace vetka::askpass {

inline constexpr char SocketEnvVar[] = "VETKA_ASKPASS_SOCKET";
inline constexpr char ContextEnvVar[] = "VETKA_ASKPASS_CONTEXT";
inline constexpr QDataStream::Version StreamVersion = QDataStream::Qt_6_0;

} // namespace vetka::askpass
