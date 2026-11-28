#include "CloneDialog.h"

#include "core/RepoQueue.h"

#include <QDialogButtonBox>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QStandardPaths>
#include <QVBoxLayout>

namespace vetka {

QString CloneDialog::nameFromUrl(const QString &url)
{
    QString text = url.trimmed();
    while (text.endsWith(QLatin1Char('/')))
        text.chop(1);
    if (text.endsWith(QLatin1String(".git"), Qt::CaseInsensitive))
        text.chop(4);
    // The name is whatever follows the last "/" or ":" (scp-style SSH addresses use ":").
    const qsizetype cut = qMax(text.lastIndexOf(QLatin1Char('/')), text.lastIndexOf(QLatin1Char(':')));
    return text.mid(cut + 1);
}

CloneDialog::CloneDialog(const GitContext &context, QWidget *parent)
    : QDialog(parent), m_queue(new RepoQueue(context, this))
{
    setWindowTitle(tr("Clone repository"));
    setMinimumWidth(560);

    m_url = new QLineEdit(this);
    m_url->setPlaceholderText(tr("https://… or git@host:team/project.git"));
    m_parentFolder = new QLineEdit(this);
    const QString lastFolder = QSettings().value(QStringLiteral("clone/parentFolder")).toString();
    m_parentFolder->setText(QDir::toNativeSeparators(
        lastFolder.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::HomeLocation) : lastFolder));
    m_name = new QLineEdit(this);

    auto *browse = new QPushButton(tr("Browse…"), this);
    connect(browse, &QPushButton::clicked, this, &CloneDialog::browse);
    auto *folderRow = new QHBoxLayout;
    folderRow->addWidget(m_parentFolder, 1);
    folderRow->addWidget(browse);

    auto *form = new QFormLayout;
    form->addRow(tr("Source URL"), m_url);
    form->addRow(tr("Parent folder"), folderRow);
    form->addRow(tr("Name"), m_name);

    m_status = new QLabel(this);
    m_status->setWordWrap(true);
    m_status->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_progress = new QProgressBar(this);
    m_progress->setRange(0, 100);
    m_progress->setVisible(false);

    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Cancel, this);
    m_clone = buttons->addButton(tr("Clone"), QDialogButtonBox::AcceptRole);
    m_clone->setDefault(true);
    connect(m_clone, &QPushButton::clicked, this, &CloneDialog::startClone);
    connect(buttons, &QDialogButtonBox::rejected, this, &CloneDialog::reject);

    auto *layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(m_status);
    layout->addWidget(m_progress);
    layout->addWidget(buttons);

    // The name follows the URL until the user types their own.
    connect(m_url, &QLineEdit::textChanged, this, [this](const QString &url) {
        if (!m_nameEdited)
            m_name->setText(nameFromUrl(url));
        updateState();
    });
    connect(m_name, &QLineEdit::textEdited, this, [this] { m_nameEdited = true; });
    connect(m_name, &QLineEdit::textChanged, this, &CloneDialog::updateState);
    connect(m_parentFolder, &QLineEdit::textChanged, this, &CloneDialog::updateState);
    updateState();
}

void CloneDialog::setUrl(const QString &url)
{
    m_url->setText(url);
}

void CloneDialog::setAccount(const Account &account)
{
    m_account = account;
}

void CloneDialog::browse()
{
    const QString folder =
        QFileDialog::getExistingDirectory(this, tr("Parent folder"), m_parentFolder->text());
    if (!folder.isEmpty())
        m_parentFolder->setText(QDir::toNativeSeparators(folder));
}

void CloneDialog::updateState()
{
    const bool running = !m_operation.isNull();
    const bool complete = !m_url->text().trimmed().isEmpty() && !m_name->text().trimmed().isEmpty()
                          && !m_parentFolder->text().trimmed().isEmpty();
    m_clone->setEnabled(complete && !running);
    m_url->setEnabled(!running);
    m_name->setEnabled(!running);
    m_parentFolder->setEnabled(!running);
}

void CloneDialog::startClone()
{
    const QString parentFolder = QDir::fromNativeSeparators(m_parentFolder->text().trimmed());
    const QString name = m_name->text().trimmed();
    const QString target = QDir(parentFolder).filePath(name);

    if (!QDir(parentFolder).exists()) {
        m_status->setText(tr("The parent folder does not exist."));
        return;
    }
    if (QDir(target).exists() && !QDir(target).isEmpty()) {
        m_status->setText(tr("%1 already exists and is not empty.").arg(QDir::toNativeSeparators(target)));
        return;
    }
    QSettings().setValue(QStringLiteral("clone/parentFolder"), parentFolder);

    GitCommand command;
    // "--" ends the options, so a URL can never be read as a git option.
    command.args = {QStringLiteral("clone"), QStringLiteral("--progress")};
    if (!m_account.username.isEmpty()) {
        // "--config" both applies during the clone and is saved in the new repository, so later
        // pushes and pulls there use the same account.
        command.args << QStringLiteral("--config")
                     << QStringLiteral("credential.%1.username=%2").arg(m_account.host, m_account.username);
    }
    command.args << QStringLiteral("--") << m_url->text().trimmed() << name;
    command.workDir = parentFolder;
    command.write = true;

    m_status->setText(tr("Connecting…"));
    m_progress->setRange(0, 0); // busy animation until git reports a percentage
    m_progress->setVisible(true);

    m_operation = m_queue->run(command);
    connect(m_operation, &GitOperation::progress, this, [this](const QString &line) {
        m_status->setText(line);
        static const QRegularExpression percent(QStringLiteral(R"((\d+)%)"));
        const QRegularExpressionMatch match = percent.match(line);
        if (match.hasMatch()) {
            m_progress->setRange(0, 100);
            m_progress->setValue(match.captured(1).toInt());
        }
    });
    connect(m_operation, &GitOperation::finished, this, [this, target](const GitResult &result) {
        m_operation.clear();
        m_progress->setVisible(false);
        if (result.ok()) {
            m_clonedPath = target;
            accept();
            return;
        }
        if (result.cancelled) {
            m_status->setText(tr("Clone cancelled."));
        } else {
            // The last lines of git's own message usually say exactly what went wrong.
            const QString error = QString::fromUtf8(result.err).trimmed();
            m_status->setText(error.isEmpty() ? tr("Clone failed.") : error.right(600));
        }
        updateState();
    });
    updateState();
}

void CloneDialog::reject()
{
    if (m_operation) {
        // First Cancel stops the running clone; the dialog stays open to show the outcome.
        m_operation->cancel();
        return;
    }
    QDialog::reject();
}

} // namespace vetka
