#include "GitFlowDialog.h"

#include <QCheckBox>
#include <QComboBox>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QStackedWidget>
#include <QVBoxLayout>

namespace vetka {

namespace {

QString kindWord(FlowKind kind)
{
    switch (kind) {
    case FlowKind::Feature:
        return GitFlowDialog::tr("feature");
    case FlowKind::Release:
        return GitFlowDialog::tr("release");
    case FlowKind::Hotfix:
        return GitFlowDialog::tr("hotfix");
    case FlowKind::None:
        break;
    }
    return {};
}

// A grey side note.
QLabel *note(const QString &text, QWidget *parent)
{
    auto *label = new QLabel(text, parent);
    label->setObjectName(QStringLiteral("FlowNote"));
    label->setWordWrap(true);
    return label;
}

// A box with a thin border that groups one action.
QFrame *card(QWidget *parent, const char *name = "FlowCard")
{
    auto *frame = new QFrame(parent);
    frame->setObjectName(QLatin1String(name));
    return frame;
}

QPushButton *button(const QString &text, QWidget *parent, bool primary = false)
{
    auto *result = new QPushButton(text, parent);
    result->setObjectName(primary ? QStringLiteral("Primary") : QStringLiteral("Tool"));
    result->setAutoDefault(false); // Enter in a text field must not press some other button
    return result;
}

} // namespace

GitFlowDialog::GitFlowDialog(const State &state, QWidget *parent)
    : QDialog(parent), m_state(state), m_pages(new QStackedWidget(this))
{
    setWindowTitle(tr("Git-flow"));
    setMinimumWidth(620);

    m_pages->addWidget(buildSetupPage());
    m_pages->addWidget(buildMainPage());
    m_pages->setCurrentIndex(m_state.settings.configured ? 1 : 0);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->addWidget(m_pages);
}

// --- Setup ---------------------------------------------------------------------------------------

QWidget *GitFlowDialog::buildSetupPage()
{
    auto *page = new QWidget(this);
    const FlowSettings &settings = m_state.settings;

    auto *intro = note(tr("Git-flow keeps finished work on a main line and work in progress on a development "
                          "branch. Features, releases and hotfixes get branches of their own with these prefixes."),
                       page);

    m_main = new QComboBox(page);
    m_develop = new QComboBox(page);
    for (QComboBox *box : {m_main, m_develop}) {
        box->setEditable(true);
        box->addItems(m_state.localBranches);
    }
    // Suggest what the repository already has: "main" or the older "master".
    QString main = settings.mainBranch;
    if (!settings.configured && !m_state.localBranches.contains(main) && m_state.localBranches.contains(QStringLiteral("master")))
        main = QStringLiteral("master");
    m_main->setCurrentText(main);
    m_develop->setCurrentText(settings.developBranch);

    m_featurePrefix = new QLineEdit(settings.featurePrefix, page);
    m_releasePrefix = new QLineEdit(settings.releasePrefix, page);
    m_hotfixPrefix = new QLineEdit(settings.hotfixPrefix, page);
    m_tagPrefix = new QLineEdit(settings.versionTagPrefix, page);
    m_tagPrefix->setPlaceholderText(tr("none, for example v"));

    auto *form = new QFormLayout;
    form->setVerticalSpacing(8);
    form->addRow(tr("Main line (released work)"), m_main);
    form->addRow(tr("Development branch"), m_develop);
    form->addRow(tr("Feature branches start with"), m_featurePrefix);
    form->addRow(tr("Release branches start with"), m_releasePrefix);
    form->addRow(tr("Hotfix branches start with"), m_hotfixPrefix);
    form->addRow(tr("Version tags start with"), m_tagPrefix);

    auto *hint = note(tr("The development branch is created from the main line when it does not exist yet. "
                         "The setup is stored in this repository only."),
                      page);
    m_setupProblem = new QLabel(page);
    m_setupProblem->setObjectName(QStringLiteral("FlowProblem"));
    m_setupProblem->setWordWrap(true);
    m_setupProblem->hide();

    QPushButton *save = button(settings.configured ? tr("Save setup") : tr("Set up git-flow"), page, true);
    QPushButton *cancel = button(settings.configured ? tr("Back") : tr("Cancel"), page);
    connect(save, &QPushButton::clicked, this, &GitFlowDialog::saveSetup);
    connect(cancel, &QPushButton::clicked, this, [this] {
        if (m_state.settings.configured)
            m_pages->setCurrentIndex(1);
        else
            reject();
    });
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(save);

    auto *title = new QLabel(tr("Set up git-flow"), page);
    title->setObjectName(QStringLiteral("FlowTitle"));

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(10);
    layout->addWidget(title);
    layout->addWidget(intro);
    layout->addSpacing(4);
    layout->addLayout(form);
    layout->addWidget(hint);
    layout->addWidget(m_setupProblem);
    layout->addStretch(1);
    layout->addLayout(buttons);
    return page;
}

void GitFlowDialog::saveSetup()
{
    FlowSettings settings;
    settings.mainBranch = m_main->currentText().trimmed();
    settings.developBranch = m_develop->currentText().trimmed();
    settings.featurePrefix = m_featurePrefix->text().trimmed();
    settings.releasePrefix = m_releasePrefix->text().trimmed();
    settings.hotfixPrefix = m_hotfixPrefix->text().trimmed();
    settings.versionTagPrefix = m_tagPrefix->text().trimmed();

    QString problem;
    if (!m_state.localBranches.contains(settings.mainBranch))
        problem = tr("The main line must be a branch that exists here.");
    else if (settings.developBranch == settings.mainBranch)
        problem = tr("The development branch must differ from the main line.");
    else if (!flowNameProblem(settings.developBranch).isEmpty())
        problem = tr("The development branch needs a valid name.");
    else if (settings.featurePrefix.isEmpty() || settings.releasePrefix.isEmpty() || settings.hotfixPrefix.isEmpty())
        problem = tr("Each kind of branch needs a prefix, for example feature/");
    else if (settings.featurePrefix == settings.releasePrefix || settings.featurePrefix == settings.hotfixPrefix
             || settings.releasePrefix == settings.hotfixPrefix)
        problem = tr("The three prefixes must differ.");
    if (!problem.isEmpty()) {
        m_setupProblem->setText(problem);
        m_setupProblem->show();
        return;
    }
    m_request.type = Request::Setup;
    m_request.settings = settings;
    accept();
}

// --- Start and finish ----------------------------------------------------------------------------

QWidget *GitFlowDialog::buildMainPage()
{
    auto *page = new QWidget(this);
    const FlowSettings &settings = m_state.settings;

    auto *title = new QLabel(tr("Git-flow"), page);
    title->setObjectName(QStringLiteral("FlowTitle"));

    // One line that says where we are; the link at its end opens the setup page.
    auto *where = new QLabel(page);
    where->setObjectName(QStringLiteral("FlowNote"));
    where->setTextFormat(Qt::RichText);
    where->setText(tr("You are on <b>%1</b> · main line <b>%2</b> · development <b>%3</b> · "
                      "<a href=\"setup\">Change setup…</a>")
                       .arg(m_state.currentBranch.isEmpty() ? tr("no branch") : m_state.currentBranch.toHtmlEscaped(),
                            settings.mainBranch.toHtmlEscaped(), settings.developBranch.toHtmlEscaped()));
    connect(where, &QLabel::linkActivated, this, [this] { m_pages->setCurrentIndex(0); });

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(8);
    layout->addWidget(title);
    layout->addWidget(where);
    layout->addSpacing(4);

    // --- Finish: only when there is a feature, release or hotfix branch -----------------------
    QStringList flowBranches;
    for (const QString &branch : m_state.localBranches) {
        if (flowKind(settings, branch) != FlowKind::None)
            flowBranches << branch;
    }
    if (!flowBranches.isEmpty()) {
        QFrame *box = card(page, "FlowFinish");
        m_finishBranch = new QComboBox(box);
        m_finishBranch->addItems(flowBranches);
        // The branch we are on is the likely one to finish.
        if (flowBranches.contains(m_state.currentBranch))
            m_finishBranch->setCurrentText(m_state.currentBranch);
        m_finishText = note(QString(), box);
        m_deleteBranch = new QCheckBox(tr("Delete the branch afterwards"), box);
        m_deleteBranch->setChecked(true);
        m_rebaseFirst = new QCheckBox(box);
        m_push = new QCheckBox(box);
        m_finishButton = button(QString(), box, true);
        connect(m_finishButton, &QPushButton::clicked, this, &GitFlowDialog::finish);
        connect(m_finishBranch, &QComboBox::currentTextChanged, this, &GitFlowDialog::updateFinish);

        auto *finishLabel = new QLabel(tr("Finish"), box);
        finishLabel->setObjectName(QStringLiteral("FlowHeading"));
        auto *top = new QHBoxLayout;
        top->addWidget(finishLabel);
        top->addWidget(m_finishBranch, 1);
        top->addSpacing(12);
        top->addWidget(m_finishButton);
        auto *options = new QHBoxLayout;
        options->setSpacing(18);
        options->addWidget(m_deleteBranch);
        options->addWidget(m_rebaseFirst);
        options->addWidget(m_push);
        options->addStretch(1);
        auto *boxLayout = new QVBoxLayout(box);
        boxLayout->setContentsMargins(12, 10, 12, 10);
        boxLayout->setSpacing(6);
        boxLayout->addLayout(top);
        boxLayout->addWidget(m_finishText);
        boxLayout->addLayout(options);
        layout->addWidget(box);
        layout->addSpacing(6);
        updateFinish();
    }

    // --- Start ---------------------------------------------------------------------------------
    auto *startTitle = new QLabel(tr("START SOMETHING NEW"), page);
    startTitle->setObjectName(QStringLiteral("FlowSection"));
    layout->addWidget(startTitle);

    QLineEdit *firstName = nullptr;
    const auto row = [&](FlowKind kind, const QString &heading, const QString &example) {
        QFrame *box = card(page);
        auto *name = new QLabel(heading, box);
        name->setObjectName(QStringLiteral("FlowHeading"));
        auto *from = note(tr("from %1").arg(flowBase(settings, kind)), box);
        auto *texts = new QVBoxLayout;
        texts->setSpacing(1);
        texts->addWidget(name);
        texts->addWidget(from);
        auto *prefix = note(flowPrefix(settings, kind), box);
        prefix->setWordWrap(false);
        auto *edit = new QLineEdit(box);
        edit->setPlaceholderText(example);
        QPushButton *go = button(tr("Start"), box);
        go->setEnabled(false);
        connect(edit, &QLineEdit::textChanged, go, [go](const QString &text) { go->setEnabled(!text.trimmed().isEmpty()); });
        connect(go, &QPushButton::clicked, this, [this, kind, edit] { start(kind, edit); });
        connect(edit, &QLineEdit::returnPressed, this, [this, kind, edit] { start(kind, edit); });

        auto *line = new QHBoxLayout(box);
        line->setContentsMargins(12, 9, 12, 9);
        line->addLayout(texts);
        line->addStretch(1);
        line->addWidget(prefix);
        line->addWidget(edit);
        line->addWidget(go);
        edit->setMinimumWidth(270);
        texts->setSizeConstraint(QLayout::SetMinimumSize);
        layout->addWidget(box);
        if (!firstName)
            firstName = edit;
    };
    row(FlowKind::Feature, tr("New feature"), tr("for example login-page"));
    row(FlowKind::Release, tr("New release"), tr("the version, for example 0.2.0"));
    row(FlowKind::Hotfix, tr("New hotfix"), tr("the version, for example 0.1.1"));

    m_startProblem = new QLabel(page);
    m_startProblem->setObjectName(QStringLiteral("FlowProblem"));
    m_startProblem->setWordWrap(true);
    m_startProblem->hide();
    layout->addWidget(m_startProblem);

    layout->addWidget(note(tr("Finishing a release or hotfix merges it into %1 and %2 and adds a tag with its version.")
                               .arg(settings.mainBranch, settings.developBranch),
                           page));

    QPushButton *close = button(tr("Close"), page);
    connect(close, &QPushButton::clicked, this, &QDialog::reject);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(close);
    layout->addStretch(1);
    layout->addLayout(buttons);

    if (firstName)
        firstName->setFocus();
    return page;
}

void GitFlowDialog::updateFinish()
{
    const FlowSettings &settings = m_state.settings;
    const QString branch = m_finishBranch->currentText();
    const FlowKind kind = flowKind(settings, branch);
    const bool feature = kind == FlowKind::Feature;
    const QString main = settings.mainBranch;
    const QString develop = settings.developBranch;

    m_finishButton->setText(tr("Finish %1").arg(kindWord(kind)));
    m_rebaseFirst->setVisible(feature);
    m_rebaseFirst->setText(tr("Rebase onto %1 first").arg(develop));
    m_push->setText(feature ? tr("Push %1").arg(develop) : tr("Push %1, %2 and the tag").arg(main, develop));
    m_push->setEnabled(m_state.hasOrigin);
    m_push->setToolTip(m_state.hasOrigin ? QString() : tr("This repository has no remote named origin."));

    QString text = feature
        ? tr("Merges %1 into %2 and switches to %2.").arg(branch, develop)
        : tr("Merges %1 into %2 and %3, adds the tag %4 and switches to %3.")
              .arg(branch, main, develop, settings.versionTagPrefix + flowName(settings, branch));
    // Switching branches with half-done work in the folder mixes it into the merge.
    if (m_state.uncommittedChanges)
        text = tr("Commit or stash your changes first; finishing needs a clean folder.");
    m_finishText->setText(text);
    m_finishButton->setEnabled(!m_state.uncommittedChanges);
}

void GitFlowDialog::start(FlowKind kind, QLineEdit *name)
{
    const QString text = name->text().trimmed();
    QString problem = flowNameProblem(text);
    const QString branch = flowPrefix(m_state.settings, kind) + text;
    if (problem.isEmpty() && m_state.localBranches.contains(branch))
        problem = tr("The branch %1 exists already.").arg(branch);
    if (problem.isEmpty() && !m_state.localBranches.contains(flowBase(m_state.settings, kind)))
        problem = tr("The branch %1 does not exist here. Check the setup.").arg(flowBase(m_state.settings, kind));
    if (!problem.isEmpty()) {
        m_startProblem->setText(problem);
        m_startProblem->show();
        name->setFocus();
        return;
    }
    m_request.type = Request::Start;
    m_request.kind = kind;
    m_request.name = text;
    accept();
}

void GitFlowDialog::finish()
{
    m_request.type = Request::Finish;
    m_request.branch = m_finishBranch->currentText();
    m_request.options.deleteBranch = m_deleteBranch->isChecked();
    m_request.options.rebaseFirst = m_rebaseFirst->isVisible() && m_rebaseFirst->isChecked();
    m_request.options.push = m_push->isEnabled() && m_push->isChecked();
    accept();
}

} // namespace vetka
