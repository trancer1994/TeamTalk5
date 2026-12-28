#pragma once

#include <QWidget>
#include <QStringList>
#include <QTimer>

class QBoxLayout;
class QLabel;
class AACKeyButton;
class AACAccessibilityManager;

class AACMessageBar : public QWidget
{
    Q_OBJECT
public:
    explicit AACMessageBar(AACAccessibilityManager* aac, QWidget* parent = nullptr);

    // Its keys, for AACPagedArea to arrange
    QBoxLayout* keyRow() const { return m_keyRow; }

    // Off when only the keyboard is used. Even when on, it only shows while it has symbols in it.
    void setInUse(bool inUse);
    bool canCollect() const;
    bool isEmpty() const { return m_tokens.isEmpty(); }
    QString symbols() const { return m_tokens.join(" "); }
    QString lastSymbol() const { return m_tokens.isEmpty() ? QString() : m_tokens.last(); }
    // Empties the bar, and gives what was in it
    QString takeSymbols();

signals:
    // Unified: symbol message goes into AACTextBar
    void symbolMessageReady(const QString& text);
    void symbolsChanged();
    // It has gone from the screen while AACFocus was on one of its keys
    void focusNeedsPlace();

public slots:
    void appendSymbol(const QString& label);
    void clearMessage();
    void backspace();

private:
    void addToMessage();
    void showSymbols();
    void showOrHide();
    void hideWhenSafe();
    void putOnScreen(bool show);

    AACAccessibilityManager* m_aac = nullptr;
    QTimer m_hideTimer;
    bool m_inUse = true;
    QLabel*     m_label = nullptr;
    QStringList m_tokens;
    AACKeyButton* m_addKey = nullptr;
    QBoxLayout* m_keyRow = nullptr;
};
