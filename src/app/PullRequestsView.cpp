#include "PullRequestsView.h"

#include "HostingClient.h"
#include "Theme.h"

#include <QButtonGroup>
#include <QDesktopServices>
#include <QDialog>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QSplitter>
#include <QStackedWidget>
#include <QStyle>
#include <QStyledItemDelegate>
#include <QToolButton>
#include <QVBoxLayout>

namespace vetka {

namespace {

// Data kept on each row of the list.
enum Role {
    NumberRole = Qt::UserRole + 1,
    TitleRole,
    LineRole,      // the grey second line
    BadgeRole,     // the small label at the right, may be empty
    BadgeToneRole, // one of Tone
};

// The colour family of a badge.
enum Tone { Quiet, Good, Warn, Bad };

struct ToneColors
{
    QColor back;
    QColor text;
};

ToneColors toneColors(int tone)
{
    const bool dark = Theme::isDark();
    switch (tone) {
    case Good:
        return dark ? ToneColors{QColor(0x1d, 0x3a, 0x2c), QColor(0x7b, 0xdc, 0xa9)}
                    : ToneColors{QColor(0xdc, 0xf1, 0xe6), QColor(0x15, 0x5c, 0x40)};
    case Warn:
        return dark ? ToneColors{QColor(0x3d, 0x2f, 0x16), QColor(0xff, 0xcf, 0x80)}
                    : ToneColors{QColor(0xfb, 0xee, 0xd2), QColor(0x7a, 0x4e, 0x00)};
    case Bad:
        return dark ? ToneColors{QColor(0x45, 0x22, 0x1e), QColor(0xff, 0x9d, 0x8a)}
                    : ToneColors{QColor(0xfb, 0xdf, 0xdb), QColor(0x9c, 0x1f, 0x14)};
    default:
        return dark ? ToneColors{QColor(0x2a, 0x32, 0x35), QColor(0xb9, 0xc6, 0xc1)}
                    : ToneColors{QColor(0xe6, 0xeb, 0xe8), QColor(0x3d, 0x4a, 0x45)};
    }
}

const char *toneName(int tone)
{
    switch (tone) {
    case Good:
        return "PullGood";
    case Warn:
        return "PullWarn";
    case Bad:
        return "PullBad";
    default:
        return "PullQuiet";
    }
}

// Gives a label one of the badge looks. The style sheet picks the colours by object name;
// unpolish/polish makes Qt look the style up again after the name changed.
void setTone(QLabel *label, int tone)
{
    label->setObjectName(QLatin1String(toneName(tone)));
    label->style()->unpolish(label);
    label->style()->polish(label);
}

// Draws one row: "#15", the title, a grey line below it, and the badge at the right.
class PullDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;

    QSize sizeHint(const QStyleOptionViewItem &option, const QModelIndex &) const override
    {
        return QSize(200, option.fontMetrics.height() * 2 + 18);
    }

