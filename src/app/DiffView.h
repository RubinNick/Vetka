#pragma once

#include <QList>
#include <QPlainTextEdit>
#include <QStringList>

class QPushButton;

namespace vetka {

// The text view that shows the changes of a file. On top of plain text it can put small buttons
// (for example "Stage block") at the right end of every block header line, the lines that start
// with "@@".
class DiffView : public QPlainTextEdit {
    Q_OBJECT
public:
    explicit DiffView(QWidget *parent = nullptr);

    // The buttons every block gets, left to right. An empty list removes all buttons.
    void setBlockActions(const QStringList &labels);
    // Which lines count as block headers: those that start with this text. Normally "@@ ".
    void setBlockPrefix(const QString &prefix);

    // Shows git's diff text: skips the technical header above the first block and colours the lines.
    void showDiff(const QString &text);
    // Colours whole lines by their first character: green for added ("+"), red for removed ("-"),
    // blue for block headers ("@@").
    void colourLines();

signals:
    // A button was pressed. "block" counts the blocks from 0; "action" is the position of the
    // label in the list given to setBlockActions().
    void blockActionTriggered(int block, int action);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    // Moves the buttons to the block headers that are visible right now.
    void placeButtons();
    QPushButton *buttonAt(int position);

    QStringList m_labels;
    QString m_prefix = QStringLiteral("@@ ");
    QList<QPushButton *> m_buttons; // reused while scrolling; only as many as fit on screen
};

} // namespace vetka
