#include "FileHistoryView.h"

#include "DiffView.h"
#include "Theme.h"

#include "core/RepoQueue.h"

#include <QButtonGroup>
#include <QDateTime>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QPainter>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QTreeWidget>
#include <QVBoxLayout>

namespace vetka {

namespace {

const int HistoryLimit = 2000;  // commits of one file
const int BlameLineLimit = 20000;

enum HistoryColumn { ColDescription, ColDate, ColAuthor, ColCommit };
enum BlameColumn { BlameCommitId, BlameAuthor, BlameDate, BlameNumber, BlameText };
// Kept on every blame row: the full commit id of that line.
const int CommitIdRole = Qt::UserRole + 1;
// And whether the row belongs to a shaded block (see fillBlame).
const int ShadedRole = Qt::UserRole + 2;

QString dateTime(qint64 seconds)
{
    return QDateTime::fromSecsSinceEpoch(seconds).toString(QStringLiteral("d MMM yyyy HH:mm"));
}

QString date(qint64 seconds)
{
    return QDateTime::fromSecsSinceEpoch(seconds).toString(QStringLiteral("d MMM yyyy"));
}

// Draws the cells of both tables: rows of a fixed height and the text a little away from the
// cell's edge, in line with the column titles.
class CellDelegate : public QStyledItemDelegate {
public:
    CellDelegate(int rowHeight, QObject *parent) : QStyledItemDelegate(parent), m_rowHeight(rowHeight) {}

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QSize size = QStyledItemDelegate::sizeHint(option, index);
        size.setHeight(m_rowHeight);
        return size;
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        // Let Qt draw the background (band colour, selection) of an empty cell ...
        QStyleOptionViewItem cell = option;
        initStyleOption(&cell, index);
        const QString text = cell.text;
        cell.text.clear();
        cell.widget->style()->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);
        // ... and write the text ourselves, shortened with "…" when it does not fit.
        const QRect area = cell.rect.adjusted(8, 0, -8, 0);
        const bool selected = cell.state & QStyle::State_Selected;
        const QVariant ink = index.data(Qt::ForegroundRole);
        painter->save();
        painter->setFont(cell.font);
        painter->setPen(selected ? cell.palette.color(QPalette::HighlightedText)
                                 : ink.isValid() ? ink.value<QBrush>().color() : cell.palette.color(QPalette::Text));
        const int flags = int(cell.displayAlignment) | Qt::TextSingleLine;
        painter->drawText(area, flags, QFontMetrics(cell.font).elidedText(text, Qt::ElideRight, area.width()));
        painter->restore();
    }

private:
    int m_rowHeight;
};

QTreeWidget *table(QWidget *parent, const QStringList &headers)
{
    auto *tree = new QTreeWidget(parent);
    tree->setObjectName(QStringLiteral("History")); // same look as the main history table
    tree->setHeaderLabels(headers);
    tree->setRootIsDecorated(false);
    tree->setItemsExpandable(false);
    tree->setUniformRowHeights(true);
    tree->setAllColumnsShowFocus(true);
    tree->setFrameShape(QFrame::NoFrame);
    tree->setSelectionMode(QAbstractItemView::SingleSelection);
    tree->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    tree->header()->setStretchLastSection(false);
    tree->header()->setSectionsMovable(false);
    tree->header()->setDefaultAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    return tree;
}

QPushButton *smallButton(const QString &text, QWidget *parent)
{
    auto *button = new QPushButton(text, parent);
    button->setObjectName(QStringLiteral("Small"));
    return button;
}

} // namespace

