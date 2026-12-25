#pragma once

#include <QPushButton>
#include <QString>
#include <QTimer>
#include <QStringList>

class AACAccessibilityManager;

class AACKeyButton : public QPushButton {
    Q_OBJECT
public:
    AACKeyButton(const QString& text,
                 AACAccessibilityManager* aac,
                 QWidget* parent = nullptr);

    Q_INVOKABLE void setHighlighted(bool on);
    bool isHighlighted() const { return m_highlighted; }

    void setVariants(const QStringList& v) { m_variants = v; }

void setSemanticPulse(bool on) { m_semanticPulse = on; update(); }
    void setDeepWell(bool enabled);
    bool isDeepWell() const { return m_deepWell; }

    void setDwellProgress(float p);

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
    void keyActivated(const QString& text);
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
    void mouseReleaseEvent(QMouseEvent* e) override;
    void hideEvent(QHideEvent* e) override;

    virtual void onActivated() {}         // the button was pressed
    virtual void onDeepWellTriggered() {} // a deep well button was held
    virtual bool hasLongPress() const;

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
    QTimer* m_doubleTimer = nullptr;

    void beginPress();
    bool finishPress(); // true if it was a long press
    void handleChosen();
    void activate();
    bool tooSoon() const;

    bool m_deepWell = false;

    float m_dwellProgress = 0.0f;
};