    void paint(QPainter *painter, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        QStyleOptionViewItem cell = option;
        initStyleOption(&cell, index);
        cell.text.clear();
        cell.widget->style()->drawControl(QStyle::CE_ItemViewItem, &cell, painter, cell.widget);

        const bool chosen = cell.state & QStyle::State_Selected;
        const QColor ink = cell.palette.color(chosen ? QPalette::HighlightedText : QPalette::Text);
        QColor grey = cell.palette.color(QPalette::PlaceholderText);
        if (chosen)
            grey = ink;
        const QFontMetrics metrics(cell.font);
        const int lineHeight = metrics.height();
        QRect area = cell.rect.adjusted(12, 8, -12, -8);

        painter->save();
        painter->setRenderHint(QPainter::Antialiasing);
        painter->setFont(cell.font);

        // The number, in a column of its own.
        painter->setPen(grey);
        painter->drawText(QRect(area.left(), area.top(), 46, area.height()), Qt::AlignVCenter | Qt::AlignLeft,
                          QLatin1Char('#') + QString::number(index.data(NumberRole).toInt()));
        area.setLeft(area.left() + 54);

        // The badge, vertically centred at the right.
        const QString badge = index.data(BadgeRole).toString();
        if (!badge.isEmpty()) {
            QFont small = cell.font;
            small.setPointSizeF(small.pointSizeF() * 0.88);
            const QFontMetrics smallMetrics(small);
            const int width = smallMetrics.horizontalAdvance(badge) + 16;
            const QRect box(area.right() - width + 1, area.center().y() - (smallMetrics.height() + 6) / 2, width,
                            smallMetrics.height() + 6);
            const ToneColors colors = toneColors(index.data(BadgeToneRole).toInt());
            painter->setPen(Qt::NoPen);
            painter->setBrush(colors.back);
            painter->drawRoundedRect(box, box.height() / 2.0, box.height() / 2.0);
            painter->setPen(colors.text);
            painter->setFont(small);
            painter->drawText(box, Qt::AlignCenter, badge);
            painter->setFont(cell.font);
            area.setRight(box.left() - 10);
        }

        painter->setPen(ink);
        painter->drawText(QRect(area.left(), area.top(), area.width(), lineHeight), Qt::AlignVCenter | Qt::AlignLeft,
                          metrics.elidedText(index.data(TitleRole).toString(), Qt::ElideRight, area.width()));
        painter->setPen(grey);
        painter->drawText(QRect(area.left(), area.top() + lineHeight + 2, area.width(), lineHeight),
                          Qt::AlignVCenter | Qt::AlignLeft,
                          metrics.elidedText(index.data(LineRole).toString(), Qt::ElideRight, area.width()));
        painter->restore();
    }
};

QString checksText(const ChecksSummary &checks, int *tone, bool brief)
{
    if (checks.failed > 0) {
        *tone = Bad;
        return brief ? PullRequestsView::tr("Checks failed")
                     : PullRequestsView::tr("%1 of %2 checks failed").arg(checks.failed).arg(checks.total);
    }
    if (checks.running > 0) {
        *tone = Warn;
        return brief ? PullRequestsView::tr("Checks running")
                     : PullRequestsView::tr("%1 of %2 checks still running").arg(checks.running).arg(checks.total);
    }
    *tone = Good;
    return brief ? PullRequestsView::tr("Checks passed")
                 : PullRequestsView::tr("✓ %1 of %2 checks passed").arg(checks.passed).arg(checks.total);
}

// Asks how to merge. Returns false when the user cancelled.
bool askMergeMethod(QWidget *parent, const PullRequest &pull, MergeMethod *method)
{
    QDialog dialog(parent);
    dialog.setWindowTitle(PullRequestsView::tr("Merge pull request"));
    dialog.setMinimumWidth(460);
    auto *question = new QLabel(PullRequestsView::tr("Merge #%1 \"%2\" into %3 on the host?")
                                    .arg(pull.number)
                                    .arg(pull.title, pull.targetBranch),
                                &dialog);
    question->setWordWrap(true);
    auto *mergeCommit = new QRadioButton(PullRequestsView::tr("Merge commit: keep all commits and add a merge commit"), &dialog);
    auto *squash = new QRadioButton(PullRequestsView::tr("Squash: combine all commits into one"), &dialog);
    auto *rebase = new QRadioButton(PullRequestsView::tr("Rebase: add the commits one by one, without a merge commit"), &dialog);
    mergeCommit->setChecked(true);
    auto *note = new QLabel(PullRequestsView::tr("This happens on the host right away and cannot be taken back from here."), &dialog);
    note->setObjectName(QStringLiteral("FlowNote"));
    note->setWordWrap(true);
    auto *cancel = new QPushButton(PullRequestsView::tr("Cancel"), &dialog);
    cancel->setObjectName(QStringLiteral("Tool"));
    auto *go = new QPushButton(PullRequestsView::tr("Merge"), &dialog);
    go->setObjectName(QStringLiteral("Primary"));
    go->setAutoDefault(false);
    cancel->setDefault(true); // Enter must not merge by accident
    QObject::connect(cancel, &QPushButton::clicked, &dialog, &QDialog::reject);
    QObject::connect(go, &QPushButton::clicked, &dialog, &QDialog::accept);
    auto *buttons = new QHBoxLayout;
    buttons->addStretch(1);
    buttons->addWidget(cancel);
    buttons->addWidget(go);
    auto *layout = new QVBoxLayout(&dialog);
    layout->setContentsMargins(20, 18, 20, 16);
    layout->setSpacing(8);
    layout->addWidget(question);
    layout->addSpacing(4);
    layout->addWidget(mergeCommit);
    layout->addWidget(squash);
    layout->addWidget(rebase);
    layout->addSpacing(4);
    layout->addWidget(note);
    layout->addLayout(buttons);
    if (dialog.exec() != QDialog::Accepted)
        return false;
    *method = squash->isChecked() ? MergeMethod::Squash : rebase->isChecked() ? MergeMethod::Rebase : MergeMethod::MergeCommit;
    return true;
}

} // namespace