FileHistoryView::FileHistoryView(RepoQueue *queue, const QString &repositoryPath, QWidget *parent)
    : QWidget(parent), m_queue(queue), m_repositoryPath(repositoryPath)
{
    // --- Top: file name, the History/Blame switch, Close ---------------------------------------
    m_title = new QLabel(this);
    QFont titleFont = m_title->font();
    titleFont.setPointSizeF(titleFont.pointSizeF() * 1.35);
    m_title->setFont(titleFont);
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_subtitle = new QLabel(this);
    m_subtitle->setEnabled(false); // greyed: secondary text

    const auto segment = [this](const QString &text, const char *name) {
        auto *button = new QToolButton(this);
        button->setObjectName(QLatin1String(name));
        button->setText(text);
        button->setCheckable(true);
        return button;
    };
    m_historyTab = segment(tr("History"), "SegLeft");
    m_blameTab = segment(tr("Blame"), "SegRight");
    auto *tabs = new QButtonGroup(this); // only one of the two can be pressed
    tabs->addButton(m_historyTab);
    tabs->addButton(m_blameTab);
    connect(m_historyTab, &QToolButton::clicked, this, [this] { showPage(Page::History); });
    connect(m_blameTab, &QToolButton::clicked, this, [this] { showPage(Page::Blame); });
    auto *close = new QPushButton(tr("Close"), this);
    close->setObjectName(QStringLiteral("Tool"));
    connect(close, &QPushButton::clicked, this, &FileHistoryView::closeRequested);

    auto *names = new QVBoxLayout;
    names->setSpacing(3);
    names->addWidget(m_title);
    names->addWidget(m_subtitle);
    auto *top = new QFrame(this);
    top->setObjectName(QStringLiteral("PanelHeader"));
    auto *topLayout = new QHBoxLayout(top);
    topLayout->setContentsMargins(16, 10, 12, 10);
    topLayout->setSpacing(0);
    topLayout->addLayout(names, 1);
    topLayout->addWidget(m_historyTab);
    topLayout->addWidget(m_blameTab);
    topLayout->addSpacing(12);
    topLayout->addWidget(close);

    // --- History page: commits above, the chosen commit's changes below ---------------------
    m_commitList = table(this, {tr("Description"), tr("Date"), tr("Author"), tr("Commit")});
    m_commitList->header()->setSectionResizeMode(ColDescription, QHeaderView::Stretch);
    m_commitList->setColumnWidth(ColDate, 150);
    m_commitList->setColumnWidth(ColAuthor, 130);
    m_commitList->setColumnWidth(ColCommit, 80);
    m_commitList->setItemDelegate(new CellDelegate(26, m_commitList));
    connect(m_commitList, &QTreeWidget::currentItemChanged, this, [this] { historySelected(); });

    m_commitInfo = new QLabel(this);
    m_showCommit = smallButton(tr("Show commit in History"), this);
    m_blameAtCommit = smallButton(tr("Blame at this commit"), this);
    m_blameAtCommit->setToolTip(tr("Who last changed each line, as the file was in this commit"));
    connect(m_showCommit, &QPushButton::clicked, this, [this] {
        const int row = m_commitList->currentIndex().row();
        if (row >= 0 && row < m_commits.size())
            emit showCommitRequested(m_commits.at(row).id);
    });
    connect(m_blameAtCommit, &QPushButton::clicked, this, [this] {
        const int row = m_commitList->currentIndex().row();
        if (row < 0 || row >= m_commits.size())
            return;
        const FileCommit commit = m_commits.at(row);
        loadBlame(commit.path, commit.id, commit.id.left(7));
        m_blameTab->setChecked(true);
        m_pages->setCurrentIndex(1);
    });
    auto *commitBar = new QFrame(this);
    commitBar->setObjectName(QStringLiteral("PanelHeader"));
    auto *commitBarLayout = new QHBoxLayout(commitBar);
    commitBarLayout->setContentsMargins(12, 5, 10, 5);
    commitBarLayout->setSpacing(6);
    commitBarLayout->addWidget(m_commitInfo, 1);
    commitBarLayout->addWidget(m_showCommit);
    commitBarLayout->addWidget(m_blameAtCommit);

    m_diff = new DiffView(this);
    m_diff->setObjectName(QStringLiteral("Diff"));
    m_diff->setReadOnly(true);
    m_diff->setFrameShape(QFrame::NoFrame);
    m_diff->setLineWrapMode(QPlainTextEdit::NoWrap);
    m_diff->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));

    auto *lower = new QWidget(this);
    auto *lowerLayout = new QVBoxLayout(lower);
    lowerLayout->setContentsMargins(0, 0, 0, 0);
    lowerLayout->setSpacing(0);
    lowerLayout->addWidget(commitBar);
    lowerLayout->addWidget(m_diff, 1);
    auto *historyPage = new QSplitter(Qt::Vertical, this);
    historyPage->setChildrenCollapsible(false);
    historyPage->addWidget(m_commitList);
    historyPage->addWidget(lower);
    historyPage->setStretchFactor(0, 2);
    historyPage->setStretchFactor(1, 3);

    // --- Blame page: the file's lines, and the chosen line's commit below ---------------------
    m_blameList = table(this, {tr("Commit"), tr("Author"), tr("Date"), tr("Line"), tr("Text")});
    m_blameList->setColumnWidth(BlameCommitId, 84);
    m_blameList->setColumnWidth(BlameAuthor, 130);
    m_blameList->setColumnWidth(BlameDate, 104);
    m_blameList->setColumnWidth(BlameNumber, 56);
    m_blameList->header()->setSectionResizeMode(BlameText, QHeaderView::Stretch);
    m_blameList->setHorizontalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    m_blameList->setItemDelegate(new CellDelegate(20, m_blameList));
    connect(m_blameList, &QTreeWidget::currentItemChanged, this, [this] { blameSelected(); });

    m_blameSubject = new QLabel(this);
    m_blameInfo = new QLabel(this);
    m_blameInfo->setEnabled(false);
    m_blameShowCommit = smallButton(tr("Show commit in History"), this);
    m_blameBefore = smallButton(tr("Blame before this commit"), this);
    m_blameBefore->setToolTip(tr("Step back in time: who had changed these lines before this commit did"));
    connect(m_blameShowCommit, &QPushButton::clicked, this, [this] {
        if (QTreeWidgetItem *item = m_blameList->currentItem())
            emit showCommitRequested(item->data(0, CommitIdRole).toString());
    });
    connect(m_blameBefore, &QPushButton::clicked, this, [this] {
        QTreeWidgetItem *item = m_blameList->currentItem();
        if (!item)
            return;
        const BlameCommit commit = m_blame.commits.value(item->data(0, CommitIdRole).toString());
        if (!commit.previousId.isEmpty())
            loadBlame(commit.previousPath, commit.previousId, commit.previousId.left(7));
    });
    auto *blameTexts = new QVBoxLayout;
    blameTexts->setSpacing(2);
    blameTexts->addWidget(m_blameSubject);
    blameTexts->addWidget(m_blameInfo);
    auto *blameBar = new QFrame(this);
    blameBar->setObjectName(QStringLiteral("PanelHeader"));
    auto *blameBarLayout = new QHBoxLayout(blameBar);
    blameBarLayout->setContentsMargins(12, 7, 10, 7);
    blameBarLayout->setSpacing(6);
    blameBarLayout->addLayout(blameTexts, 1);
    blameBarLayout->addWidget(m_blameShowCommit);
    blameBarLayout->addWidget(m_blameBefore);
    auto *blamePage = new QWidget(this);
    auto *blameLayout = new QVBoxLayout(blamePage);
    blameLayout->setContentsMargins(0, 0, 0, 0);
    blameLayout->setSpacing(0);
    blameLayout->addWidget(m_blameList, 1);
    blameLayout->addWidget(blameBar);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(historyPage);
    m_pages->addWidget(blamePage);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(top);
    layout->addWidget(m_pages, 1);
}

