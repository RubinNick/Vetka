#pragma once

#include <QList>
#include <QString>
#include <QStringList>

// The commit author (git's user.name and user.email). Git keeps a default for all
// repositories of the user, and every repository may hold its own that wins over the default.
// That is how a work repository and a personal one get different names on their commits.
namespace vetka {

struct Author
{
    QString name;
    QString email;

    bool isEmpty() const { return name.isEmpty() && email.isEmpty(); }
    // "Alex Kim <alex@example.com>", or only the part that is set.
    QString display() const;
    // "==" for two authors; "= default" lets the compiler write the obvious comparison.
    bool operator==(const Author &other) const = default;
};

struct AuthorSettings
{
    Author global;     // the default for all repositories
    Author repository; // set in this repository only; empty when it uses the default

    bool usesRepositoryAuthor() const { return !repository.isEmpty(); }
    // What git will actually write into the next commit here. Name and email are looked up
    // separately, exactly as git does.
    Author effective() const;
};

// "git config --show-scope --get-regexp ...": lists user.name and user.email with the place
// each one comes from.
QStringList authorSettingsArguments();
AuthorSettings parseAuthorSettings(const QString &output);

// The git commands (argument lists, run one after another) that store a choice.
// perRepository true: this repository gets its own author.
// perRepository false: the repository's own author is removed and "author" becomes the default.
QList<QStringList> saveAuthorArguments(bool perRepository, const Author &author);

// The commands of the list above that may fail without it being an error: removing a
// setting that was never made.
bool mayFail(const QStringList &arguments);

} // namespace vetka