PullRequestsView::PullRequestsView(QWidget *parent) : QWidget(parent), m_client(new HostingClient(this))
{
    // --- Top line: title, Open/Closed, Refresh, New ---------------------------------------------
    auto *title = new QLabel(tr("Pull requests"), this);
    title->setObjectName(QStringLiteral("FlowTitle"));
    m_where = new QLabel(this);
    m_where->setObjectName(QStringLiteral("FlowNote"));
    auto *names = new QVBoxLayout;
    names->setSpacing(1);
    names->addWidget(title);
    names->addWidget(m_where);

    const auto segment = [this](const QString &text, const char *name) {
        auto *button = new QToolButton(this);
        button->setObjectName(QLatin1String(name));
        button->setText(text);
        button->setCheckable(true);
        return button;
    };
    m_openTab = segment(tr("Open"), "SegLeft");
    m_closedTab = segment(tr("Closed"), "SegRight");
    m_openTab->setChecked(true);
    auto *tabs = new QButtonGroup(this); // only one of the two can be pressed
    tabs->addButton(m_openTab);
    tabs->addButton(m_closedTab);
    connect(m_openTab, &QToolButton::clicked, this, &PullRequestsView::reload);
    connect(m_closedTab, &QToolButton::clicked, this, &PullRequestsView::reload);
    m_refresh = new QPushButton(tr("Refresh"), this);
    m_refresh->setObjectName(QStringLiteral("Tool"));
    connect(m_refresh, &QPushButton::clicked, this, &PullRequestsView::reload);
    m_new = new QPushButton(tr("New pull request…"), this);
    m_new->setObjectName(QStringLiteral("Primary"));
    connect(m_new, &QPushButton::clicked, this, &PullRequestsView::newRequested);

    auto *top = new QHBoxLayout;
    top->setContentsMargins(18, 12, 18, 12);
    top->setSpacing(0);
    top->addLayout(names, 1);
    top->addWidget(m_openTab);
    top->addWidget(m_closedTab);
    top->addSpacing(12);
    top->addWidget(m_refresh);
    top->addSpacing(8);
    top->addWidget(m_new);

    // --- Left: the list ---------------------------------------------------------------------------
    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("PullList"));
    m_list->setItemDelegate(new PullDelegate(m_list));
    m_list->setUniformItemSizes(true);
    m_list->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(m_list, &QListWidget::currentRowChanged, this, &PullRequestsView::selectionChanged);
    m_listInfo = new QLabel(this);
    m_listInfo->setObjectName(QStringLiteral("FlowNote"));
    m_listInfo->setWordWrap(true);
    m_listInfo->setContentsMargins(14, 10, 14, 10);
    auto *left = new QWidget(this);
    auto *leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(0);
    leftLayout->addWidget(m_listInfo);
    leftLayout->addWidget(m_list, 1);

    // --- Right: the chosen pull request -----------------------------------------------------------
    m_details = new QWidget(this);
    m_title = new QLabel(m_details);
    m_title->setObjectName(QStringLiteral("FlowTitle"));
    m_title->setWordWrap(true);
    m_title->setTextFormat(Qt::RichText);
    m_title->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_sourceChip = new QLabel(m_details);
    m_sourceChip->setObjectName(QStringLiteral("PullBranch"));
    m_targetChip = new QLabel(m_details);
    m_targetChip->setObjectName(QStringLiteral("PullBranch"));
    auto *arrow = new QLabel(QStringLiteral("→"), m_details);
    arrow->setObjectName(QStringLiteral("FlowNote"));
    m_meta = new QLabel(m_details);
    m_meta->setObjectName(QStringLiteral("FlowNote"));
    // May be cut off at the right instead of forcing the page to be wide.
    m_meta->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    auto *branches = new QHBoxLayout;
    branches->setSpacing(6);
    branches->addWidget(m_sourceChip);
    branches->addWidget(arrow);
    branches->addWidget(m_targetChip);
    branches->addWidget(m_meta, 1);

    m_checks = new QLabel(m_details);
    m_review = new QLabel(m_details);
    m_conflicts = new QLabel(m_details);
    auto *badges = new QHBoxLayout;
    badges->setSpacing(6);
    for (QLabel *badge : {m_checks, m_review, m_conflicts}) {
        setTone(badge, Quiet);
        badges->addWidget(badge);
    }
    badges->addStretch(1);

    m_body = new QLabel(m_details);
    m_body->setWordWrap(true);
    m_body->setTextFormat(Qt::PlainText);
    m_body->setTextInteractionFlags(Qt::TextSelectableByMouse);
    m_commitsTitle = new QLabel(tr("COMMITS"), m_details);
    m_commitsTitle->setObjectName(QStringLiteral("FlowSection"));
    m_commits = new QLabel(m_details);
    m_commits->setTextFormat(Qt::RichText);
    m_commits->setWordWrap(true);
    m_commits->setTextInteractionFlags(Qt::TextSelectableByMouse);

    const auto action = [this](const QString &text, bool primary = false) {
        auto *button = new QPushButton(text, m_details);
        button->setObjectName(primary ? QStringLiteral("Primary") : QStringLiteral("Tool"));
        return button;
    };
    m_merge = action(tr("Merge…"), true);
    m_checkout = action(tr("Check out branch"));
    m_showCommits = action(tr("Show commits in History"));
    m_browser = action(tr("Open in browser ↗"));
    connect(m_merge, &QPushButton::clicked, this, &PullRequestsView::mergeSelected);
    connect(m_checkout, &QPushButton::clicked, this, [this] {
        if (const PullRequest *pull = selected())
            emit checkoutRequested(*pull);
    });
    connect(m_showCommits, &QPushButton::clicked, this, [this] {
        if (const PullRequest *pull = selected())
            emit showCommitsRequested(*pull);
    });
    connect(m_browser, &QPushButton::clicked, this, [this] {
        if (const PullRequest *pull = selected())
            QDesktopServices::openUrl(QUrl(pull->webUrl));
    });
    auto *actions = new QHBoxLayout;
    actions->setSpacing(8);
    for (QPushButton *button : {m_merge, m_checkout, m_showCommits, m_browser})
        actions->addWidget(button);
    actions->addStretch(1);

    auto *detailsLayout = new QVBoxLayout(m_details);
    detailsLayout->setContentsMargins(18, 14, 18, 14);
    detailsLayout->setSpacing(8);
    detailsLayout->addWidget(m_title);
    detailsLayout->addLayout(branches);
    detailsLayout->addLayout(badges);
    detailsLayout->addSpacing(4);
    detailsLayout->addWidget(m_body);
    detailsLayout->addSpacing(4);
    detailsLayout->addWidget(m_commitsTitle);
    detailsLayout->addWidget(m_commits);
    detailsLayout->addSpacing(8);
    detailsLayout->addLayout(actions);
    detailsLayout->addStretch(1);

    m_detailsEmpty = new QLabel(this);
    m_detailsEmpty->setObjectName(QStringLiteral("FlowNote"));
    m_detailsEmpty->setAlignment(Qt::AlignCenter);
    m_detailsEmpty->setWordWrap(true);
    auto *rightStack = new QStackedWidget(this);
    auto *scroll = new QScrollArea(this); // a long text or many commits scroll
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setWidget(m_details);
    rightStack->addWidget(m_detailsEmpty);
    rightStack->addWidget(scroll);

    auto *split = new QSplitter(Qt::Horizontal, this);
    split->addWidget(left);
    split->addWidget(rightStack);
    split->setStretchFactor(0, 4);
    split->setStretchFactor(1, 5);
    split->setChildrenCollapsible(false);
    split->setHandleWidth(1);
    split->setSizes({400, 600}); // the starting share of the two sides
    left->setMinimumWidth(300);

    // --- The message page (no account, not GitHub, ...) -------------------------------------------
    m_message = new QLabel(this);
    m_message->setWordWrap(true);
    m_message->setAlignment(Qt::AlignCenter);
    m_messageButton = new QPushButton(tr("Open Settings"), this);
    m_messageButton->setObjectName(QStringLiteral("Tool"));
    connect(m_messageButton, &QPushButton::clicked, this, &PullRequestsView::settingsRequested);
    auto *messagePage = new QWidget(this);
    auto *messageLayout = new QVBoxLayout(messagePage);
    messageLayout->setContentsMargins(60, 0, 60, 0);
    messageLayout->addStretch(2);
    messageLayout->addWidget(m_message);
    messageLayout->addSpacing(10);
    messageLayout->addWidget(m_messageButton, 0, Qt::AlignHCenter);
    messageLayout->addStretch(3);

    m_pages = new QStackedWidget(this);
    m_pages->addWidget(split);
    m_pages->addWidget(messagePage);

    auto *line = new QFrame(this);
    line->setFrameShape(QFrame::HLine);
    line->setObjectName(QStringLiteral("PullLine"));
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(top);
    layout->addWidget(line);
    layout->addWidget(m_pages, 1);

    clearDetails(QString());
}

