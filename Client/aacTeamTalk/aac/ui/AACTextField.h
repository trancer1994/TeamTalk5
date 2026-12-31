#pragma once

#include <QWidget>
#include <QString>
#include <QRect>
#include <QTimer>
#include <QStack>

class AACAccessibilityManager;
class QInputMethodEvent;
class QKeyEvent;
class QTextLayout;

// The app's own text box, for one line or several. Every box people write in is one of these.
//
// It never has Qt focus. AACFocusManager decides when the person is here, and hands over
// key presses and dictated text. The AAC keyboard, symbols and predictions call the same
// editing functions, so every way of writing is announced and can be undone.
class AACTextField : public QWidget
{
    Q_OBJECT
public:
    explicit AACTextField(AACAccessibilityManager* mgr,
                          QWidget* parent = nullptr);

    QString text() const;
    // For the app itself, such as filling in a saved name. Does not count as the person editing.
    void setText(const QString& t);

    // For passwords. The text is shown as dots, and cannot be copied. Only its length is said,
    // unless somebody has asked to hear what they type (AACPasswordToggle).
    void setHidesText(bool hide);
    bool hidesText() const;
    // One character at a time. Empty if nobody asked to hear it, or if the app filled it in:
    // a saved password is never said, not even by deleting it.
    QString passwordToSay() const;
    // How long it is, such as "5 characters"
    QString lengthInWords() const;
    // From now on it counts as filled in
    void keepPrivate() { m_filledIn = !m_text.isEmpty(); }
    // What is on the screen, and all that a screen reader is given: dots for a password.
    QString shownText() const;

    void setSeveralLines(bool several);
    bool severalLines() const;
    // In a box with several lines, Enter adds a line. With this on, Enter is passed on
    // through enterPressed instead, and Shift+Enter adds the line.
    void setEnterSends(bool sends);
    // Pressing Space twice after a word puts in a full stop. For messages.
    void setDoubleSpaceFullStop(bool on);
    void setReadOnly(bool readOnly);
    bool isReadOnly() const;
    // Shown while the box is empty
    void setHint(const QString& hint);
    QString hint() const;
    // For a box that other controls write in, such as the AAC keyboard
    void setCursorAlwaysShown(bool always);

    int cursorPosition() const;
    void setCursorPosition(int pos);

    QRect cursorRect(int pos) const;
    int positionAt(const QPoint& point) const;
    // The line on the screen that holds this position
    void lineAt(int pos, int* start, int* end) const;

    // Selection API. Both are -1 when nothing is selected.
    int selectionStart() const;
    int selectionEnd() const;
    QString selectedText() const;
    void setSelection(int start, int end);
    void clearSelection();

    // Semantic highlighting
    void setSemanticTag(const QString& tag);
    QString semanticTag() const;

    // Editing. Each call is one change, announced once and undone in one go.
    void insertText(const QString& text);
    void replaceText(int start, int end, const QString& with);
    // For the AAC keyboard, which works out the whole text for a prediction. It says nothing.
    void changeText(const QString& text, int cursor);
    void deleteLeft();
    // Deletes the sentence the cursor is in, and nothing else. False if there is no sentence.
    bool deleteSentence();
    void deleteRight();
    void deleteWordLeft();
    void deleteWordRight();
    // "word " becomes "word. ". False if that is not what is before the cursor.
    bool fullStopForDoubleSpace();
    void copy();
    void cut();
    void paste();
    bool canUndo() const { return !m_undo.isEmpty() && !m_readOnly; }
    void undo();
    // For an Undo key. Returns what to say about it.
    QString undoInWords();
    // Nothing from before can come back, such as a message that has been sent
    void forgetChanges();
    void redo();

    // Moving and selecting. Left is always left on the screen, also in text that starts on the right.
    void moveCursorLeft();
    void moveCursorRight();
    void moveCursorWordLeft();
    void moveCursorWordRight();
    void extendSelectionLeft();
    void extendSelectionRight();
    void extendSelectionWordLeft();
    void extendSelectionWordRight();
    void selectAll();

    // AACFocusManager calls these while AAC focus is here.
    // False means the box has no use for the key.
    bool takeKey(QKeyEvent* event);
    // Dictation, on-screen keyboards and languages that build letters from several keys
    void takeWriting(QInputMethodEvent* event);
    QVariant answerWriting(Qt::InputMethodQuery question) const;
    Q_INVOKABLE void setHighlighted(bool on);

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

signals:
    void textChanged(const QString& text);
    // Only when the person changed it, not setText
    void textEdited(const QString& text);
    void cursorMoved(int pos);
    // What was just written. Never sent for passwords.
    void typed(const QString& text);
    void enterPressed();

    // Scanning hooks
    void scanningFocusGained();
    void scanningFocusLost();
    void scanningActivated();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void changeEvent(QEvent* event) override;
    void enterEvent(QEnterEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;

private slots:
    void onBlinkTimeout();

private:
    struct Version {
        QString text;
        int cursor = 0;
    };

    AACAccessibilityManager* m_mgr = nullptr;

    QString m_text;
    int     m_cursorPos = 0;
    // The other end of the selection, or -1
    int     m_anchor = -1;
    // Letters still being built, shown at the cursor but not part of the text yet
    QString m_building;
    int     m_buildingCursor = 0;

    bool m_hidesText = false;
    bool m_filledIn = false; // a password with characters in it that were not just typed
    bool m_severalLines = false;
    bool m_enterSends = false;
    bool m_doubleSpace = false;
    bool m_readOnly = false;
    bool m_cursorAlwaysShown = false;
    QString m_hint;

    // Semantic highlighting
    QString m_semanticTag;

    // Cursor blinking
    QTimer  m_blinkTimer;
    bool    m_cursorVisible = true;

    // Metrics
    int borderRoom() const; // the border is thicker in high contrast

    int m_leftPadding   = 6;
    int m_rightPadding  = 6;
    int m_topPadding    = 4;
    int m_bottomPadding = 4;
    // How far a long text has moved so that the cursor can be seen
    QPoint m_scroll;
    // Where Up and Down aim for across short lines, or -1
    qreal m_aimX = -1;

    QRect textRect() const;
    bool showsCursor() const;
    // Arabic, Persian and Hebrew start on the right. The first letter decides, and before there is
    // one, the letters that are on the AAC keyboard.
    bool writesFromRight() const;

    // Drawing, reading and the mouse all measure the text with these
    void layOut(QTextLayout& layout) const;
    QPointF origin(const QTextLayout& layout) const;
    int drawnPos(int pos) const;
    void keepCursorInView();

    // Helpers
    int clampPos(int pos) const;
    int graphemeLeft(int pos) const;
    int graphemeRight(int pos) const;
    int wordBoundaryLeft(int pos) const;
    int wordBoundaryRight(int pos) const;
    static QString dots(const QString& text);

    enum class Said { Everything, Nothing };
    void change(int start, int end, const QString& with, Said said);
    void restore(QStack<Version>& from, QStack<Version>& to);
    void showChange(int start, const QString& before, const QString& after);
    void goTo(int pos, bool select);
    void place(int cursor, int anchor);
    void moveAndSay(int pos, bool select, bool word = false);
    void moveBy(bool left, bool word, bool select);
    int positionOnLine(int step) const;
    void announce(const QString& message);
    bool saysPassword() const;
    static QString spelled(const QString& text);
    void sayPassword(const QString& text);

    QStack<Version> m_undo;
    QStack<Version> m_redo;
};
