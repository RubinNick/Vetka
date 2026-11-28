#pragma once

#include "core/SshSettings.h"

#include <QDialog>

class QComboBox;
class QLabel;
class QLineEdit;
class QPushButton;
class QRadioButton;
class QTreeWidget;

namespace vetka {

// The Settings window: appearance, which SSH program git uses, and the user's SSH keys.
class SettingsDialog : public QDialog {
    Q_OBJECT
public:
    // "gitPath" helps to find ssh-keygen next to Git for Windows.
    explicit SettingsDialog(const QString &gitPath, QWidget *parent = nullptr);

    // The SSH choice as saved when the dialog was accepted.
    SshConfig sshConfig() const { return m_ssh; }

    void accept() override;

private:
    QWidget *buildGeneralPage();
    QWidget *buildSshPage();
    QWidget *buildKeysPage();
    void updateSshFields();
    void reloadKeys();
    void copyPublicKey();
    void createKey();

    QString m_gitPath;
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
