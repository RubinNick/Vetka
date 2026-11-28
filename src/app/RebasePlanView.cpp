#include "RebasePlanView.h"
#include "Theme.h"

#include <QComboBox>
#include <QDir>
#include <QDropEvent>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QToolButton>
#include <QVBoxLayout>

namespace vetka {

namespace {

enum Column { Handle, Number, Action, Description, Author, Hash, Move, ColumnCount };

struct ActionLook {
    RebaseAction action;
    const char *name;
    const char *dark;  // text colour on the dark theme
    const char *light; // text colour on the light theme
};
// The order here is the order in the drop-down list.
const ActionLook Looks[] = {
    {RebaseAction::Pick, QT_TRANSLATE_NOOP("vetka::RebasePlanView", "Pick"), "#7fe0b0", "#1c6b4c"},
    {RebaseAction::Reword, QT_TRANSLATE_NOOP("vetka::RebasePlanView", "Reword"), "#ffcf80", "#8a5a00"},
    {RebaseAction::Squash, QT_TRANSLATE_NOOP("vetka::RebasePlanView", "Squash"), "#9cc4ff", "#2f5fa8"},
    {RebaseAction::Fixup, QT_TRANSLATE_NOOP("vetka::RebasePlanView", "Fixup"), "#9cc4ff", "#2f5fa8"},
    {RebaseAction::Drop, QT_TRANSLATE_NOOP("vetka::RebasePlanView", "Drop"), "#ff9c9c", "#b3261e"},
};

const ActionLook &lookOf(RebaseAction action)
{
    for (const ActionLook &look : Looks) {
        if (look.action == action)
            return look;
    }
    return Looks[0];
}

} // namespace

void PlanList::dropEvent(QDropEvent *event)
{
    const int from = indexOfTopLevelItem(currentItem());
    QTreeWidgetItem *target = itemAt(event->position().toPoint());
    int to = target ? indexOfTopLevelItem(target) : topLevelItemCount() - 1;
    // Dropping "below row 2" while coming from above means position 2; coming from below it
    // means position 3. The same thought, mirrored, for "above".
    if (target && dropIndicatorPosition() == QAbstractItemView::BelowItem && to < from)
        ++to;
    if (target && dropIndicatorPosition() == QAbstractItemView::AboveItem && to > from)
        --to;
    // Tell Qt not to move anything itself; the plan screen redraws the table.
    event->setDropAction(Qt::IgnoreAction);
    event->accept();
    if (from >= 0 && from != to)
        emit rowMoved(from, to);
}

RebasePlanView::RebasePlanView(QWidget *parent) : QWidget(parent)
{
    // --- Heading ----------------------------------------------------------------------------
    auto *title = new QLabel(tr("Interactive rebase"), this);
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.35);
    title->setFont(big);
    m_intro = new QLabel(this);
    m_intro->setWordWrap(true);
    auto *heading = new QFrame(this);
    heading->setObjectName(QStringLiteral("PanelHeader"));
    auto *headingLayout = new QVBoxLayout(heading);
    headingLayout->setContentsMargins(16, 12, 16, 10);
    headingLayout->setSpacing(4);
    headingLayout->addWidget(title);
    headingLayout->addWidget(m_intro);

    // --- The plan ---------------------------------------------------------------------------
    m_list = new PlanList(this);
    m_list->setObjectName(QStringLiteral("History")); // same look as the history table
    m_list->setColumnCount(ColumnCount);
    m_list->setHeaderLabels({QString(), tr("#"), tr("Action"), tr("Description"), tr("Author"), tr("Commit"), tr("Move")});
    m_list->setRootIsDecorated(false);
    m_list->setItemsExpandable(false);
    m_list->setUniformRowHeights(true);
    m_list->setAllColumnsShowFocus(true);
    m_list->setFrameShape(QFrame::NoFrame);
    m_list->setSelectionMode(QAbstractItemView::SingleSelection);
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->setDragEnabled(true);
    m_list->setDropIndicatorShown(true);
    m_list->header()->setStretchLastSection(false);
    m_list->header()->setSectionsMovable(false);
    m_list->header()->setSectionResizeMode(Description, QHeaderView::Stretch);
    m_list->setColumnWidth(Handle, 28);
    m_list->setColumnWidth(Number, 34);
    m_list->setColumnWidth(Action, 110);
    m_list->setColumnWidth(Author, 130);
    m_list->setColumnWidth(Hash, 80);
    m_list->setColumnWidth(Move, 76);
    connect(m_list, &QTreeWidget::currentItemChanged, this, [this] {
        if (!m_filling)
            selectionChanged();
    });
    connect(m_list, &PlanList::rowMoved, this, &RebasePlanView::moveRow);

