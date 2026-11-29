#include "ConflictEditor.h"
#include "DiffView.h"
#include "Theme.h"

#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QFontDatabase>
#include <QFrame>
#include <QHBoxLayout>
#include <QLabel>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollBar>
#include <QSplitter>
#include <QTextBlock>
#include <QUrl>
#include <QVBoxLayout>

namespace vetka {

namespace {

// Header lines of open conflicts in the two upper panes start with this, so the panes can put
// buttons on exactly those lines.
const QString OpenMark = QStringLiteral("▌ ");
constexpr qsizetype MaxFileSize = 2 * 1024 * 1024;

struct Paint {
    int firstLine;
    int lastLine;
    QColor back;
    QColor ink;
};

// Colours whole lines of a text view.
void paintLines(DiffView *view, const QList<Paint> &paints)
{
    QList<QTextEdit::ExtraSelection> marks;
    for (const Paint &paint : paints) {
        for (int line = paint.firstLine; line <= paint.lastLine; ++line) {
            const QTextBlock block = view->document()->findBlockByNumber(line);
            if (!block.isValid())
                break;
            QTextEdit::ExtraSelection mark;
            mark.cursor = QTextCursor(block);
            mark.format.setBackground(paint.back);
            mark.format.setForeground(paint.ink);
            mark.format.setProperty(QTextFormat::FullWidthSelection, true);
            marks.append(mark);
        }
    }
    view->setExtraSelections(marks);
}

struct Colours {
    QColor mineBack, mineInk, theirsBack, theirsInk, openBack, openInk, doneBack, doneInk;
};
Colours colours()
{
    if (Theme::isDark())
        return {QColor(0x17, 0x30, 0x1f), QColor(0xc5, 0xf0, 0xd3), QColor(0x1c, 0x2a, 0x40), QColor(0xcf, 0xe0, 0xff),
                QColor(0x3a, 0x2c, 0x12), QColor(0xff, 0xcf, 0x80), QColor(0x20, 0x26, 0x2a), QColor(0x6f, 0x7d, 0x77)};
    return {QColor(0xe3, 0xf6, 0xea), QColor(0x14, 0x53, 0x2d), QColor(0xe4, 0xee, 0xfd), QColor(0x1f, 0x3f, 0x7a),
            QColor(0xfd, 0xf0, 0xd5), QColor(0x8a, 0x5a, 0x00), QColor(0xee, 0xf0, 0xef), QColor(0x8a, 0x94, 0x90)};
}

DiffView *makeView(QWidget *parent)
{
    auto *view = new DiffView(parent);
    view->setObjectName(QStringLiteral("Diff"));
    view->setFrameShape(QFrame::NoFrame);
    view->setLineWrapMode(QPlainTextEdit::NoWrap);
    view->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    return view;
}

// The name git wrote behind a marker line, for example "HEAD" in "<<<<<<< HEAD".
QString markerLabel(const QString &text, qsizetype markerLineStart)
{
    const qsizetype end = text.indexOf(QLatin1Char('\n'), markerLineStart);
    return text.mid(markerLineStart + 8, (end < 0 ? text.size() : end) - markerLineStart - 8).trimmed();
}

} // namespace

ConflictEditor::ConflictEditor(QWidget *parent) : QWidget(parent)
{
    // --- Heading ----------------------------------------------------------------------------
    auto *title = new QLabel(tr("Resolve conflicts"), this);
    QFont big = title->font();
    big.setPointSizeF(big.pointSizeF() * 1.35);
    title->setFont(big);
    m_subtitle = new QLabel(this);
    m_left = new QLabel(this);
    auto *previous = new QPushButton(tr("↑ Previous"), this);
    auto *next = new QPushButton(tr("↓ Next"), this);
    for (QPushButton *button : {previous, next})
        button->setObjectName(QStringLiteral("Tool"));
    connect(previous, &QPushButton::clicked, this, [this] { jump(-1); });
    connect(next, &QPushButton::clicked, this, [this] { jump(1); });
    auto *titles = new QVBoxLayout;
    titles->setSpacing(4);
    titles->addWidget(title);
    titles->addWidget(m_subtitle);
    auto *heading = new QFrame(this);
    heading->setObjectName(QStringLiteral("PanelHeader"));
    auto *headingLayout = new QHBoxLayout(heading);
    headingLayout->setContentsMargins(16, 10, 14, 10);
    headingLayout->setSpacing(10);
    headingLayout->addLayout(titles, 1);
    headingLayout->addWidget(m_left);
    headingLayout->addWidget(previous);
    headingLayout->addWidget(next);

    // --- The two versions -------------------------------------------------------------------
    const auto pane = [this](QLabel *&paneTitle, DiffView *&view, const QString &allLabel, Side side) {
        paneTitle = new QLabel(this);
        auto *all = new QPushButton(allLabel, this);
        all->setObjectName(QStringLiteral("Small"));
        connect(all, &QPushButton::clicked, this, [this, side] { chooseAll(side); });
        auto *bar = new QFrame(this);
        bar->setObjectName(QStringLiteral("PanelHeader"));
        auto *barLayout = new QHBoxLayout(bar);
        barLayout->setContentsMargins(12, 4, 8, 4);
        barLayout->addWidget(paneTitle, 1);
        barLayout->addWidget(all);
        view = makeView(this);
        view->setReadOnly(true);
        view->setBlockPrefix(OpenMark);
        view->setBlockActions({side == Mine ? tr("Use mine") : tr("Use theirs")});
        connect(view, &DiffView::blockActionTriggered, this,
                [this, side](int block, int) { chooseFromPane(block, side); });
        auto *widget = new QWidget(this);
        auto *layout = new QVBoxLayout(widget);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(0);
        layout->addWidget(bar);
        layout->addWidget(view, 1);
        return widget;
    };
    auto *sides = new QSplitter(Qt::Horizontal, this);
    sides->addWidget(pane(m_mineTitle, m_mineView, tr("Use mine for all"), Mine));
    sides->addWidget(pane(m_theirsTitle, m_theirsView, tr("Use theirs for all"), Theirs));
    sides->setChildrenCollapsible(false);
    sides->setHandleWidth(1);
    // The two panes scroll together, as far as their lengths allow.
    connect(m_mineView->verticalScrollBar(), &QScrollBar::valueChanged, m_theirsView->verticalScrollBar(),
            &QScrollBar::setValue);
    connect(m_theirsView->verticalScrollBar(), &QScrollBar::valueChanged, m_mineView->verticalScrollBar(),
            &QScrollBar::setValue);

    // --- The result -------------------------------------------------------------------------
    auto *resultTitle = new QLabel(tr("<b>Result</b> · this is what gets saved, and you can type in it"), this);
    resultTitle->setObjectName(QStringLiteral("PanelTitle"));
    m_result = makeView(this);
    m_result->setBlockPrefix(QStringLiteral("<<<<<<<"));
    m_result->setBlockActions({tr("Use mine"), tr("Use theirs"), tr("Use both")});
    connect(m_result, &DiffView::blockActionTriggered, this, [this](int block, int action) {
        choose(block, action == 0 ? Mine : action == 1 ? Theirs : Both);
    });
    connect(m_result, &QPlainTextEdit::textChanged, this, [this] {
        if (!m_busy)
            resultChanged();
    });
    auto *resultPanel = new QWidget(this);
    auto *resultLayout = new QVBoxLayout(resultPanel);
    resultLayout->setContentsMargins(0, 0, 0, 0);
    resultLayout->setSpacing(0);
    resultLayout->addWidget(resultTitle);
    resultLayout->addWidget(m_result, 1);

    auto *middle = new QSplitter(Qt::Vertical, this);
    middle->addWidget(sides);
    middle->addWidget(resultPanel);
    middle->setSizes({300, 300});
    middle->setChildrenCollapsible(false);
    middle->setHandleWidth(1);

    // --- Bottom bar ---------------------------------------------------------------------------
    m_fileLabel = new QLabel(this);
    auto *external = new QPushButton(tr("Open in external editor"), this);
    external->setObjectName(QStringLiteral("Tool"));
    external->setToolTip(tr("Opens the file in the program your system uses for it. Come back and choose "
                            "\"Mark as resolved\" from the file's right-click menu when you are done."));
    connect(external, &QPushButton::clicked, this, [this] {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QDir(m_repoPath).absoluteFilePath(m_relativePath)));
    });
    auto *cancel = new QPushButton(tr("Cancel"), this);
    cancel->setObjectName(QStringLiteral("Tool"));
    connect(cancel, &QPushButton::clicked, this, &ConflictEditor::cancelled);
    m_save = new QPushButton(tr("Save and mark resolved"), this);
    m_save->setObjectName(QStringLiteral("Primary"));
    connect(m_save, &QPushButton::clicked, this, &ConflictEditor::save);
    auto *bar = new QFrame(this);
    bar->setObjectName(QStringLiteral("StatusStrip"));
    auto *barLayout = new QHBoxLayout(bar);
    barLayout->setContentsMargins(14, 8, 14, 8);
    barLayout->setSpacing(10);
    barLayout->addWidget(m_fileLabel, 1);
    barLayout->addWidget(external);
    barLayout->addWidget(cancel);
    barLayout->addWidget(m_save);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(heading);
    layout->addWidget(middle, 1);
    layout->addWidget(bar);
}

