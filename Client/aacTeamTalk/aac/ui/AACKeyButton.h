#pragma once

#include <QWidget>
#include <QFontMetrics>
#include <QColor>
#include <QString>
#include <QTimer>
#include <QStringList>

class AACAccessibilityManager;
class QStyleOptionButton;
enum class AACEvent;

// Every button in the app. It sits on a plain widget and owns its press, so AACFocus,
// switches, dwell, sip and puff, screen readers, the mouse and touch all press it the same way.
class AACKeyButton : public QWidget {
    Q_OBJECT
public:
    AACKeyButton(const QString& text,
                 AACAccessibilityManager* aac,
                 QWidget* parent = nullptr);

    QString text() const { return m_text; }
    void setText(const QString& text);

    bool isDown() const { return m_down; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

    // Puts the words on more lines when the display is too narrow for them
    void setWordWrap(bool on);
    // For words that somebody else wrote. Web addresses and other long words go onto more
    // lines too, and line breaks stay where they are.
    void setBreaksLongWords(bool on) { m_breakLongWords = on; }
    bool hasHeightForWidth() const override { return m_wordWrap; }
    int heightForWidth(int width) const override;
    // The AACFocus highlight in the normal look, the same on every control. The amber has a
    // dark edge, because amber alone is hard to see on a light display.
    static void drawHighlight(QPainter& p, const QRect& control, int amber = 3);
    static QString wrapWords(const QString& text, const QFontMetrics& font, int width);

    Q_INVOKABLE virtual void setHighlighted(bool on);
    bool isHighlighted() const { return m_highlighted; }

    void setVariants(const QStringList& v) { m_variants = v; }

    // The earcon for pressing this key, when it isn't the usual click
    void setPressEarcon(AACEvent earcon) { m_pressEarcon = earcon; }

void setSemanticPulse(bool on) { m_semanticPulse = on; update(); }
    // The look comes from aac-highcontrast.qss, which the main window loads
    void setHighContrast(bool on);

    void setDeepWell(bool enabled);
    bool isDeepWell() const { return m_deepWell; }

    void setDwellProgress(float p);
    // For a key that needs less or more dwell than the setting, such as a short prediction
    void setDwellOverrideMs(int ms) { m_dwellOverrideMs = ms; }
    int dwellOverrideMs() const { return m_dwellOverrideMs; } // 0 for the setting

    // The one way to press this button. AACFocus, switches, dwell and screen readers call it,
    // and the mouse and touch end up in the same place.
    Q_INVOKABLE void choose();

    // For someone holding a key or switch down. If the hold is long enough it is a long press,
    // otherwise letting go is a normal press.
    Q_INVOKABLE bool usesLongPress() const { return hasLongPress(); }
    Q_INVOKABLE void startHold();
    Q_INVOKABLE void endHold();
    Q_INVOKABLE void cancelHold();

void setSemanticHighlighted(bool on, const QColor& color) {
    m_semanticHighlighted = on;
    m_semanticColor = color;
    update();
}
    bool isSemanticHighlighted() const { return m_semanticHighlighted; }

signals:
    void keyActivated(const QString& text); // it was pressed
    void released();                        // it is no longer held down
    void variantChosen(const QString& text);
    void hovered(AACKeyButton* self);
    void focused(); // AAC focus, sent by AACFocusManager
    void longPressed();     // only buttons with this connected have a long press
    void doubleActivated(); // only buttons with this connected wait for a second press
    void deepWellActivated(const QString& text);

protected:
    void enterEvent(QEnterEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* e) override;
    void mouseMoveEvent(QMouseEvent* e) override;
    void mouseReleaseEvent(QMouseEvent* e) override;
    void changeEvent(QEvent* e) override;
    bool event(QEvent* e) override;
    void hideEvent(QHideEvent* e) override;

    virtual void onActivated() {}         // the button was pressed
    virtual void onDeepWellTriggered() {} // a deep well button was held
    virtual bool hasLongPress() const;
    virtual void paintWords(QPainter& p, const QStyleOptionButton& look);
    // The words on the button, and the longest they can get, so it never changes size
    virtual QString shownWords() const { return m_text; }
    virtual QString longestWords() const { return shownWords(); }

private:
    AACAccessibilityManager* m_aac = nullptr;
    bool m_highlighted = false;
bool m_semanticHighlighted = false;
bool m_semanticPulse = false;

    QColor m_semanticColor = QColor(0, 120, 215);  // ⭐ store role colour

    // Long‑press support
    QStringList m_variants;
    QTimer *m_longPressTimer = nullptr;
    bool m_isLongPressActive = false;
    bool m_held = false;
    bool m_byPointer = false; // held by the mouse or a finger
    bool m_down = false;      // drawn pressed in
    QString m_text;
    QTimer* m_doubleTimer = nullptr;

    void fillLook(QStyleOptionButton* look) const;
    QSize sizeFor(const QString& text) const;
    int roomForWords(int width) const;
    QString wrapped(const QString& text, int room) const;
    bool m_wordWrap = false;
    bool m_breakLongWords = false;
    void setDown(bool down);
    void beginPress();
    bool finishPress(); // true if it was a long press
    void handleChosen();
    void activate();
    bool tooSoon() const;

    AACEvent m_pressEarcon;
    bool m_deepWell = false;

    float m_dwellProgress = 0.0f;
    int m_dwellOverrideMs = 0;
};
