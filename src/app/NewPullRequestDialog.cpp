#include "NewPullRequestDialog.h"

#include "core/RepoQueue.h"

#include <QCheckBox>
#include <QComboBox>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSettings>
#include <QVBoxLayout>

namespace vetka {

NewPullRequestDialog::NewPullRequestDialog(const State &state, RepoQueue *queue, QWidget *parent)
    : QDialog(parent), m_state(state), m_queue(queue)
{
    setWindowTitle(tr("New pull request"));
    setMinimumWidth(600);

    auto *title = new QLabel(tr("New pull request"), this);
    title->setObjectName(QStringLiteral("FlowTitle"));
    auto *where = new QLabel(tr("On %1").arg(state.where), this);
    where->setObjectName(QStringLiteral("FlowNote"));

    m_from = new QComboBox(this);
    m_from->addItems(state.localBranches);
    m_from->setCurrentText(state.currentBranch);
    m_into = new QComboBox(this);
    m_into->addItems(state.remoteBranches);
    // Into where? The preferred branch, else the usual names, but never the source itself.
    for (const QString &candidate : {state.preferredTarget, QStringLiteral("develop"), QStringLiteral("main"),
                                     QStringLiteral("master")}) {
        if (!candidate.isEmpty() && candidate != state.currentBranch && state.remoteBranches.contains(candidate)) {
            m_into->setCurrentText(candidate);
            break;
        }
    }
    auto *into = new QLabel(tr("into"), this);
    into->setObjectName(QStringLiteral("FlowNote"));
    auto *branches = new QHBoxLayout;
    branches->setSpacing(10);
    branches->addWidget(m_from, 1);
    branches->addWidget(into);
    branches->addWidget(m_into, 1);

    m_notice = new QLabel(this);
    m_notice->setObjectName(QStringLiteral("PullNotice"));
    m_notice->setWordWrap(true);

    m_title = new QLineEdit(this);
    m_text = new QPlainTextEdit(this);
    m_text->setObjectName(QStringLiteral("Message"));
    m_text->setMinimumHeight(140);
    m_text->setTabChangesFocus(true);
    m_draft = new QCheckBox(tr("Create as draft"), this);
    m_draft->setToolTip(tr("A draft shows work in progress and cannot be merged until marked as ready."));
    m_browser = new QCheckBox(tr("Open in browser when created"), this);
    m_browser->setChecked(QSettings().value(QStringLiteral("pulls/openInBrowser"), true).toBool());
    auto *options = new QHBoxLayout;
    options->setSpacing(18);
    options->addWidget(m_draft);
    options->addWidget(m_browser);
    options->addStretch(1);

    auto *cancel = new QPushButton(tr("Cancel"), this);
    cancel->setObjectName(QStringLiteral("Tool"));
    cancel->setAutoDefault(false);
    m_create = new QPushButton(this);
    m_create->setObjectName(QStringLiteral("Primary"));
    m_create->setAutoDefault(false);
    connect(cancel, &QPushButton::clicked, this, &QDialog::reject);
    connect(m_create, &QPushButton::clicked, this, [this] {
        QSettings().setValue(QStringLiteral("pulls/openInBrowser"), m_browser->isChecked());
        accept();
    });
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(m_create);

    auto *grid = new QGridLayout;
    grid->setHorizontalSpacing(12);
    grid->setVerticalSpacing(8);
    grid->addWidget(new QLabel(tr("From"), this), 0, 0);
    grid->addLayout(branches, 0, 1);
    grid->addWidget(m_notice, 1, 0, 1, 2);
    grid->addWidget(new QLabel(tr("Title"), this), 2, 0);
    grid->addWidget(m_title, 2, 1);
    grid->addWidget(new QLabel(tr("Text"), this), 3, 0, Qt::AlignTop);
    grid->addWidget(m_text, 3, 1);
    grid->addLayout(options, 4, 1);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(8);
    layout->addWidget(title);
    layout->addWidget(where);
    layout->addSpacing(4);
    layout->addLayout(grid);
    layout->addSpacing(4);
    layout->addLayout(buttons);

    // textEdited fires only for typing, not when the program sets a suggestion.
    connect(m_title, &QLineEdit::textEdited, this, [this] {
        m_titleTyped = true;
        updateState();
    });
    connect(m_text, &QPlainTextEdit::textChanged, this, [this] {
        if (m_text->hasFocus())
            m_textTyped = true;
    });
    connect(m_from, &QComboBox::currentTextChanged, this, &NewPullRequestDialog::branchesChanged);
    connect(m_into, &QComboBox::currentTextChanged, this, &NewPullRequestDialog::branchesChanged);
    branchesChanged();
    m_title->setFocus();
}

NewPullRequest NewPullRequestDialog::request() const
{
    NewPullRequest request;
    request.title = m_title->text().trimmed();
    request.body = m_text->toPlainText().trimmed();
    request.sourceBranch = m_from->currentText();
    request.targetBranch = m_into->currentText();
    request.draft = m_draft->isChecked();
    return request;
}

bool NewPullRequestDialog::openInBrowser() const
{
    return m_browser->isChecked();
}

void NewPullRequestDialog::branchesChanged()
{
    const QString from = m_from->currentText();
    const QString into = m_into->currentText();
    const int generation = ++m_generation; // answers for an earlier choice are ignored
    m_hasCommits = false;
    m_needsPush = false;
    if (from.isEmpty() || into.isEmpty() || from == into) {
        m_looking = false;
        updateState();
        return;
    }
    m_looking = true;
    updateState();

    // 1. The commits the pull request would contain, oldest first.
    GitCommand log;
    log.workDir = m_state.repositoryPath;
    log.args = {QStringLiteral("log"), QStringLiteral("--reverse"), QStringLiteral("--format=%s"),
                QStringLiteral("-n"), QStringLiteral("200"),
                QStringLiteral("refs/remotes/origin/%1..refs/heads/%2").arg(into, from)};
    m_queue->run(log, this, [this, generation, from](const GitResult &result) {
        if (generation != m_generation)
            return;
        const QStringList subjects = QString::fromUtf8(result.out).split(QLatin1Char('\n'), Qt::SkipEmptyParts);
        m_hasCommits = result.ok() && !subjects.isEmpty();
        // Suggest a title and a text: one commit speaks for itself, several become a list.
        if (!m_titleTyped)
            m_title->setText(subjects.size() == 1 ? subjects.first() : pulls::titleFromBranch(from));
        if (!m_textTyped) {
            QString text;
            if (subjects.size() > 1) {
                for (const QString &subject : subjects)
                    text += QStringLiteral("- ") + subject + QLatin1Char('\n');
            }
            m_text->setPlainText(text);
        }

        // 2. Is everything on the host already? Counts the commits origin does not have.
        GitCommand count;
        count.workDir = m_state.repositoryPath;
        count.args = {QStringLiteral("rev-list"), QStringLiteral("--count"),
                      QStringLiteral("refs/remotes/origin/%1..refs/heads/%1").arg(from)};
        m_queue->run(count, this, [this, generation, from](const GitResult &result) {
            if (generation != m_generation)
                return;
            m_looking = false;
            const int unpushed = QString::fromUtf8(result.out).trimmed().toInt();
            if (!result.ok()) {
                // git knows no origin/<branch>: the branch was never pushed.
                m_needsPush = true;
                m_notice->setText(tr("%1 is not on the host yet. It is pushed first.").arg(from));
            } else if (unpushed > 0) {
                m_needsPush = true;
                m_notice->setText(unpushed == 1
                                      ? tr("%1 has 1 commit that is not pushed yet. It is pushed first.").arg(from)
                                      : tr("%1 has %2 commits that are not pushed yet. They are pushed first.")
                                            .arg(from)
                                            .arg(unpushed));
            }
            updateState();
        });
    });
}

void NewPullRequestDialog::updateState()
{
    const QString from = m_from->currentText();
    const QString into = m_into->currentText();
    QString problem;
    if (m_state.remoteBranches.isEmpty())
        problem = tr("The host has no branches yet. Push a branch first.");
    else if (from == into)
        problem = tr("Choose two different branches.");
    else if (!m_looking && !m_hasCommits)
        problem = tr("%1 has no commits that are not already in %2.").arg(from, into);
    if (!problem.isEmpty())
        m_notice->setText(problem);
    m_notice->setVisible(!problem.isEmpty() || (m_needsPush && !m_looking));
    m_create->setText(m_needsPush ? tr("Push and create pull request") : tr("Create pull request"));
    m_create->setEnabled(problem.isEmpty() && !m_looking && !m_title->text().trimmed().isEmpty());
}

} // namespace vetka