void PullRequestsView::setSource(const Source &source)
{
    m_source = source;
    const bool usable = source.problem.isEmpty();
    m_pages->setCurrentIndex(usable ? 0 : 1);
    for (QWidget *control : {static_cast<QWidget *>(m_openTab), static_cast<QWidget *>(m_closedTab),
                             static_cast<QWidget *>(m_refresh), static_cast<QWidget *>(m_new)})
        control->setEnabled(usable);
    if (!usable) {
        ++m_generation; // forget answers still on their way
        m_where->setText(source.project.valid() ? source.project.label() : QString());
        m_message->setText(source.problem);
        m_messageButton->setVisible(source.offerSettings);
        m_list->clear();
        m_pulls.clear();
        emit openCountChanged(-1);
        return;
    }
    m_where->setText(tr("%1 · signed in as %2").arg(source.project.label(), source.account.username));
    reload();
}

void PullRequestsView::showCreated(int number)
{
    m_selectAfterLoad = number;
    m_openTab->setChecked(true);
    reload();
}

void PullRequestsView::reload()
{
    if (!m_source.problem.isEmpty() || !m_source.project.valid())
        return;
    const int generation = ++m_generation;
    const bool open = m_openTab->isChecked();
    // Keep the same pull request selected across a refresh.
    if (m_selectAfterLoad == 0) {
        if (const PullRequest *pull = selected())
            m_selectAfterLoad = pull->number;
    }
    m_listInfo->setText(tr("Asking %1…").arg(QUrl(m_source.project.host).host()));
    m_listInfo->show();
    m_refresh->setEnabled(false);
    m_client->listPulls(m_source.account, m_source.token, m_source.project, open,
                        [this, generation, open](bool ok, const QList<PullRequest> &pulls, const QString &error) {
        if (generation != m_generation)
            return;
        m_refresh->setEnabled(true);
        if (!ok) {
            m_list->clear();
            m_pulls.clear();
            m_listInfo->setText(error);
            clearDetails(QString());
            return;
        }
        if (open)
            emit openCountChanged(pulls.size());
        fillList(pulls);
    });
}

