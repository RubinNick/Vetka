#include "SettingsDialog.h"

#include "DeviceLoginDialog.h"

#include "HostingClient.h"
#include "Theme.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
#include <QEventLoop>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QProcess>
#include <QPushButton>
#include <QRadioButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <QUrl>
#include <QVBoxLayout>

namespace vetka {

namespace {

QLabel *hint(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setWordWrap(true);
    label->setEnabled(false); // drawn in the quieter "disabled" colour
    return label;
}

} // namespace

SettingsDialog::SettingsDialog(const QString &gitPath, AccountStore *accounts, QWidget *parent)
    : QDialog(parent), m_gitPath(gitPath), m_accounts(accounts), m_ssh(SshConfig::load())
{
    setWindowTitle(tr("Settings"));
    setMinimumSize(620, 440);

    auto *tabs = new QTabWidget(this);
    m_tabs = tabs;
    tabs->addTab(buildGeneralPage(), tr("General"));
    tabs->addTab(buildAccountsPage(), tr("Accounts"));
    tabs->addTab(buildSshPage(), tr("SSH client"));
    tabs->addTab(buildKeysPage(), tr("SSH keys"));

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &SettingsDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &SettingsDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addWidget(tabs, 1);
    layout->addWidget(buttons);
}

QWidget *SettingsDialog::buildGeneralPage()
{
    auto *page = new QWidget(this);
    m_theme = new QComboBox(page);
    m_theme->addItem(tr("Same as the system"), static_cast<int>(Theme::Mode::System));
    m_theme->addItem(tr("Light"), static_cast<int>(Theme::Mode::Light));
    m_theme->addItem(tr("Dark"), static_cast<int>(Theme::Mode::Dark));
    m_theme->setCurrentIndex(m_theme->findData(static_cast<int>(Theme::mode())));

    auto *form = new QFormLayout(page);
    form->setContentsMargins(16, 16, 16, 16);
    form->addRow(tr("Theme"), m_theme);
    return page;
}

void SettingsDialog::showAccounts()
{
    m_tabs->setCurrentIndex(1);
}

QWidget *SettingsDialog::buildAccountsPage()
{
    auto *page = new QWidget(this);
    m_accountList = new QTreeWidget(page);
    m_accountList->setRootIsDecorated(false);
    m_accountList->setHeaderLabels({tr("User"), tr("Name"), tr("Host"), tr("Type")});
    m_accountList->setColumnWidth(0, 140);
    m_accountList->setColumnWidth(1, 150);
    m_accountList->setColumnWidth(2, 170);

    auto *add = new QPushButton(tr("Add account…"), page);
    m_removeAccount = new QPushButton(tr("Remove"), page);
    connect(add, &QPushButton::clicked, this, &SettingsDialog::addAccount);
    connect(m_removeAccount, &QPushButton::clicked, this, &SettingsDialog::removeAccount);
    connect(m_accountList, &QTreeWidget::itemSelectionChanged, this,
            [this] { m_removeAccount->setEnabled(m_accountList->currentItem() != nullptr); });

    m_accountMessage = hint(QString(), page);
    m_enableStore = new QPushButton(tr("Let git remember tokens in a file"), page);
    m_enableStore->setToolTip(tr("Runs: git config --global credential.helper store"));
    connect(m_enableStore, &QPushButton::clicked, this, [this] {
        const auto choice = QMessageBox::question(
            this, tr("Remember tokens"),
            tr("This turns on git's simple built-in store for your user account. Tokens are then saved "
               "unencrypted in the file .git-credentials in your home folder.\n\nA keyring helper such as "
               "libsecret or Git Credential Manager is safer if you can install one. Turn the simple store on?"));
        if (choice != QMessageBox::Yes)
            return;
        QProcess::execute(m_gitPath, {QStringLiteral("config"), QStringLiteral("--global"),
                                      QStringLiteral("credential.helper"), QStringLiteral("store")});
        reloadAccounts();
    });

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(add);
    buttons->addWidget(m_removeAccount);
    buttons->addStretch(1);
    buttons->addWidget(m_enableStore);

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->addWidget(new QLabel(tr("Accounts at GitHub, GitLab, Bitbucket and other hosts:"), page));
    layout->addWidget(m_accountList, 1);
    layout->addLayout(buttons);
    layout->addWidget(m_accountMessage);
    reloadAccounts();
    return page;
}

void SettingsDialog::reloadAccounts()
{
    m_accountList->clear();
    const QList<Account> accounts = m_accounts->accounts();
    for (const Account &account : accounts) {
        const QString type = account.kind == Account::Kind::GitHub      ? QStringLiteral("GitHub")
                             : account.kind == Account::Kind::GitLab    ? QStringLiteral("GitLab")
                             : account.kind == Account::Kind::Bitbucket ? QStringLiteral("Bitbucket")
                                                                        : tr("Other");
        auto *item = new QTreeWidgetItem(m_accountList, {account.username, account.name, QUrl(account.host).host(), type});
        item->setData(0, Qt::UserRole, account.id());
    }
    m_removeAccount->setEnabled(m_accountList->currentItem() != nullptr);

    const QString helper = GitCredentials(m_gitPath).helper();
    const bool canRemember = !helper.isEmpty();
    m_enableStore->setVisible(!canRemember && !m_gitPath.isEmpty());
    m_accountMessage->setText(canRemember
                                  ? tr("Tokens are kept by git's credential helper (%1). Vetka's own files hold "
                                       "no secrets.").arg(helper)
                                  : tr("Git has no credential helper set up on this computer, so tokens cannot be "
                                       "remembered yet."));
}

void SettingsDialog::removeAccount()
{
    const QTreeWidgetItem *item = m_accountList->currentItem();
    if (!item)
        return;
    const QString id = item->data(0, Qt::UserRole).toString();
    const QList<Account> accounts = m_accounts->accounts();
    for (const Account &account : accounts) {
        if (account.id() != id)
            continue;
        const auto choice = QMessageBox::question(this, tr("Remove account"),
                                                  tr("Remove %1 and forget its token on this computer?").arg(account.label()));
        if (choice != QMessageBox::Yes)
            return;
        GitCredentials(m_gitPath).erase(account);
        m_accounts->remove(id);
    }
    reloadAccounts();
}

void SettingsDialog::addAccount()
{
    QDialog dialog(this);
    dialog.setWindowTitle(tr("Add account"));
    dialog.setMinimumWidth(520);

    auto *type = new QComboBox(&dialog);
    type->addItem(QStringLiteral("GitHub"), static_cast<int>(Account::Kind::GitHub));
    type->addItem(QStringLiteral("GitLab"), static_cast<int>(Account::Kind::GitLab));
    type->addItem(QStringLiteral("Bitbucket"), static_cast<int>(Account::Kind::Bitbucket));
    type->addItem(tr("Other host"), static_cast<int>(Account::Kind::Other));
    auto *host = new QLineEdit(&dialog);
    auto *login = new QLineEdit(&dialog);
    auto *loginLabel = new QLabel(&dialog);
    auto *token = new QLineEdit(&dialog);
    token->setEchoMode(QLineEdit::Password);
    auto *tokenLabel = new QLabel(&dialog);
    // Signing in through the browser, where the host offers it; the token field stays as the other way.
    auto *browser = new QPushButton(tr("Sign in with browser…"), &dialog);
    browser->setObjectName(QStringLiteral("Primary"));
    browser->setAutoDefault(false);
    auto *browserNote = hint(tr("or paste a token below"), &dialog);
    auto *browserRow = new QWidget(&dialog);
    auto *browserLayout = new QHBoxLayout(browserRow);
    browserLayout->setContentsMargins(0, 0, 0, 0);
    browserLayout->addWidget(browser);
    browserLayout->addWidget(browserNote, 1);
    auto *browserLabel = new QLabel(tr("Sign in"), &dialog);
    auto *message = hint(QString(), &dialog);
    message->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    QPushButton *add = buttons->addButton(tr("Add"), QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto *form = new QFormLayout;
    form->addRow(tr("Type"), type);
    form->addRow(tr("Host"), host);
    form->addRow(loginLabel, login);
    form->addRow(browserLabel, browserRow);
    form->addRow(tokenLabel, token);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addLayout(form);
    layout->addWidget(message);
    layout->addWidget(buttons);

    const auto kindNow = [type] { return static_cast<Account::Kind>(type->currentData().toInt()); };
    // Each host calls its tokens something else and makes them in a different place.
    const auto adapt = [&] {
        const Account::Kind kind = kindNow();
        const bool needsLogin = kind == Account::Kind::Bitbucket || kind == Account::Kind::Other;
        login->setVisible(needsLogin);
        loginLabel->setVisible(needsLogin);
        switch (kind) {
        case Account::Kind::GitHub:
            host->setText(QStringLiteral("https://github.com"));
            tokenLabel->setText(tr("Personal access token"));
            message->setText(tr("Create the token on GitHub under Settings > Developer settings > Personal "
                                "access tokens. It needs the \"repo\" permission, and \"workflow\" if you push "
                                "workflow files."));
            break;
        case Account::Kind::GitLab:
            host->setText(QStringLiteral("https://gitlab.com"));
            tokenLabel->setText(tr("Personal access token"));
            message->setText(tr("Create the token in GitLab under Preferences > Access tokens, with the scopes "
                                "\"read_api\" and \"write_repository\"."));
            break;
        case Account::Kind::Bitbucket:
            host->setText(QStringLiteral("https://bitbucket.org"));
            loginLabel->setText(tr("E-mail or user name"));
            tokenLabel->setText(tr("API token or app password"));
            message->setText(tr("With an Atlassian API token, type your Atlassian e-mail address. With an app "
                                "password, type your Bitbucket user name. The token needs read access to your "
                                "account and read and write access to repositories."));
            break;
        case Account::Kind::Other:
            host->clear();
            host->setPlaceholderText(QStringLiteral("https://git.example.com"));
            loginLabel->setText(tr("User name"));
            tokenLabel->setText(tr("Password or token"));
            message->setText(tr("For any other git server reached over HTTPS. Vetka cannot check the sign-in "
                                "here; git will report a wrong password on the first fetch or push."));
            break;
        }
    };
    connect(type, &QComboBox::currentIndexChanged, &dialog, adapt);
    adapt();
    // The browser way exists only where Vetka is registered (github.com), so the row follows
    // the type and the host address.
    const auto offerBrowser = [&] {
        const bool offered = kindNow() == Account::Kind::GitHub
                             && !devicelogin::clientId(Account::normalizeHost(host->text())).isEmpty();
        browserLabel->setVisible(offered);
        browserRow->setVisible(offered);
    };
    connect(type, &QComboBox::currentIndexChanged, &dialog, offerBrowser);
    connect(host, &QLineEdit::textChanged, &dialog, offerBrowser);
    offerBrowser();

    HostingClient client;
    connect(add, &QPushButton::clicked, &dialog, [&] {
        Account draft;
        draft.kind = kindNow();
        draft.host = Account::normalizeHost(host->text());
        const QString secret = token->text().trimmed();
        if (draft.host.isEmpty() || secret.isEmpty() || (login->isVisible() && login->text().trimmed().isEmpty())) {
            message->setText(tr("Fill in every field first."));
            return;
        }
        const auto finish = [&](const Account &account) {
            QString error;
            if (!GitCredentials(m_gitPath).store(account, secret, &error)) {
                message->setText(tr("Git could not save the token. %1").arg(error));
                return;
            }
            m_accounts->add(account);
            dialog.accept();
        };

        if (!hosting::supportsApi(draft.kind)) {
            draft.username = login->text().trimmed();
            finish(draft);
            return;
        }
        if (draft.kind == Account::Kind::Bitbucket) {
            draft.apiLogin = login->text().trimmed();
            draft.username = draft.apiLogin; // replaced by the real user name from the host's answer
        }
        // Ask the host who this token belongs to, and wait here until it answers.
        add->setEnabled(false);
        message->setText(tr("Checking the token with %1…").arg(QUrl(draft.host).host()));
        QEventLoop wait;
        bool ok = false;
        Account checked;
        QString error;
        client.verify(draft, secret, [&](bool success, const Account &account, const QString &problem) {
            ok = success;
            checked = account;
            error = problem;
            wait.quit();
        });
        wait.exec();
        add->setEnabled(true);
        if (!ok) {
            message->setText(error);
            return;
        }
        finish(checked);
    });

    connect(browser, &QPushButton::clicked, &dialog, [&] {
        const QString address = Account::normalizeHost(host->text());
        DeviceLoginDialog login(address, devicelogin::clientId(address), &dialog);
        if (login.exec() != QDialog::Accepted)
            return;
        // The token goes the same way as a pasted one: checked with the host, then stored.
        token->setText(login.token());
        add->click();
    });

    if (dialog.exec() == QDialog::Accepted)
        reloadAccounts();
}

QWidget *SettingsDialog::buildSshPage()
{
    auto *page = new QWidget(this);
    m_systemSsh = new QRadioButton(tr("OpenSSH (recommended)"), page);
    m_plink = new QRadioButton(tr("PuTTY plink"), page);
    m_custom = new QRadioButton(tr("Custom command"), page);
    m_plinkPath = new QLineEdit(m_ssh.plinkPath, page);
    m_plinkPath->setPlaceholderText(tr("Path of plink.exe"));
    m_plinkBrowse = new QPushButton(tr("Browse…"), page);
    m_customCommand = new QLineEdit(m_ssh.customCommand, page);
    m_customCommand->setPlaceholderText(QStringLiteral("ssh -i ~/.ssh/my_key"));

    m_systemSsh->setChecked(m_ssh.client == SshConfig::Client::System);
    m_plink->setChecked(m_ssh.client == SshConfig::Client::Plink);
    m_custom->setChecked(m_ssh.client == SshConfig::Client::Custom);
    for (QRadioButton *button : {m_systemSsh, m_plink, m_custom})
        connect(button, &QRadioButton::toggled, this, &SettingsDialog::updateSshFields);
    connect(m_plinkBrowse, &QPushButton::clicked, this, [this] {
        const QString file = QFileDialog::getOpenFileName(this, tr("Find plink"), m_plinkPath->text());
        if (!file.isEmpty())
            m_plinkPath->setText(QDir::toNativeSeparators(file));
    });

    auto *plinkRow = new QHBoxLayout;
    plinkRow->setContentsMargins(24, 0, 0, 0);
    plinkRow->addWidget(m_plinkPath, 1);
    plinkRow->addWidget(m_plinkBrowse);
    auto *customRow = new QHBoxLayout;
    customRow->setContentsMargins(24, 0, 0, 0);
    customRow->addWidget(m_customCommand, 1);

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->setSpacing(8);
    layout->addWidget(new QLabel(tr("Program that git uses for SSH connections:"), page));
    layout->addWidget(m_systemSsh);
    layout->addWidget(hint(tr("Uses the ssh program and the keys in your .ssh folder. Works with ssh-agent "
                              "on every system."),
                           page));
    layout->addSpacing(6);
    layout->addWidget(m_plink);
    layout->addLayout(plinkRow);
    layout->addWidget(hint(tr("Uses the keys loaded in Pageant. Connect to a new server once with PuTTY "
                              "first, so its host key is known."),
                           page));
    layout->addSpacing(6);
    layout->addWidget(m_custom);
    layout->addLayout(customRow);
    layout->addWidget(hint(tr("The command is passed to git as GIT_SSH_COMMAND."), page));
    layout->addStretch(1);
    updateSshFields();
    return page;
}

void SettingsDialog::updateSshFields()
{
    m_plinkPath->setEnabled(m_plink->isChecked());
    m_plinkBrowse->setEnabled(m_plink->isChecked());
    m_customCommand->setEnabled(m_custom->isChecked());
}

QWidget *SettingsDialog::buildKeysPage()
{
    auto *page = new QWidget(this);
    m_keys = new QTreeWidget(page);
    m_keys->setRootIsDecorated(false);
    m_keys->setHeaderLabels({tr("Key"), tr("Type"), tr("Comment")});
    m_keys->header()->setStretchLastSection(true);
    m_keys->setColumnWidth(0, 190);
    m_keys->setColumnWidth(1, 110);

    m_copyKey = new QPushButton(tr("Copy public key"), page);
    m_copyKey->setToolTip(tr("Copy the public half to paste it into GitHub, GitLab or another host"));
    auto *create = new QPushButton(tr("New key…"), page);
    auto *folder = new QPushButton(tr("Open folder"), page);
    auto *reload = new QPushButton(tr("Refresh"), page);
    connect(m_copyKey, &QPushButton::clicked, this, &SettingsDialog::copyPublicKey);
    connect(create, &QPushButton::clicked, this, &SettingsDialog::createKey);
    connect(reload, &QPushButton::clicked, this, &SettingsDialog::reloadKeys);
    connect(folder, &QPushButton::clicked, this, [] {
        QDir().mkpath(ssh::defaultKeyFolder());
        QDesktopServices::openUrl(QUrl::fromLocalFile(ssh::defaultKeyFolder()));
    });
    connect(m_keys, &QTreeWidget::itemSelectionChanged, this,
            [this] { m_copyKey->setEnabled(m_keys->currentItem() != nullptr); });
    connect(m_keys, &QTreeWidget::itemDoubleClicked, this, &SettingsDialog::copyPublicKey);

    auto *buttons = new QHBoxLayout;
    buttons->addWidget(m_copyKey);
    buttons->addWidget(create);
    buttons->addStretch(1);
    buttons->addWidget(reload);
    buttons->addWidget(folder);

    m_keyMessage = hint(QString(), page);

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(16, 16, 16, 16);
    layout->addWidget(new QLabel(tr("Keys in %1").arg(QDir::toNativeSeparators(ssh::defaultKeyFolder())), page));
    layout->addWidget(m_keys, 1);
    layout->addLayout(buttons);
    layout->addWidget(m_keyMessage);
    reloadKeys();
    return page;
}

void SettingsDialog::reloadKeys()
{
    m_keys->clear();
    const QList<SshKey> keys = ssh::listKeys(ssh::defaultKeyFolder());
    for (const SshKey &key : keys) {
        auto *item = new QTreeWidgetItem(m_keys, {key.name, key.type.mid(key.type.indexOf(QLatin1Char('-')) + 1),
                                                  key.comment});
        item->setData(0, Qt::UserRole, key.publicText);
        item->setToolTip(0, QDir::toNativeSeparators(key.publicPath));
        if (!key.hasPrivateKey)
            item->setToolTip(2, tr("Only the public half is in the folder."));
    }
    if (m_keys->topLevelItemCount() > 0)
        m_keys->setCurrentItem(m_keys->topLevelItem(0));
    m_copyKey->setEnabled(m_keys->currentItem() != nullptr);
    m_keyMessage->setText(keys.isEmpty() ? tr("No keys yet. Create one, then add its public half to your host.")
                                         : QString());
}

void SettingsDialog::copyPublicKey()
{
    const QTreeWidgetItem *item = m_keys->currentItem();
    if (!item)
        return;
    QApplication::clipboard()->setText(item->data(0, Qt::UserRole).toString());
    m_keyMessage->setText(tr("The public key of %1 is on the clipboard.").arg(item->text(0)));
}

void SettingsDialog::createKey()
{
    const QString keygen = ssh::findKeygen(m_gitPath);
    if (keygen.isEmpty()) {
        QMessageBox::warning(this, tr("New key"),
                             tr("The ssh-keygen program was not found. It comes with OpenSSH and with Git."));
        return;
    }

    // Suggest a file name that is not taken yet.
    const QDir folder(ssh::defaultKeyFolder());
    QString suggestion = QStringLiteral("id_ed25519");
    for (int i = 2; folder.exists(suggestion) || folder.exists(suggestion + QStringLiteral(".pub")); ++i)
        suggestion = QStringLiteral("id_ed25519_%1").arg(i);

    QDialog dialog(this);
    dialog.setWindowTitle(tr("New SSH key"));
    dialog.setMinimumWidth(440);
    auto *name = new QLineEdit(suggestion, &dialog);
    auto *comment = new QLineEdit(&dialog);
    comment->setPlaceholderText(tr("for example your e-mail address"));
    auto *passphrase = new QLineEdit(&dialog);
    passphrase->setEchoMode(QLineEdit::Password);
    auto *repeat = new QLineEdit(&dialog);
    repeat->setEchoMode(QLineEdit::Password);
    auto *message = hint(tr("A passphrase protects the key if the file is ever copied. It may be left empty."),
                         &dialog);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, &dialog);
    QPushButton *create = buttons->addButton(tr("Create"), QDialogButtonBox::AcceptRole);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);