void FileHistoryView::open(const QString &path, Page page)
{
    m_path = path;
    ++m_request; // answers still on their way belong to the previous file
    m_historyLoaded = false;
    m_blameLoaded = false;
    m_commits.clear();
    m_blame = Blame();
    m_blamePath = path;
    m_blameCommit.clear();
    m_title->setText(path);
    m_commitList->clear();
    m_blameList->clear();
    m_diff->clear();
    showPage(page);
}

void FileHistoryView::showPage(Page page)
{
    const bool history = page == Page::History;
    (history ? m_historyTab : m_blameTab)->setChecked(true);
    m_pages->setCurrentIndex(history ? 0 : 1);
    // Each page asks git the first time it is shown.
    if (history && !m_historyLoaded)
        loadHistory();
    else if (!history && !m_blameLoaded)
        loadBlame(m_path, QString(), QString());
    else if (history)
        m_subtitle->setText(m_commits.size() == 1 ? tr("1 commit changed this file")
                                                  : tr("%L1 commits changed this file").arg(m_commits.size()));
    else
        m_subtitle->setText(m_blameCommit.isEmpty() ? tr("Who last changed each line")
                                                    : tr("Who last changed each line · as of commit %1").arg(m_blameCommit.left(7)));
}

void FileHistoryView::loadHistory()
{
    m_historyLoaded = true;
    m_subtitle->setText(tr("Reading the history…"));
    GitCommand command;
    command.args = fileHistoryArguments(m_path, HistoryLimit);
    command.workDir = m_repositoryPath;
    const int request = ++m_request;
    m_queue->run(command, this, [this, request](const GitResult &result) {
        if (request != m_request)
            return;
        m_commits = result.ok() ? parseFileHistory(result.out) : QList<FileCommit>();
        m_commitList->clear();
        for (const FileCommit &commit : std::as_const(m_commits)) {
            QString description = commit.subject;
            if (!commit.oldPath.isEmpty())
                description += tr("   ·  renamed, was %1").arg(commit.oldPath);
            auto *item = new QTreeWidgetItem(
                m_commitList, {description, dateTime(commit.time), commit.author, commit.id.left(7)});
            item->setToolTip(ColDescription, description);
        }
        if (m_commits.isEmpty()) {
            m_subtitle->setText(tr("No commit has changed this file yet"));
            m_commitInfo->clear();
            m_showCommit->setEnabled(false);
            m_blameAtCommit->setEnabled(false);
        } else {
            m_subtitle->setText(m_commits.size() == 1 ? tr("1 commit changed this file")
                                                      : tr("%L1 commits changed this file").arg(m_commits.size()));
            m_commitList->setCurrentItem(m_commitList->topLevelItem(0));
        }
    });
}

