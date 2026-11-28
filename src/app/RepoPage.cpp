#include "RepoPage.h"

#include "core/RepoQueue.h"
#include "core/StatusParser.h"

#include <QDir>
#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace vetka {

RepoPage::RepoPage(const QString &path, const GitContext &context, QWidget *parent)
    : QWidget(parent), m_path(path), m_queue(new RepoQueue(context, this))
{
    auto *name = new QLabel(QDir(path).dirName(), this);
    QFont nameFont = name->font();
    nameFont.setPointSizeF(nameFont.pointSizeF() * 1.6);
    name->setFont(nameFont);

    auto *location = new QLabel(QDir::toNativeSeparators(path), this);
    location->setEnabled(false);
    location->setTextInteractionFlags(Qt::TextSelectableByMouse);

    m_branch = new QLabel(this);
    m_changes = new QLabel(this);
    m_refresh = new QPushButton(tr("Refresh"), this);
    connect(m_refresh, &QPushButton::clicked, this, &RepoPage::refresh);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 40, 48, 24);
    layout->setSpacing(8);
    layout->addWidget(name);
    layout->addWidget(location);
    layout->addSpacing(12);
    layout->addWidget(m_branch);
    layout->addWidget(m_changes);
    layout->addSpacing(12);
    layout->addWidget(m_refresh, 0, Qt::AlignLeft);
    layout->addStretch(1);

    refresh();
}

void RepoPage::refresh()
{
    m_refresh->setEnabled(false);
    m_branch->setText(tr("Reading status…"));
    m_changes->clear();

    GitCommand command;
    command.args = statusArguments();
    command.workDir = m_path;
    m_queue->run(command, this, [this](const GitResult &result) { onStatus(result); });
}

void RepoPage::onStatus(const GitResult &result)
{
    m_refresh->setEnabled(true);
    if (!result.ok()) {
        m_branch->setText(tr("Could not read the repository."));
        m_changes->setText(QString::fromUtf8(result.err).trimmed());
        return;
    }

    const StatusSummary status = parseStatus(result.out);
    QString branch = status.detached() ? tr("Detached at %1").arg(status.headCommit.left(8))
                                       : tr("Branch: %1").arg(status.branch);
    if (status.ahead > 0 || status.behind > 0)
        branch += tr("  (%1 ahead, %2 behind)").arg(status.ahead).arg(status.behind);
    m_branch->setText(branch);

    if (status.pending() == 0) {
        m_changes->setText(tr("Nothing to commit."));
    } else {
        m_changes->setText(tr("%1 staged, %2 unstaged, %3 untracked, %4 conflicted")
                               .arg(status.staged)
                               .arg(status.unstaged)
                               .arg(status.untracked)
                               .arg(status.conflicted));
    }
}

} // namespace vetka