    // --- Message of the selected commit -------------------------------------------------------
    m_messageTitle = new QLabel(this);
    m_messageTitle->setObjectName(QStringLiteral("PanelTitle"));
    m_message = new QPlainTextEdit(this);
    m_message->setObjectName(QStringLiteral("Message"));
    m_message->setTabChangesFocus(true);
    connect(m_message, &QPlainTextEdit::textChanged, this, [this] {
        if (m_filling || m_selected < 0 || m_selected >= m_steps.size())
            return;
        if (m_steps.at(m_selected).action == RebaseAction::Reword) {
            m_steps[m_selected].newMessage = m_message->toPlainText();
            updateSummary();
        }
    });
    auto *legend = new QLabel(tr("<b>Pick</b> keep as is · <b>Reword</b> change the message · <b>Squash</b> join with the "
                                 "commit above, keep both messages · <b>Fixup</b> join, drop this message · "
                                 "<b>Drop</b> remove the commit"), this);
    legend->setWordWrap(true);
    legend->setEnabled(false); // drawn in the quiet colour
    auto *messagePanel = new QWidget(this);
    auto *messageLayout = new QVBoxLayout(messagePanel);
    messageLayout->setContentsMargins(0, 0, 0, 0);
    messageLayout->setSpacing(0);
    messageLayout->addWidget(m_messageTitle);
    auto *messageBody = new QVBoxLayout;
    messageBody->setContentsMargins(12, 10, 12, 10);
    messageBody->setSpacing(8);
    messageBody->addWidget(m_message, 1);
    messageBody->addWidget(legend);
    messageLayout->addLayout(messageBody, 1);

    // --- Files of the selected commit ---------------------------------------------------------
    m_filesTitle = new QLabel(this);
    m_filesTitle->setObjectName(QStringLiteral("PanelTitle"));
    m_files = new QListWidget(this);
    m_files->setObjectName(QStringLiteral("Files"));
    m_files->setFrameShape(QFrame::NoFrame);
    m_files->setSelectionMode(QAbstractItemView::NoSelection);
    auto *filesPanel = new QWidget(this);
    auto *filesLayout = new QVBoxLayout(filesPanel);
    filesLayout->setContentsMargins(0, 0, 0, 0);
    filesLayout->setSpacing(0);
    filesLayout->addWidget(m_filesTitle);
    filesLayout->addWidget(m_files, 1);

    auto *lower = new QSplitter(Qt::Horizontal, this);
    lower->addWidget(messagePanel);
    lower->addWidget(filesPanel);
    lower->setSizes({480, 520});
    lower->setChildrenCollapsible(false);
    lower->setHandleWidth(1);

    auto *middle = new QSplitter(Qt::Vertical, this);
    middle->addWidget(m_list);
    middle->addWidget(lower);
    middle->setSizes({260, 300});
    middle->setChildrenCollapsible(false);
    middle->setHandleWidth(1);