void PullRequestsView::fillList(const QList<PullRequest> &pulls)
{
    const int wanted = m_selectAfterLoad;
    m_selectAfterLoad = 0;
    m_pulls = pulls;
    m_detailed.clear();
    m_list->clear(); // also empties the right side through selectionChanged
    const QDateTime now = QDateTime::currentDateTimeUtc();
    int row = -1;
    for (const PullRequest &pull : pulls) {
        auto *item = new QListWidgetItem(m_list);
        item->setData(NumberRole, pull.number);
        item->setData(TitleRole, pull.title);
        item->setData(LineRole, QStringLiteral("%1 → %2 · %3 · %4")
                                    .arg(pull.sourceBranch, pull.targetBranch, pull.author,
                                         pulls::timeAgo(pull.updated, now)));
        item->setToolTip(pull.title);
        if (pull.merged) {
            item->setData(BadgeRole, tr("Merged"));
            item->setData(BadgeToneRole, Good);
        } else if (!pull.open) {
            item->setData(BadgeRole, tr("Closed"));
            item->setData(BadgeToneRole, Quiet);
        } else if (pull.draft) {
            item->setData(BadgeRole, tr("Draft"));
            item->setData(BadgeToneRole, Quiet);
        }
        if (pull.number == wanted)
            row = m_list->count() - 1;
    }
    if (pulls.isEmpty()) {
        m_listInfo->setText(m_openTab->isChecked() ? tr("There are no open pull requests.")
                                                   : tr("There are no closed pull requests."));
        m_listInfo->show();
        clearDetails(QString());
    } else {
        m_listInfo->hide();
        m_list->setCurrentRow(row >= 0 ? row : 0);
    }

    // The small "Checks passed" badges: one more question per open pull request, for the newest 20.
    const int generation = m_generation;
    int asked = 0;
    for (const PullRequest &pull : pulls) {
        if (!pull.open || pull.draft || pull.headCommit.isEmpty() || ++asked > 20)
            continue;
        const int number = pull.number;
        m_client->pullChecks(m_source.account, m_source.token, m_source.project, pull.headCommit,
                             [this, generation, number](bool ok, const ChecksSummary &checks) {
            if (!ok || generation != m_generation || checks.total == 0)
                return;
            int tone = Quiet;
            const QString text = checksText(checks, &tone, true);
            setBadge(number, text, tone);
        });
    }
}

