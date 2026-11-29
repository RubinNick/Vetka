#include "Shortcuts.h"

#include <QCoreApplication>

namespace vetka::shortcuts {

namespace {

QString tr(const char *text)
{
    return QCoreApplication::translate("Shortcuts", text);
}

} // namespace

QKeySequence sequence(Command command)
{
    // QKeySequence::Open and friends are "standard keys": Qt picks what is usual on the
    // system the program runs on (for example Ctrl+W on Windows, Cmd+W on macOS).
    switch (command) {
    case Command::NewTab:
        return QKeySequence::AddTab;
    case Command::OpenRepository:
        return QKeySequence::Open;
    case Command::CloseTab:
        return QKeySequence(Qt::CTRL | Qt::Key_W);
    case Command::NextTab:
        return QKeySequence::NextChild;
    case Command::PreviousTab:
        return QKeySequence::PreviousChild;
    case Command::Settings:
        return QKeySequence::Preferences;
    case Command::ShowShortcuts:
        return QKeySequence(Qt::Key_F1);
    case Command::FileStatus:
        return QKeySequence(Qt::CTRL | Qt::Key_1);
    case Command::History:
        return QKeySequence(Qt::CTRL | Qt::Key_2);
    case Command::Search:
        return QKeySequence(Qt::CTRL | Qt::Key_3);
    case Command::Refresh:
        return QKeySequence(Qt::Key_F5);
    case Command::Commit:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_C);
    case Command::CommitNow:
        return QKeySequence(Qt::CTRL | Qt::Key_Return);
    case Command::Pull:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_L);
    case Command::Push:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_P);
    case Command::Fetch:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_F);
    case Command::Branch:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_B);
    case Command::Merge:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_M);
    case Command::Stash:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S);
    case Command::Tag:
        return QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_T);
    }
    return {};
}

namespace {

// The keys the way people say them: Qt calls Shift+Tab "Backtab" and Enter "Return".
QString keysText(Command command)
{
    QString text = sequence(command).toString(QKeySequence::NativeText);
    text.replace(QStringLiteral("Backtab"), QStringLiteral("Tab"));
    text.replace(QStringLiteral("Return"), QStringLiteral("Enter"));
    return text;
}

} // namespace

QList<Entry> all()
{
    const auto entry = [](Command command, const QString &what) { return Entry{keysText(command), what}; };
    QList<Entry> list = {
        entry(Command::FileStatus, tr("Show File status")),
        entry(Command::History, tr("Show History")),
        entry(Command::Search, tr("Search in history")),
        entry(Command::Refresh, tr("Refresh")),
        entry(Command::Commit, tr("Go to the commit message")),
        entry(Command::CommitNow, tr("Commit the staged files")),
        entry(Command::Pull, tr("Pull")),
        entry(Command::Push, tr("Push")),
        entry(Command::Fetch, tr("Fetch")),
        entry(Command::Branch, tr("New branch")),
        entry(Command::Merge, tr("Merge")),
        entry(Command::Stash, tr("Stash")),
        entry(Command::Tag, tr("New tag")),
        entry(Command::NewTab, tr("New tab")),
        entry(Command::CloseTab, tr("Close tab")),
        entry(Command::NextTab, tr("Next tab")),
        entry(Command::PreviousTab, tr("Previous tab")),
        entry(Command::OpenRepository, tr("Open repository")),
        entry(Command::Settings, tr("Settings")),
        entry(Command::ShowShortcuts, tr("Show this list")),
    };
    // Some commands have no usual keys on some systems (Settings outside macOS, for example).
    list.removeIf([](const Entry &entry) { return entry.keys.isEmpty(); });
    return list;
}

QString withKeys(const QString &text, Command command)
{
    return QStringLiteral("%1 (%2)").arg(text, keysText(command));
}

} // namespace vetka::shortcuts