    // --- Bottom bar ---------------------------------------------------------------------------
    m_result = new QLabel(this);
    m_warning = new QLabel(this);
    auto *reset = new QPushButton(tr("Reset plan"), this);
    reset->setObjectName(QStringLiteral("Tool"));
    reset->setToolTip(tr("Put every row back as it was when this screen opened"));
    auto *cancel = new QPushButton(tr("Cancel"), this);
    cancel->setObjectName(QStringLiteral("Tool"));
    m_start = new QPushButton(tr("Start rebase"), this);
    m_start->setObjectName(QStringLiteral("Primary"));
    connect(reset, &QPushButton::clicked, this, [this] {
        m_steps = m_original;
        m_selected = 0;
        rebuild();
    });
    connect(cancel, &QPushButton::clicked, this, &RebasePlanView::cancelRequested);
    connect(m_start, &QPushButton::clicked, this, &RebasePlanView::startRequested);
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("StatusStrip"));
    auto *barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(14, 8, 14, 8);
    barLayout->setSpacing(10);
    barLayout->addWidget(m_result);
    barLayout->addWidget(m_warning, 1);
    barLayout->addWidget(reset);
    barLayout->addWidget(cancel);
    barLayout->addWidget(m_start);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(heading);
    layout->addWidget(middle, 1);
    layout->addWidget(bar);
}

void RebasePlanView::setPlan(const QList<RebaseStep> &steps, const QString &branch, bool pushed)
{
    m_steps = steps;
    m_original = steps;
    m_selected = 0;
    m_intro->setText(tr("Rewrite the last %1 of <b>%2</b>. Oldest first. Drag rows or use the arrows to reorder, "
                        "and choose an action for each commit.")
                         .arg(steps.size() == 1 ? tr("commit") : tr("%1 commits").arg(steps.size()),
                              branch.toHtmlEscaped()));
    m_warning->setText(pushed ? tr("⚠ Already pushed: a normal push will be refused afterwards") : QString());
    m_warning->setStyleSheet(QStringLiteral("color: %1;").arg(Theme::isDark() ? QStringLiteral("#ffcf80")
                                                                                : QStringLiteral("#8a5a00")));
    rebuild();
}

void RebasePlanView::rebuild()
{
    m_filling = true;
    m_list->clear();
    const bool dark = Theme::isDark();
    for (int row = 0; row < m_steps.size(); ++row) {
        const RebaseStep &step = m_steps.at(row);
        const bool joins = step.action == RebaseAction::Squash || step.action == RebaseAction::Fixup;
        auto *item = new QTreeWidgetItem(m_list);
        // Rows may be dragged, but nothing may be dropped "into" a row.
        item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        item->setSizeHint(Action, QSize(0, 34));
        item->setText(Handle, QStringLiteral("⋮⋮"));
        item->setTextAlignment(Handle, Qt::AlignCenter);
        item->setToolTip(Handle, tr("Drag to move this commit"));
        item->setText(Number, QString::number(row + 1));
        item->setTextAlignment(Number, Qt::AlignRight | Qt::AlignVCenter);
        item->setText(Description, joins ? tr("      ↳ joins the commit above:  %1").arg(step.subject) : step.subject);
        item->setText(Author, step.author);
        item->setText(Hash, step.id.left(7));
        if (step.action == RebaseAction::Drop) {
            QFont struck = m_list->font();
            struck.setStrikeOut(true);
            item->setFont(Description, struck);
            for (int column : {Description, Author, Hash})
                item->setForeground(column, palette().brush(QPalette::Disabled, QPalette::Text));
        }

        auto *action = new QComboBox(m_list);
        for (const ActionLook &look : Looks)
            action->addItem(tr(look.name), int(look.action));
        action->setCurrentIndex(action->findData(int(step.action)));
        const ActionLook &look = lookOf(step.action);
        action->setStyleSheet(QStringLiteral("QComboBox { color: %1; font-weight: 600; }")
                                  .arg(QLatin1String(dark ? look.dark : look.light)));
        connect(action, &QComboBox::activated, this, [this, row, action] {
            setAction(row, RebaseAction(action->currentData().toInt()));
        });
        auto *actionCell = new QWidget(m_list);
        auto *actionLayout = new QHBoxLayout(actionCell);
        actionLayout->setContentsMargins(2, 4, 8, 4);
        actionLayout->addWidget(action);
        m_list->setItemWidget(item, Action, actionCell);

        auto *moveCell = new QWidget(m_list);
        auto *moveLayout = new QHBoxLayout(moveCell);
        moveLayout->setContentsMargins(6, 5, 6, 5);
        moveLayout->setSpacing(4);
        auto *up = new QToolButton(moveCell);
        up->setText(QStringLiteral("↑"));
        up->setToolTip(tr("Move earlier"));
        up->setEnabled(row > 0);
        auto *down = new QToolButton(moveCell);
        down->setText(QStringLiteral("↓"));
        down->setToolTip(tr("Move later"));
        down->setEnabled(row + 1 < m_steps.size());
        connect(up, &QToolButton::clicked, this, [this, row] { moveRow(row, row - 1); });
        connect(down, &QToolButton::clicked, this, [this, row] { moveRow(row, row + 1); });
        moveLayout->addWidget(up);
        moveLayout->addWidget(down);
        m_list->setItemWidget(item, Move, moveCell);
    }
    m_selected = qBound(0, m_selected, int(m_steps.size()) - 1);
    if (m_selected >= 0)
        m_list->setCurrentItem(m_list->topLevelItem(m_selected));
    m_filling = false;
    selectionChanged();
    updateSummary();
}

