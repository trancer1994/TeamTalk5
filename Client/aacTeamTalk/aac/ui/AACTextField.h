#pragma once

#include <QWidget>
#include <QString>
#include <QRect>
#include <QTimer>
#include <QStack>

class AACAccessibilityManager;

class AACTextField : public QWidget
{
    Q_OBJECT
public:
    explicit AACTextField(AACAccessibilityManager* mgr,
                          QWidget* parent = nullptr);

    QString text() const;
    void setText(const QString& t);

    int cursorPosition() const;
    void setCursorPosition(int pos);

    QRect cursorRect(int pos) const;

    // Selection API
    int selectionStart() const;
    int selectionEnd() const;
    void setSelection(int start, int end);
    void clearSelection();

    // Semantic highlighting
    void setSemanticTag(const QString& tag);
    QString semanticTag() const;

    // Word-level cursor jumps
    void moveCursorWordLeft();
    void moveCursorWordRight();

signals:
    void textChanged(const QString& text);
    void textEdited(const QString& text);
    void cursorMoved(int pos);

    // Scanning hooks
    void scanningFocusGained();
    void scanningFocusLost();
    void scanningActivated();

protected:
    void paintEvent(QPaintEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private slots:
    void onBlinkTimeout();

private:
    AACAccessibilityManager* m_mgr = nullptr;

    QString m_text;
    int     m_cursorPos = 0;

    // Selection
    int m_selStart = -1;
    int m_selEnd   = -1;

    // Semantic highlighting
    QString m_semanticTag;

    // Cursor blinking
    QTimer  m_blinkTimer;
    bool    m_cursorVisible = true;

    // Metrics
    int m_leftPadding   = 6;
    int m_rightPadding  = 6;
    int m_topPadding    = 4;
    int m_bottomPadding = 4;

    QRect textRect() const;

    // Helpers
    int clampPos(int pos) const;
    int wordBoundaryLeft(int pos) const;
    int wordBoundaryRight(int pos) const;
    QStack<QString> undoStack;
    QStack<QString> redoStack;
};
