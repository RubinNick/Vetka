#include "AuthorDialog.h"

#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QVBoxLayout>

namespace vetka {

AuthorDialog::AuthorDialog(const AuthorSettings &settings, const QString &repositoryName, QWidget *parent)
    : QDialog(parent),
      m_useDefault(new QRadioButton(tr("Use my default author"), this)),
      m_useOwn(new QRadioButton(tr("Use a different author only in \"%1\"").arg(repositoryName), this)),
      m_defaultName(new QLineEdit(settings.global.name, this)),
      m_defaultEmail(new QLineEdit(settings.global.email, this)),
      m_ownName(new QLineEdit(this)),
      m_ownEmail(new QLineEdit(this))
{
    setWindowTitle(tr("Commit author"));
    setMinimumWidth(460);

    // A repository may override only the name or only the email; show what is really in effect.
    const Author own = settings.usesRepositoryAuthor() ? settings.effective() : Author();
    m_ownName->setText(own.name);
    m_ownEmail->setText(own.email);
    for (QLineEdit *name : {m_defaultName, m_ownName})
        name->setPlaceholderText(tr("Name"));
    for (QLineEdit *email : {m_defaultEmail, m_ownEmail})
        email->setPlaceholderText(tr("Email"));

    auto *intro = new QLabel(tr("This name and email are written into every commit you make here."), this);
    intro->setWordWrap(true);

    // A form with the fields indented below their option.
    const auto fields = [this](QLineEdit *name, QLineEdit *email) {
        auto *form = new QFormLayout;
        form->setContentsMargins(24, 0, 0, 8);
        form->addRow(tr("Name"), name);
        form->addRow(tr("Email"), email);
        return form;
    };
    auto *defaultHint = new QLabel(tr("The default is shared by all repositories that have no author of their own."), this);
    defaultHint->setWordWrap(true);
    defaultHint->setEnabled(false); // greyed: a side note
    defaultHint->setContentsMargins(24, 0, 0, 0);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Save | QDialogButtonBox::Cancel, this);
    m_save = buttons->button(QDialogButtonBox::Save);
    connect(buttons, &QDialogButtonBox::accepted, this, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->setSpacing(8);
    layout->addWidget(intro);
    layout->addSpacing(4);
    layout->addWidget(m_useDefault);
    layout->addLayout(fields(m_defaultName, m_defaultEmail));
    layout->addWidget(defaultHint);
    layout->addSpacing(6);
    layout->addWidget(m_useOwn);
    layout->addLayout(fields(m_ownName, m_ownEmail));
    layout->addStretch(1);
    layout->addWidget(buttons);

    (settings.usesRepositoryAuthor() ? m_useOwn : m_useDefault)->setChecked(true);
    connect(m_useDefault, &QRadioButton::toggled, this, &AuthorDialog::updateState);
    for (QLineEdit *edit : {m_defaultName, m_defaultEmail, m_ownName, m_ownEmail})
        connect(edit, &QLineEdit::textChanged, this, &AuthorDialog::updateState);
    updateState();
    (perRepository() ? m_ownName : m_defaultName)->setFocus();
}

bool AuthorDialog::perRepository() const
{
    return m_useOwn->isChecked();
}

Author AuthorDialog::author() const
{
    const bool own = perRepository();
    return Author{(own ? m_ownName : m_defaultName)->text().trimmed(),
                  (own ? m_ownEmail : m_defaultEmail)->text().trimmed()};
}

void AuthorDialog::updateState()
{
    const bool own = perRepository();
    m_defaultName->setEnabled(!own);
    m_defaultEmail->setEnabled(!own);
    m_ownName->setEnabled(own);
    m_ownEmail->setEnabled(own);
    // Git needs both parts to make a commit.
    const Author chosen = author();
    m_save->setEnabled(!chosen.name.isEmpty() && !chosen.email.isEmpty());
}

} // namespace vetka