bool ConflictEditor::open(const QString &repoPath, const QString &relativePath, bool mineIsOurs,
                          const QString &currentBranch, QString *problem)
{
    QFile source(QDir(repoPath).absoluteFilePath(relativePath));
    if (!source.open(QIODevice::ReadOnly)) {
        *problem = tr("The file is not there. One side probably deleted it; use the right-click menu to decide.");
        return false;
    }
    if (source.size() > MaxFileSize) {
        *problem = tr("The file is too large to edit here.");
        return false;
    }
    const ConflictFile file = decodeConflictFile(source.readAll());
    if (!file.readable) {
        *problem = tr("This is not a plain text file in UTF-8, so editing it here could damage it.");
        return false;
    }
    const QList<ConflictBlock> blocks = findConflicts(file.text);
    if (blocks.isEmpty()) {
        *problem = tr("The file has no conflict markers. It may be a conflict about deleting or renaming the "
                      "file; use the right-click menu to decide.");
        return false;
    }

    m_repoPath = repoPath;
    m_relativePath = relativePath;
    m_mineIsOurs = mineIsOurs;
    m_file = file;
    m_originalText = file.text;
    m_original = blocks;

    // Git wrote a name behind each marker line. "HEAD" means "where you are", which is clearer
    // as the branch name.
    QString oursName = markerLabel(file.text, blocks.first().start);
    const qsizetype closing = file.text.lastIndexOf(QLatin1String(">>>>>>>"), blocks.first().end - 1);
    const QString theirsName = markerLabel(file.text, closing);
    if (oursName == QLatin1String("HEAD") && !currentBranch.isEmpty() && mineIsOurs)
        oursName = currentBranch;
    const QString mineName = mineIsOurs ? oursName : theirsName;
    const QString otherName = mineIsOurs ? theirsName : oursName;
    m_mineTitle->setText(tr("<b>Mine</b> · %1").arg(mineName.toHtmlEscaped()));
    m_theirsTitle->setText(tr("<b>Theirs</b> · %1").arg(otherName.toHtmlEscaped()));
    m_subtitle->setText(QDir::toNativeSeparators(relativePath));
    m_fileLabel->setText(QDir::toNativeSeparators(relativePath));

    m_busy = true;
    m_result->setPlainText(file.text);
    m_busy = false;
    m_open.clear();
    resultChanged();
    m_result->verticalScrollBar()->setValue(0);
    jump(1);
    return true;
}