void RebasePlanView::moveRow(int from, int to)
{
    if (from < 0 || from >= m_steps.size() || to < 0 || to >= m_steps.size() || from == to)
        return;
    m_steps.move(from, to);
    m_selected = to;
    rebuild();
}

void RebasePlanView::setAction(int row, RebaseAction action)
{
    if (row < 0 || row >= m_steps.size() || m_steps.at(row).action == action)
        return;
    m_steps[row].action = action;
    // Reword starts from the commit's own message.
    if (action == RebaseAction::Reword && m_steps.at(row).newMessage.isEmpty())
        m_steps[row].newMessage = m_steps.at(row).message;
    m_selected = row;
    rebuild();
    if (action == RebaseAction::Reword)
        m_message->setFocus();
}

void RebasePlanView::selectionChanged()
{
    const int row = m_list->indexOfTopLevelItem(m_list->currentItem());
    if (row < 0 || row >= m_steps.size()) {
        m_messageTitle->setText(tr("Message"));
        m_filesTitle->setText(tr("Files changed"));
        m_files->clear();
        return;
    }
    m_selected = row;
    const RebaseStep &step = m_steps.at(row);
    const bool reword = step.action == RebaseAction::Reword;
    m_filling = true;
    m_messageTitle->setText(reword ? tr("New message for commit %1  (Reword)").arg(row + 1)
                                   : tr("Message of commit %1  (choose Reword to change it)").arg(row + 1));
    m_message->setReadOnly(!reword);
    m_message->setPlainText(reword ? step.newMessage : step.message);
    m_filling = false;

    m_filesTitle->setText(tr("Files changed in commit %1").arg(row + 1));
    m_files->clear();
    m_files->setProperty("commit", step.id);
    emit filesRequested(step.id);
}

void RebasePlanView::setFiles(const QString &commitId, const QList<ChangedFile> &files)
{
    if (m_files->property("commit").toString() != commitId)
        return;
    m_files->clear();
    for (const ChangedFile &file : files)
        m_files->addItem(QStringLiteral("  %1   %2").arg(file.status).arg(QDir::toNativeSeparators(file.path)));
    m_filesTitle->setText(tr("Files changed in commit %1  (%2)").arg(m_selected + 1).arg(files.size()));
}

void RebasePlanView::updateSummary()
{
    QString text;
    switch (planProblem(m_steps)) {
    case PlanProblem::None:
        text = tr("Result: <b>%1</b> of %2 commits remain").arg(resultingCommits(m_steps)).arg(m_steps.size());
        break;
    case PlanProblem::NothingLeft:
        text = tr("Every commit is dropped. Keep at least one.");
        break;
    case PlanProblem::NothingToJoin:
        text = tr("The first kept commit cannot be Squash or Fixup: there is nothing above it to join.");
        break;
    case PlanProblem::EmptyMessage:
        text = tr("A reworded commit has an empty message.");
        break;
    }
    m_result->setText(text);
    m_start->setEnabled(planProblem(m_steps) == PlanProblem::None);
}

} // namespace vetka