void FileHistoryView::historySelected()
{
    const int row = m_commitList->currentIndex().row();
    const bool valid = row >= 0 && row < m_commits.size();
    m_showCommit->setEnabled(valid);
    m_blameAtCommit->setEnabled(valid);
    if (!valid)
        return;
    const FileCommit commit = m_commits.at(row);
    m_commitInfo->setText(QStringLiteral("<b>%1</b> · %2 · %3")
                              .arg(commit.subject.toHtmlEscaped(), commit.author.toHtmlEscaped(), commit.id.left(7)));
    GitCommand command;
    command.args = fileCommitDiffArguments(commit);
    command.workDir = m_repositoryPath;
    const int request = ++m_request;
    m_queue->run(command, this, [this, request](const GitResult &result) {
        if (request != m_request)
            return;
        QString text = QString::fromUtf8(result.out);
        if (text.trimmed().isEmpty())
            text = tr("This commit is a merge; it has no changes of its own in this file.");
        m_diff->showDiff(text);
    });
}

void FileHistoryView::loadBlame(const QString &path, const QString &commit, const QString &commitLabel)
{
    m_blameLoaded = true;
    m_blamePath = path;
    m_blameCommit = commit;
    m_subtitle->setText(tr("Reading who changed each line…"));
    GitCommand command;
    command.args = blameArguments(path, commit);
    command.workDir = m_repositoryPath;
    const int request = ++m_request;
    m_queue->run(command, this, [this, request, commitLabel](const GitResult &result) {
        if (request != m_request)
            return;
        m_blame = result.ok() ? parseBlame(result.out) : Blame();
        fillBlame(m_blame);
        if (!result.ok())
            m_subtitle->setText(tr("Git could not tell who changed the lines: %1").arg(QString::fromUtf8(result.err).trimmed()));
        else if (commitLabel.isEmpty())
            m_subtitle->setText(tr("Who last changed each line"));
        else
            m_subtitle->setText(tr("Who last changed each line · as of commit %1").arg(commitLabel));
    });
}