void ConflictEditor::resultChanged()
{
    // Which of the original conflicts are still in the result? They are matched by their content,
    // in order, so typing elsewhere in the result does not confuse the count.
    const QList<ConflictBlock> left = findConflicts(m_result->toPlainText());
    QList<int> open;
    int candidate = 0;
    for (const ConflictBlock &block : left) {
        int found = -1;
        for (int i = candidate; i < m_original.size(); ++i) {
            if (m_original.at(i).ours == block.ours && m_original.at(i).theirs == block.theirs) {
                found = i;
                candidate = i + 1;
                break;
            }
        }
        open.append(found);
    }
    const bool changed = open != m_open || m_mineView->document()->isEmpty();
    m_open = open;
    m_left->setText(left.isEmpty() ? tr("All conflicts decided")
                                   : tr("%1 of %2 conflicts left").arg(left.size()).arg(m_original.size()));
    m_left->setStyleSheet(QStringLiteral("color: %1;").arg(left.isEmpty() ? Theme::accent().name()
                                                                           : colours().openInk.name()));
    m_save->setEnabled(left.isEmpty());
    m_save->setToolTip(left.isEmpty() ? QString() : tr("Decide every conflict first"));
    paintResult();
    if (changed)
        rebuildSides();
}

void ConflictEditor::paintResult()
{
    const Colours c = colours();
    const QString text = m_result->toPlainText();
    QList<Paint> paints;
    const QList<ConflictBlock> left = findConflicts(text);
    for (const ConflictBlock &block : left) {
        const int first = m_result->document()->findBlock(block.start).blockNumber();
        const int last = m_result->document()->findBlock(qMax(block.start, block.end - 1)).blockNumber();
        paints.append({first, last, c.openBack, c.openInk});
    }
    m_busy = true; // colouring must not count as an edit
    paintLines(m_result, paints);
    m_busy = false;
}

