#pragma once

#include "core/Accounts.h"
#include "core/SshSettings.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QTabWidget;
class QTreeWidget;

namespace vetka {

// The Settings window: appearance, which SSH program git uses, and the user's SSH keys.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    // "gitPath" helps to find ssh-keygen next to Git for Windows.
    SettingsDialog(const QString &gitPath, AccountStore *accounts, QWidget *parent = nullptr);

    // Opens the dialog on the Accounts tab.
    void showAccounts();

    // The SSH choice as saved when the dialog was accepted.
    SshConfig sshConfig() const { return m_ssh; }

    void accept() override;

private:
    QWidget *buildGeneralPage();
    QWidget *buildSshPage();
    QWidget *buildKeysPage();
    QWidget *buildAccountsPage();
    void reloadAccounts();
    void addAccount();
    void removeAccount();
    void updateSshFields();
    void reloadKeys();
    void copyPublicKey();
    void createKey();

    QString m_gitPath;
    AccountStore *m_accounts;
    QTabWidget *m_tabs;
    QTreeWidget *m_accountList;
    QPushButton *m_removeAccount;
    QLabel *m_accountMessage;
    QPushButton *m_enableStore;
    SshConfig m_ssh;
    QComboBox *m_theme;
    QRadioButton *m_systemSsh;
    QRadioButton *m_plink;
    QRadioButton *m_custom;
    QLineEdit *m_plinkPath;
    QPushButton *m_plinkBrowse;
    QLineEdit *m_customCommand;
    QTreeWidget *m_keys;
    QPushButton *m_copyKey;
    QLabel *m_keyMessage;
};

} // namespace vetka
