#pragma once

#include <QKeySequence>
#include <QList>
#include <QString>

// Every keyboard shortcut of the program in one place, so the code that reacts to a key and
// the "Keyboard shortcuts" help window can never disagree.
namespace vetka::shortcuts {

// "enum class" is a list of named values, like an enum in C#.
enum class Command {
    NewTab,
    OpenRepository,
    CloseTab,
    NextTab,
    PreviousTab,
    Settings,
    ShowShortcuts,
    FileStatus,
    History,
    Search,
    Refresh,
    Commit,
    CommitNow,
    Pull,
    Push,
    Fetch,
    Branch,
    Merge,
    Stash,
    Tag,
};

// The keys for a command. Qt translates Ctrl to the Command key on macOS by itself.
QKeySequence sequence(Command command);

// One line of the help window.
struct Entry
{
    QString keys; // already written the way the current system shows keys
    QString what;
};

// All commands in the order the help window lists them.
QList<Entry> all();

// "Pull" becomes "Pull (Ctrl+Shift+L)", for tool tips.
QString withKeys(const QString &text, Command command);

} // namespace vetka::shortcuts