    auto *form = new QFormLayout;
    form->addRow(tr("File name"), name);
    form->addRow(tr("Comment"), comment);
    form->addRow(tr("Passphrase"), passphrase);
    form->addRow(tr("Repeat passphrase"), repeat);
    auto *layout = new QVBoxLayout(&dialog);
    layout->addLayout(form);
    layout->addWidget(message);
    layout->addWidget(buttons);

    connect(create, &QPushButton::clicked, &dialog, [&] {
        const QString file = name->text().trimmed();
        if (file.isEmpty() || file.contains(QLatin1Char('/')) || file.contains(QLatin1Char('\\'))) {
            message->setText(tr("Type a plain file name, without a folder."));
            return;
        }
        if (folder.exists(file) || folder.exists(file + QStringLiteral(".pub"))) {
            message->setText(tr("A key with this name already exists. Vetka never overwrites a key."));
            return;
        }
        if (passphrase->text() != repeat->text()) {
            message->setText(tr("The two passphrases are different."));
            return;
        }
        QDir().mkpath(folder.path());
#ifndef Q_OS_WIN
        // OpenSSH refuses keys in a folder that other users can read.
        QFile::setPermissions(folder.path(), QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner);
#endif
        QProcess process;
        process.start(keygen, ssh::keygenArguments(folder.filePath(file), comment->text().trimmed(),
                                                   passphrase->text()));
        if (!process.waitForFinished(30000) || process.exitStatus() != QProcess::NormalExit
            || process.exitCode() != 0) {
            const QString error = QString::fromLocal8Bit(process.readAllStandardError()).trimmed();
            message->setText(error.isEmpty() ? tr("ssh-keygen could not create the key.") : error);
            return;
        }
        dialog.accept();
    });

