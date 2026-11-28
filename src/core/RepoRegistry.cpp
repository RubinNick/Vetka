#include "RepoRegistry.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace vetka {

namespace {

// Windows and macOS treat "Repo" and "repo" as the same folder.
Qt::CaseSensitivity pathCase()
{
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

} // namespace

RepoRegistry::RepoRegistry(QString filePath, QObject *parent)
    : QObject(parent), m_filePath(std::move(filePath))
{
    load();
}

QString RepoRegistry::defaultFilePath()
{
    const QString folder = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    return QDir(folder).filePath(QStringLiteral("repositories.json"));
}

QString RepoRegistry::normalize(const QString &path)
{
    QString clean = QDir::cleanPath(QDir::fromNativeSeparators(path));
    // Keep "C:/" and "/" intact, drop the trailing slash everywhere else.
    if (clean.size() > 1 && clean.endsWith(QLatin1Char('/')) && !clean.endsWith(QLatin1String(":/")))
        clean.chop(1);
    return clean;
}

bool RepoRegistry::contains(const QString &path) const
{
    return m_paths.contains(normalize(path), pathCase());
}

bool RepoRegistry::insert(const QString &path)
{
    const QString clean = normalize(path);
    if (clean.isEmpty() || m_paths.contains(clean, pathCase()))
        return false;
    m_paths.append(clean);
    return true;
}

bool RepoRegistry::add(const QString &path)
{
    if (!insert(path))
        return false;
    save();
    emit changed();
    return true;
}

int RepoRegistry::addAll(const QStringList &paths)
{
    int added = 0;
    for (const QString &path : paths) {
        if (insert(path))
            ++added;
    }
    if (added > 0) {
        save();
        emit changed();
    }
    return added;
}

bool RepoRegistry::remove(const QString &path)
{
    const QString clean = normalize(path);
    for (qsizetype i = 0; i < m_paths.size(); ++i) {
        if (m_paths.at(i).compare(clean, pathCase()) == 0) {
            m_paths.removeAt(i);
            save();
            emit changed();
            return true;
        }
    }
    return false;
}

void RepoRegistry::load()
{
    QFile file(m_filePath);
    if (!file.open(QIODevice::ReadOnly))
        return;
    const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
    const QJsonArray repositories = root.value(QLatin1String("repositories")).toArray();
    for (const QJsonValue &entry : repositories)
        insert(entry.toObject().value(QLatin1String("path")).toString());
}

bool RepoRegistry::save() const
{
    QJsonArray repositories;
    for (const QString &path : m_paths)
        repositories.append(QJsonObject{{QStringLiteral("path"), path}});
    const QJsonObject root{{QStringLiteral("version"), 1}, {QStringLiteral("repositories"), repositories}};

    QDir().mkpath(QFileInfo(m_filePath).absolutePath());
    // QSaveFile writes to a temporary file first, so a crash never leaves a half-written list.
    QSaveFile file(m_filePath);
    if (!file.open(QIODevice::WriteOnly))
        return false;
    file.write(QJsonDocument(root).toJson());
    return file.commit();
}

} // namespace vetka