void PullRequestsView::setBadge(int number, const QString &text, int tone)
{
    for (int row = 0; row < m_list->count(); ++row) {
        QListWidgetItem *item = m_list->item(row);
        if (item->data(NumberRole).toInt() == number) {
            item->setData(BadgeRole, text);
            item->setData(BadgeToneRole, tone);
        }
    }
}

const PullRequest *PullRequestsView::selected() const
{
    const int row = m_list->currentRow();
    if (row < 0 || row >= m_pulls.size())
        return nullptr;
    const auto detailed = m_detailed.constFind(m_pulls.at(row).number);
    return detailed != m_detailed.constEnd() ? &detailed.value() : &m_pulls.at(row);
}

void PullRequestsView::clearDetails(const QString &text)
{
    m_detailsEmpty->setText(text);
    static_cast<QStackedWidget *>(m_detailsEmpty->parentWidget())->setCurrentIndex(0);
}

void PullRequestsView::selectionChanged()
{
    const PullRequest *pull = selected();
    if (!pull) {
        clearDetails(QString());
        return;
    }
    // Show what the list already told us, then fill in the rest when the host answers.
    PullDetails known;
    known.pull = *pull;
    showDetails(known);
    for (QLabel *badge : {m_checks, m_review, m_conflicts})
        badge->hide();
    m_commitsTitle->hide();
    m_commits->setText(tr("Loading…"));

    const int generation = m_generation;
    const int number = pull->number;
    m_client->pullDetails(m_source.account, m_source.token, m_source.project, *pull,
                          [this, generation, number](bool ok, const PullDetails &details, const QString &error) {
        const PullRequest *current = selected();
        if (generation != m_generation || !current || current->number != number)
            return;
        if (!ok) {
            m_commits->setText(error);
            return;
        }
        m_detailed.insert(number, details.pull);
        showDetails(details);
    });
}

