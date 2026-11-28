#pragma once

#include <QObject>
#include <QString>
#include <QStringList>

namespace vetka {

// The list of repositories Vetka knows about, kept in a small JSON file between runs.
class RepoRegistry : public QObject {
    Q_OBJECT
public:
    // Loads the list from filePath. A missing file means an empty list.
    explicit RepoRegistry(QString filePath, QObject *parent = nullptr);

    // Where the list lives for the current user (in the per-user config folder).
    static QString defaultFilePath();

    QStringList paths() const { return m_paths; }
    bool contains(const QString &path) const;

    // Adds a repository folder. Returns false when it is already in the list.
    bool add(const QString &path);
    // Adds several at once and saves one time. Returns how many were new.
    int addAll(const QStringList &paths);
    bool remove(const QString &path);

    // One spelling per folder: forward slashes, no trailing slash, no ".." parts.
    static QString normalize(const QString &path);

signals:
    void changed();

private:
    void load();
    bool save() const;
    bool insert(const QString &path);

    QString m_filePath;
    QStringList m_paths;
};

} // namespace vetka
