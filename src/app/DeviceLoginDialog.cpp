#include "DeviceLoginDialog.h"

#include "HostingClient.h"

#include <QClipboard>
#include <QDesktopServices>
#include <QFontDatabase>
#include <QFontMetrics>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QLabel>
#include <QPushButton>
#include <QTimer>
#include <QVBoxLayout>

namespace vetka {

DeviceLoginDialog::DeviceLoginDialog(const QString &host, const QString &clientId, QWidget *parent)
    : QDialog(parent), m_host(host), m_clientId(clientId), m_client(new HostingClient(this)),
      m_timer(new QTimer(this)), m_deadline(new QTimer(this))
{
    const QString hostName = QUrl(host).host();
    setWindowTitle(tr("Sign in with browser"));
    setMinimumWidth(480);

    auto *title = new QLabel(tr("Sign in to %1").arg(hostName), this);
    title->setObjectName(QStringLiteral("FlowTitle"));
    m_intro = new QLabel(this);
    m_intro->setObjectName(QStringLiteral("FlowNote"));
    m_intro->setWordWrap(true);

    // The code, large and in a font where 0 and O differ.
    m_codeLabel = new QLabel(QStringLiteral("…"), this);
    m_codeLabel->setObjectName(QStringLiteral("LoginCode"));
    m_codeLabel->setAlignment(Qt::AlignCenter);
    m_codeLabel->setTextInteractionFlags(Qt::TextSelectableByMouse);
    QFont codeFont = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    codeFont.setPointSizeF(font().pointSizeF() * 2.2);
    codeFont.setBold(true);
    codeFont.setLetterSpacing(QFont::AbsoluteSpacing, 3);
    m_codeLabel->setFont(codeFont);
    // Room for the large letters plus the frame around them.
    m_codeLabel->setMinimumHeight(QFontMetrics(codeFont).height() + 40);

    const auto button = [this](const QString &text, bool primary = false) {
        auto *result = new QPushButton(text, this);
        result->setObjectName(primary ? QStringLiteral("Primary") : QStringLiteral("Tool"));
        result->setAutoDefault(false);
        return result;
    };
    m_copy = button(tr("Copy code"));
    m_open = button(tr("Open %1 ↗").arg(hostName), true);
    m_again = button(tr("Get a new code"));
    QPushButton *cancel = button(tr("Cancel"));
    connect(m_copy, &QPushButton::clicked, this, [this] {
        QGuiApplication::clipboard()->setText(m_code.userCode);
        m_copy->setText(tr("Copied"));
    });
    connect(m_open, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl(m_code.verificationUrl)); });
    connect(m_again, &QPushButton::clicked, this, &DeviceLoginDialog::start);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);

    m_status = new QLabel(this);
    m_status->setObjectName(QStringLiteral("FlowNote"));
    m_status->setWordWrap(true);

    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addWidget(m_copy);
    buttons->addWidget(m_again);
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(m_open);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);
    layout->addWidget(title);
    layout->addWidget(m_intro);
    layout->addWidget(m_codeLabel);
    layout->addWidget(m_status);
    layout->addSpacing(4);
    layout->addLayout(buttons);

    // The texts change while the window is open; keep room for them from the start.
    m_intro->setMinimumHeight(fontMetrics().lineSpacing() * 2 + 2);
    m_status->setMinimumHeight(fontMetrics().lineSpacing() * 2 + 2);
    m_status->setAlignment(Qt::AlignLeft | Qt::AlignTop);

    m_timer->setSingleShot(true);
    m_deadline->setSingleShot(true);
    connect(m_timer, &QTimer::timeout, this, &DeviceLoginDialog::ask);
    connect(m_deadline, &QTimer::timeout, this,
            [this] { fail(tr("The code was not used in time. Get a new one to try again.")); });
    start();
}

void DeviceLoginDialog::start()
{
    m_timer->stop();
    m_deadline->stop();
    m_code = DeviceCode();
    m_codeLabel->setText(QStringLiteral("…"));
    m_intro->setText(tr("Asking %1 for a code…").arg(QUrl(m_host).host()));
    m_status->clear();
    m_copy->setEnabled(false);
    m_copy->setText(tr("Copy code"));
    m_open->setEnabled(false);
    m_again->hide();
    m_client->requestDeviceCode(m_host, m_clientId, [this](const DeviceCode &code) {
        if (!code.valid()) {
            m_intro->setText(tr("The sign-in could not be started."));
            fail(code.error);
            return;
        }
        showCode(code);
    });
}

void DeviceLoginDialog::showCode(const DeviceCode &code)
{
    m_code = code;
    m_intervalSeconds = code.intervalSeconds;
    m_codeLabel->setText(code.userCode);
    m_intro->setText(tr("Open %1 with the button below, type this code on the page, and approve Vetka there. "
                        "This window closes by itself when that is done.")
                         .arg(QUrl(m_host).host()));
    m_status->setText(tr("Waiting for your approval in the browser…"));
    m_copy->setEnabled(true);
    m_open->setEnabled(true);
    m_open->setFocus();
    // The code is ready to paste without another click.
    QGuiApplication::clipboard()->setText(code.userCode);
    m_copy->setText(tr("Copied"));
    m_deadline->start(code.expiresInSeconds * 1000);
    m_timer->start(m_intervalSeconds * 1000);
}

void DeviceLoginDialog::ask()
{
    const QString asked = m_code.deviceCode;
    m_client->askDeviceToken(m_host, m_clientId, asked, [this, asked](const DeviceTokenAnswer &answer) {
        if (asked != m_code.deviceCode)
            return; // the answer belongs to an older code
        using State = DeviceTokenAnswer::State;
        switch (answer.state) {
        case State::Granted:
            m_token = answer.token;
            accept();
            return;
        case State::SlowDown:
            // The host wants more time between questions.
            m_intervalSeconds = answer.intervalSeconds > 0 ? answer.intervalSeconds : m_intervalSeconds + 5;
            [[fallthrough]];
        case State::Pending:
            m_timer->start(m_intervalSeconds * 1000);
            return;
        case State::Denied:
        case State::Expired:
        case State::Failed:
            fail(answer.message);
            return;
        }
    });
}

void DeviceLoginDialog::fail(const QString &text)
{
    m_timer->stop();
    m_deadline->stop();
    m_code = DeviceCode();
    m_codeLabel->setText(QStringLiteral("—"));
    m_status->setText(text);
    m_copy->setEnabled(false);
    m_open->setEnabled(false);
    m_again->show();
}

} // namespace vetka
