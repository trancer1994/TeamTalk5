#pragma once

#include <QSlider>

class AACAccessibilityManager;

class AACSlider : public QSlider {
    Q_OBJECT
public:
    explicit AACSlider(Qt::Orientation ori,
                       AACAccessibilityManager* aac,
                       QWidget* parent = nullptr);

signals:
    void hovered(AACSlider* self);
    void focused();

protected:
    void enterEvent(QEnterEvent* event) override;
    void focusInEvent(QFocusEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    AACAccessibilityManager* m_aac = nullptr;
    bool m_highlighted = false;

public:
    void setHighlighted(bool on) { m_highlighted = on; update(); }
    bool isHighlighted() const { return m_highlighted; }
};