void ConflictEditor::rebuildSides()
{
    const Colours c = colours();
    const int scroll = m_mineView->verticalScrollBar()->value();
    for (const Side side : {Mine, Theirs}) {
        const bool takeOurs = (side == Mine) == m_mineIsOurs;
        QString text;
        QList<Paint> paints;
        qsizetype position = 0;
        const auto lineCount = [&text] { return int(text.count(QLatin1Char('\n'))); };
        for (int i = 0; i < m_original.size(); ++i) {
            const ConflictBlock &block = m_original.at(i);
            text += m_originalText.mid(position, block.start - position);
            const bool open = m_open.contains(i);
            const int header = lineCount();
            text += open ? OpenMark + tr("Conflict %1").arg(i + 1) : tr("✓ Conflict %1 · decided").arg(i + 1);
            text += QLatin1Char('\n');
            QString lines = takeOurs ? block.ours : block.theirs;
            if (!lines.isEmpty() && !lines.endsWith(QLatin1Char('\n')))
                lines += QLatin1Char('\n');
            text += lines;
            const int last = lineCount() - 1;
            if (!open)
                paints.append({header, last, c.doneBack, c.doneInk});
            else if (side == Mine)
                paints.append({header, last, c.mineBack, c.mineInk});
            else
                paints.append({header, last, c.theirsBack, c.theirsInk});
            position = block.end;
        }
        text += m_originalText.mid(position);
        DiffView *view = side == Mine ? m_mineView : m_theirsView;
        view->setPlainText(text);
        paintLines(view, paints);
    }
    m_mineView->verticalScrollBar()->setValue(scroll);
}

void ConflictEditor::choose(int openIndex, Side side)
{
    const QList<ConflictBlock> left = findConflicts(m_result->toPlainText());
    if (openIndex < 0 || openIndex >= left.size())
        return;
    const ConflictBlock &block = left.at(openIndex);
    ConflictChoice choice = ConflictChoice::Both;
    if (side != Both)
        choice = (side == Mine) == m_mineIsOurs ? ConflictChoice::Ours : ConflictChoice::Theirs;
    // Replacing through a cursor keeps Ctrl+Z working in the result.
    QTextCursor cursor(m_result->document());
    cursor.setPosition(int(block.start));
    cursor.setPosition(int(block.end), QTextCursor::KeepAnchor);
    cursor.insertText(resolvedLines(block, choice));
}

void ConflictEditor::chooseAll(Side side)
{
    QTextCursor group(m_result->document());
    group.beginEditBlock(); // one Ctrl+Z takes the whole step back
    while (!findConflicts(m_result->toPlainText()).isEmpty())
        choose(0, side);
    group.endEditBlock();
}

void ConflictEditor::chooseFromPane(int paneBlock, Side side)
{
    // The pane counts only its open conflicts; find which original conflict that is, then where
    // it sits among the conflicts left in the result.
    QList<int> openOriginals;
    for (int i = 0; i < m_original.size(); ++i) {
        if (m_open.contains(i))
            openOriginals.append(i);
    }
    if (paneBlock >= 0 && paneBlock < openOriginals.size())
        choose(int(m_open.indexOf(openOriginals.at(paneBlock))), side);
}

void ConflictEditor::jump(int direction)
{
    const QList<ConflictBlock> left = findConflicts(m_result->toPlainText());
    if (left.isEmpty())
        return;
    const int here = m_result->textCursor().position();
    int target = direction > 0 ? 0 : int(left.size()) - 1; // wraps around
    if (direction > 0) {
        for (int i = 0; i < left.size(); ++i) {
            if (left.at(i).start > here) {
                target = i;
                break;
            }
        }
    } else {
        for (int i = int(left.size()) - 1; i >= 0; --i) {
            if (left.at(i).start < here) {
                target = i;
                break;
            }
        }
    }
    QTextCursor cursor(m_result->document());
    cursor.setPosition(int(left.at(target).start));
    m_result->setTextCursor(cursor);
    m_result->centerCursor();

    // Show the same conflict in the upper panes.
    const int original = target < m_open.size() ? m_open.at(target) : -1;
    if (original >= 0) {
        for (DiffView *view : {m_mineView, m_theirsView}) {
            const QTextCursor found = view->document()->find(OpenMark + tr("Conflict %1").arg(original + 1));
            if (found.isNull())
                continue;
            QTextCursor top(view->document());
            top.setPosition(found.selectionStart());
            view->setTextCursor(top);
            view->centerCursor();
        }
    }
}

void ConflictEditor::save()
{
    const QString path = QDir(m_repoPath).absoluteFilePath(m_relativePath);
    const QByteArray bytes = encodeConflictFile(m_file, m_result->toPlainText());
    QFile target(path);
    if (!target.open(QIODevice::WriteOnly) || target.write(bytes) != bytes.size()) {
        QMessageBox::warning(this, tr("Resolve conflicts"),
                             tr("Could not save %1:\n%2").arg(QDir::toNativeSeparators(path), target.errorString()));
        return;
    }
    target.close();
    emit resolved(m_relativePath);
}

} // namespace vetka
