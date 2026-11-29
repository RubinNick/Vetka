#include "Author.h"

namespace vetka {

QString Author::display() const
{
    if (name.isEmpty())
        return email;
    if (email.isEmpty())
        return name;
    return QStringLiteral("%1 <%2>").arg(name, email);
}

Author AuthorSettings::effective() const
{
    return Author{repository.name.isEmpty() ? global.name : repository.name,
                  repository.email.isEmpty() ? global.email : repository.email};
}

QStringList authorSettingsArguments()
{
    return {QStringLiteral("config"), QStringLiteral("--show-scope"), QStringLiteral("--get-regexp"),
            QStringLiteral("^user\\.(name|email)$")};
}

AuthorSettings parseAuthorSettings(const QString &output)
{
    // One line per setting: "<scope><TAB><key> <value>", for example "global\tuser.name Alex Kim".
    // Later lines win over earlier ones within the same group.
    AuthorSettings settings;
    for (const QString &line : output.split(QLatin1Char('\n'), Qt::SkipEmptyParts)) {
        const int tab = line.indexOf(QLatin1Char('\t'));
        if (tab < 0)
            continue;
        const QString scope = line.left(tab);
        const QString rest = line.mid(tab + 1);
        const int space = rest.indexOf(QLatin1Char(' '));
        const QString key = (space < 0 ? rest : rest.left(space)).toLower();
        const QString value = space < 0 ? QString() : rest.mid(space + 1).trimmed();

        // "local" and "worktree" belong to this repository; "system" and "global" to the computer
        // and the user. "command" (set for one git call only) is ignored.
        Author *target = nullptr; // a pointer: says which of the two authors to fill
        if (scope == QLatin1String("local") || scope == QLatin1String("worktree"))
            target = &settings.repository;
        else if (scope == QLatin1String("global") || scope == QLatin1String("system"))
            target = &settings.global;
        if (!target)
            continue;
        if (key == QLatin1String("user.name"))
            target->name = value;
        else if (key == QLatin1String("user.email"))
            target->email = value;
    }
    return settings;
}

QList<QStringList> saveAuthorArguments(bool perRepository, const Author &author)
{
    const QString config = QStringLiteral("config");
    const QString name = QStringLiteral("user.name");
    const QString email = QStringLiteral("user.email");
    if (perRepository) {
        return {{config, QStringLiteral("--local"), name, author.name},
                {config, QStringLiteral("--local"), email, author.email}};
    }
    // The default is written first: if that fails, the repository keeps the author it had.
    return {{config, QStringLiteral("--global"), name, author.name},
            {config, QStringLiteral("--global"), email, author.email},
            {config, QStringLiteral("--local"), QStringLiteral("--unset-all"), name},
            {config, QStringLiteral("--local"), QStringLiteral("--unset-all"), email}};
}

bool mayFail(const QStringList &arguments)
{
    return arguments.contains(QStringLiteral("--unset-all"));
}

} // namespace vetka
