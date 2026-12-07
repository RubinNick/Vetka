#pragma once

#include "core/DeviceLogin.h"

#include <QDialog>

class QLabel;
class QPushButton;
class QTimer;

namespace vetka {

class HostingClient;

// The window of a sign-in through the browser: shows the code, opens the host's page, and
// waits until the user approved there. Closes with accept() when the token arrived.
class DeviceLoginDialog : public QDialog {
    Q_OBJECT
public:
    DeviceLoginDialog(const QString &host, const QString &clientId, QWidget *parent = nullptr);

    QString token() const { return m_token; }

private:
    void start();
    void showCode(const DeviceCode &code);
    void ask();
    void fail(const QString &text);

    QString m_host;
    QString m_clientId;
    DeviceCode m_code;
    QString m_token;
    int m_intervalSeconds = 5;
    HostingClient *m_client;
    QTimer *m_timer;    // waits between two questions to the host
    QTimer *m_deadline; // the code stops working after a while

    QLabel *m_intro;
    QLabel *m_codeLabel;
    QLabel *m_status;
    QPushButton *m_copy;
    QPushButton *m_open;
    QPushButton *m_again;
};

} // namespace vetka
