#include "DiffView.h"

#include <QApplication>
#include <QPushButton>
#include <QScrollBar>
#include <QTextBlock>

namespace vetka {

namespace {
const char BlockProperty[] = "vetkaBlock";
const char ActionProperty[] = "vetkaAction";
} // namespace

DiffView::DiffView(QWidget *parent) : QPlainTextEdit(parent)
{
    // updateRequest fires whenever the visible text changes or scrolls.
    connect(this, &QPlainTextEdit::updateRequest, this, [this] { placeButtons(); });
    connect(this, &QPlainTextEdit::textChanged, this, [this] { placeButtons(); });
}

void DiffView::setBlockActions(const QStringList &labels)
{
    if (m_labels == labels)
        return;
    m_labels = labels;
    // The labels changed, so the old buttons are of no use.
    qDeleteAll(m_buttons);
    m_buttons.clear();
    placeButtons();
}

void DiffView::setBlockPrefix(const QString &prefix)
{
    m_prefix = prefix;
    placeButtons();
}

void DiffView::resizeEvent(QResizeEvent *event)
{
    QPlainTextEdit::resizeEvent(event);
    placeButtons();
}

QPushButton *DiffView::buttonAt(int position)
{
    while (m_buttons.size() <= position) {
        // The buttons live inside the text area (the "viewport"), on top of the text.
        auto *button = new QPushButton(viewport());
        button->setObjectName(QStringLiteral("BlockButton"));
        button->setCursor(Qt::ArrowCursor);
        button->setFont(QApplication::font()); // not the fixed-width font of the text
        button->setFocusPolicy(Qt::NoFocus);
        connect(button, &QPushButton::clicked, this, [this, button] {
            emit blockActionTriggered(button->property(BlockProperty).toInt(),
                                      button->property(ActionProperty).toInt());
        });
        m_buttons.append(button);
    }
    return m_buttons.at(position);
}

void DiffView::placeButtons()
{
    int used = 0;
    if (!m_labels.isEmpty()) {
        // Count the block headers above the first visible line, so every button knows the
        // number of its block.
        QTextBlock block = firstVisibleBlock();
        int blockNumber = 0;
        for (QTextBlock before = document()->begin(); before.isValid() && before != block; before = before.next()) {
            if (before.text().startsWith(m_prefix))
                ++blockNumber;
        }
        const int viewHeight = viewport()->height();
        for (; block.isValid(); block = block.next()) {
            const QRectF area = blockBoundingGeometry(block).translated(contentOffset());
            if (area.top() > viewHeight)
                break;
            if (!block.text().startsWith(m_prefix))
                continue;
            int right = viewport()->width() - 6;
            // Last label first, because the buttons are laid out from the right edge.
            for (int action = int(m_labels.size()) - 1; action >= 0; --action) {
                QPushButton *button = buttonAt(used++);
                button->setText(m_labels.at(action));
                button->setProperty(BlockProperty, blockNumber);
                button->setProperty(ActionProperty, action);
                const int width = button->sizeHint().width();
                const int height = qMax(14, int(area.height()) - 2);
                button->setGeometry(right - width, int(area.top()) + 1, width, height);
                button->show();
                right -= width + 4;
            }
            ++blockNumber;
        }
    }
    for (int i = used; i < m_buttons.size(); ++i)
        m_buttons.at(i)->hide();
}

} // namespace vetka