void PullRequestsView::showDetails(const PullDetails &details)
{
    const PullRequest &pull = details.pull;
    static_cast<QStackedWidget *>(m_detailsEmpty->parentWidget())->setCurrentIndex(1);
    m_title->setText(QStringLiteral("%1 <span style=\"color:%2; font-weight:normal\">#%3</span>")
                         .arg(pull.title.toHtmlEscaped(), palette().color(QPalette::PlaceholderText).name())
                         .arg(pull.number));
    // A branch of someone else's copy of the project is shown as "owner:branch".
    const bool foreign = !pull.sourceProject.isEmpty() && pull.sourceProject != m_source.project.fullName();
    m_sourceChip->setText(foreign ? pull.sourceProject.section(QLatin1Char('/'), 0, 0) + QLatin1Char(':') + pull.sourceBranch
                               : pull.sourceBranch);
    m_targetChip->setText(pull.targetBranch);
    QStringList meta{tr("opened by %1 %2").arg(pull.author, pulls::timeAgo(pull.created, QDateTime::currentDateTimeUtc()))};
    if (pull.commitCount >= 0)
        meta << (pull.commitCount == 1 ? tr("1 commit") : tr("%1 commits").arg(pull.commitCount));
    if (pull.fileCount >= 0)
        meta << (pull.fileCount == 1 ? tr("1 file") : tr("%1 files").arg(pull.fileCount));
    m_meta->setText(QStringLiteral("· ") + meta.join(QStringLiteral(" · ")));

    // --- Badges ------------------------------------------------------------------------------------
    int tone = Quiet;
    if (pull.merged || !pull.open) {
        m_checks->setText(pull.merged ? tr("Merged") : tr("Closed"));
        setTone(m_checks, pull.merged ? Good : Quiet);
        m_checks->show();
        m_review->hide();
        m_conflicts->hide();
    } else {
        m_checks->setVisible(details.checks.total > 0);
        if (details.checks.total > 0) {
            m_checks->setText(checksText(details.checks, &tone, false));
            setTone(m_checks, tone);
        }
        m_review->show();
        if (pull.draft) {
            m_review->setText(tr("Draft"));
            setTone(m_review, Quiet);
        } else if (details.review == ReviewState::Approved) {
            m_review->setText(tr("Approved"));
            setTone(m_review, Good);
        } else if (details.review == ReviewState::ChangesRequested) {
            m_review->setText(tr("Changes requested"));
            setTone(m_review, Bad);
        } else {
            m_review->setText(tr("Not reviewed yet"));
            setTone(m_review, Warn);
        }
        m_conflicts->setVisible(pull.conflicts != PullRequest::Conflicts::Unknown);
        m_conflicts->setText(pull.conflicts == PullRequest::Conflicts::Present ? tr("Has conflicts") : tr("No conflicts"));
        setTone(m_conflicts, pull.conflicts == PullRequest::Conflicts::Present ? Bad : Good);
    }

    m_body->setText(pull.body.trimmed());
    m_body->setVisible(!pull.body.trimmed().isEmpty());

    // --- Commits -------------------------------------------------------------------------------------
    m_commitsTitle->setVisible(!details.commits.isEmpty());
    const QString mono = QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
    QString rows;
    for (const PullCommit &commit : details.commits) {
        rows += QStringLiteral("<tr><td style=\"font-family:'%1'; color:%2; padding:3px 12px 3px 0\">%3</td>"
                               "<td style=\"padding:3px 0\">%4</td></tr>")
                    .arg(mono, Theme::accent().name(), commit.id.left(7), commit.subject.toHtmlEscaped());
    }
    m_commits->setText(rows.isEmpty() ? QString() : QStringLiteral("<table cellspacing=\"0\">") + rows + QStringLiteral("</table>"));

    // --- Buttons -------------------------------------------------------------------------------------
    m_merge->setVisible(pull.open);
    const bool blocked = pull.draft || pull.conflicts == PullRequest::Conflicts::Present;
    m_merge->setEnabled(!blocked);
    m_merge->setToolTip(pull.draft ? tr("A draft cannot be merged. Mark it as ready on the host first.")
                        : pull.conflicts == PullRequest::Conflicts::Present
                            ? tr("The branches conflict. Merge %1 into %2 yourself, resolve, and push.")
                                  .arg(pull.targetBranch, pull.sourceBranch)
                            : QString());
    m_checkout->setVisible(pull.open);
    m_showCommits->setVisible(!foreign);
    m_browser->setEnabled(!pull.webUrl.isEmpty());
}

void PullRequestsView::mergeSelected()
{
    const PullRequest *chosen = selected();
    if (!chosen)
        return;
    const PullRequest pull = *chosen; // a copy: the list may reload while the dialog is open
    MergeMethod method = MergeMethod::MergeCommit;
    if (!askMergeMethod(this, pull, &method))
        return;
    m_merge->setEnabled(false);
    m_client->mergePull(m_source.account, m_source.token, m_source.project, pull.number, method,
                        [this, pull](bool ok, const QString &error) {
        if (!ok) {
            m_merge->setEnabled(true);
            QMessageBox::warning(this, tr("Merge pull request"),
                                 tr("#%1 was not merged.\n\n%2").arg(pull.number).arg(error));
            return;
        }
        emit merged();
        reload();
    });
}

} // namespace vetka
