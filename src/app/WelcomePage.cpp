#include "WelcomePage.h"

#include <QLabel>
#include <QPushButton>
#include <QVBoxLayout>

namespace vetka {

WelcomePage::WelcomePage(const QString &gitDescription, QWidget *parent) : QWidget(parent)
{
    auto *title = new QLabel(tr("Local repositories"), this);
    QFont titleFont = title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 2.2);
    titleFont.setWeight(QFont::Light);
    title->setFont(titleFont);

    auto *hint = new QLabel(tr("Open a folder that contains a Git repository."), this);
    auto *open = new QPushButton(tr("Open repository…"), this);
    open->setDefault(true);
    connect(open, &QPushButton::clicked, this, &WelcomePage::openRepositoryRequested);

    auto *git = new QLabel(gitDescription, this);
    git->setEnabled(false);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(48, 40, 48, 24);
    layout->setSpacing(12);
    layout->addWidget(title);
    layout->addWidget(hint);
    layout->addWidget(open, 0, Qt::AlignLeft);
    layout->addStretch(1);
    layout->addWidget(git);
}

} // namespace vetka
