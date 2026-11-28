#pragma once

#include <QWidget>

namespace vetka {

// The "New tab" page. For now it only opens a folder; the searchable repository list comes in M1.
class WelcomePage : public QWidget {
    Q_OBJECT
public:
    explicit WelcomePage(const QString &gitDescription, QWidget *parent = nullptr);

signals:
    void openRepositoryRequested();
};

} // namespace vetka