void FileHistoryView::fillBlame(const Blame &blame)
{
    m_blameList->clear();
    const QFont fixed = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    const bool dark = Theme::isDark();
    // Lines of the same commit that follow each other form a block; blocks get two shades in
    // turn so the eye sees where one ends.
    const QColor band = dark ? QColor(0x1b, 0x20, 0x22) : QColor(0xf1, 0xf4, 0xf2);
    bool shaded = false;
    QString previous;
    const int count = int(qMin<qsizetype>(blame.lines.size(), BlameLineLimit));
    QList<QTreeWidgetItem *> items;
    items.reserve(count);
    for (int i = 0; i < count; ++i) {
        const BlameLine &line = blame.lines.at(i);
        const bool first = line.commitId != previous;
        if (first && i > 0)
            shaded = !shaded;
        previous = line.commitId;
        auto *item = new QTreeWidgetItem;
        if (first) {
            // The details are written once, on the first line of the block.
            const BlameCommit commit = blame.commits.value(line.commitId);
            const bool pending = isUncommitted(line.commitId);
            item->setText(BlameCommitId, pending ? QString() : line.commitId.left(7));
            item->setText(BlameAuthor, pending ? tr("Not committed yet") : commit.author);
            item->setText(BlameDate, pending ? QString() : date(commit.time));
            item->setFont(BlameCommitId, fixed);
            item->setForeground(BlameCommitId, Theme::accent());
        }
        item->setText(BlameNumber, QString::number(i + 1));
        item->setTextAlignment(BlameNumber, int(Qt::AlignRight | Qt::AlignVCenter));
        item->setForeground(BlameNumber, palette().color(QPalette::PlaceholderText));
        // Tabs would be drawn as nothing in a table cell; show them as four spaces.
        item->setText(BlameText, QString(line.text).replace(QLatin1Char('\t'), QStringLiteral("    ")));
        item->setFont(BlameText, fixed);
        item->setData(0, CommitIdRole, line.commitId);
        item->setData(0, ShadedRole, shaded);
        if (shaded) {
            for (int column = 0; column <= BlameText; ++column)
                item->setBackground(column, band);
        }
        items.append(item);
    }
    m_blameList->addTopLevelItems(items);
    const bool any = !items.isEmpty();
    m_blameShowCommit->setEnabled(false);
    m_blameBefore->setEnabled(false);
    m_blameSubject->setText(any ? tr("Click a line to see its commit")
                                : tr("Nothing to show: the file is empty, binary or not in git yet"));
    m_blameInfo->setText(blame.lines.size() > BlameLineLimit
                             ? tr("Only the first %L1 lines are shown.").arg(BlameLineLimit)
                             : QString());
}

void FileHistoryView::blameSelected()
{
    QTreeWidgetItem *item = m_blameList->currentItem();
    if (!item)
        return;
    const QString id = item->data(0, CommitIdRole).toString();
    const BlameCommit commit = m_blame.commits.value(id);
    int lines = 0;
    for (const BlameLine &line : std::as_const(m_blame.lines))
        lines += line.commitId == id ? 1 : 0;

    // Tint every line of the same commit, so its other changes in the file stand out.
    const bool dark = Theme::isDark();
    const QBrush tint = dark ? QColor(0x1c, 0x2f, 0x27) : QColor(0xdf, 0xf1, 0xe7);
    const QBrush band = dark ? QColor(0x1b, 0x20, 0x22) : QColor(0xf1, 0xf4, 0xf2);
    for (int row = 0; row < m_blameList->topLevelItemCount(); ++row) {
        QTreeWidgetItem *other = m_blameList->topLevelItem(row);
        const bool same = other->data(0, CommitIdRole).toString() == id;
        const QBrush back = same ? tint : other->data(0, ShadedRole).toBool() ? band : QBrush();
        for (int column = 0; column <= BlameText; ++column)
            other->setBackground(column, back);
    }
    const QString share = lines == 1 ? tr("last change of 1 line in this file")
                                     : tr("last change of %L1 lines in this file").arg(lines);
    if (isUncommitted(id)) {
        m_blameSubject->setText(tr("<b>Not committed yet</b>"));
        m_blameInfo->setText(lines == 1 ? tr("1 line is changed on disk and not in any commit")
                                        : tr("%L1 lines are changed on disk and not in any commit").arg(lines));
    } else {
        m_blameSubject->setText(QStringLiteral("<b>%1</b>").arg(commit.subject.toHtmlEscaped()));
        m_blameInfo->setText(QStringLiteral("%1 · %2 · %3 · %4").arg(commit.author, dateTime(commit.time), id.left(7), share));
    }
    m_blameShowCommit->setEnabled(!isUncommitted(id));
    m_blameBefore->setEnabled(!commit.previousId.isEmpty());
}

} // namespace vetka
