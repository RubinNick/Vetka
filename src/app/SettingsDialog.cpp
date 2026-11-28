#include "SettingsDialog.h"

#include "Theme.h"

#include <QApplication>
#include <QClipboard>
#include <QComboBox>
#include <QDesktopServices>
#include <QDialogButtonBox>
#include <QDir>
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

SettingsDialog::SettingsDialog(const QString &gitPath, QWidget *parent)
    : QDialog(parent), m_gitPath(gitPath), m_ssh(SshConfig::load())
{
    setWindowTitle(tr("Settings"));
    setMinimumSize(620, 440);

    auto *tabs = new QTabWidget(this);
    tabs->addTab(buildGeneralPage(), tr("General"));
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
