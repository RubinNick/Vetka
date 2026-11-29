#pragma once

#include "core/Author.h"

#include <QDialog>

class QLineEdit;
class QPushButton;
class QRadioButton;

namespace vetka {

// Asks which name and email go into the commits of one repository: the user's default, or an
// author of its own (for example a work identity in a work repository).
class AuthorDialog : public QDialog {
    Q_OBJECT
public:
    AuthorDialog(const AuthorSettings &settings, const QString &repositoryName, QWidget *parent = nullptr);

    // True when the repository gets its own author; false when it follows the default.
    bool perRepository() const;
    // The author typed for the chosen option.
    Author author() const;

private:
    void updateState();

    QRadioButton *m_useDefault;
    QRadioButton *m_useOwn;
    QLineEdit *m_defaultName;
    QLineEdit *m_defaultEmail;
    QLineEdit *m_ownName;
    QLineEdit *m_ownEmail;
    QPushButton *m_save;
};

} // namespace vetka