    if (dialog.exec() != QDialog::Accepted)
        return;
    reloadKeys();
    for (int i = 0; i < m_keys->topLevelItemCount(); ++i) {
        if (m_keys->topLevelItem(i)->text(0) == name->text().trimmed())
            m_keys->setCurrentItem(m_keys->topLevelItem(i));
    }
    copyPublicKey();
    m_keyMessage->setText(tr("Key created. Its public half is on the clipboard: paste it into your host's "
                             "SSH keys page."));
}

void SettingsDialog::accept()
{
    m_ssh.client = m_plink->isChecked()    ? SshConfig::Client::Plink
                   : m_custom->isChecked() ? SshConfig::Client::Custom
                                           : SshConfig::Client::System;
    m_ssh.plinkPath = m_plinkPath->text().trimmed();
    m_ssh.customCommand = m_customCommand->text().trimmed();
    if (m_ssh.client == SshConfig::Client::Plink && !QFileInfo::exists(m_ssh.plinkPath)) {
        QMessageBox::warning(this, tr("Settings"), tr("The plink program was not found at the path you typed."));
        return;
    }
    if (m_ssh.client == SshConfig::Client::Custom && m_ssh.customCommand.isEmpty()) {
        QMessageBox::warning(this, tr("Settings"), tr("Type the custom SSH command, or choose another client."));
        return;
    }
    m_ssh.save();
    Theme::setMode(static_cast<Theme::Mode>(m_theme->currentData().toInt()));
    QDialog::accept();
}

} // namespace vetka
