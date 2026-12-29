#pragma once

#include <QSlider>

class AACAccessibilityManager;
class QStyleOptionSlider;

class AACSlider : public QSlider {
    Q_OBJECT
public:
    explicit AACSlider(Qt::Orientation ori,
                       AACAccessibilityManager* aac,
                       QWidget* parent = nullptr);

signals:
    void hovered(AACSlider* self);
    void focused(); // AAC focus, sent by AACFocusManager

protected:
    void enterEvent(QEnterEvent* event) override;
    void paintEvent(QPaintEvent* event) override;
    void initStyleOption(QStyleOptionSlider* option) const override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

private:
    AACAccessibilityManager* m_aac = nullptr;
    bool drawsItself() const { return m_largeTarget && orientation() == Qt::Horizontal; }
    void slideTo(int x);
    void keepValue();
    void sayValue();
    bool m_highlighted = false;
    bool m_largeTarget = false;

public:
    Q_INVOKABLE void choose(); // opens AACChangeValueScreen
    Q_INVOKABLE void setHighlighted(bool on) { m_highlighted = on; update(); }
    bool isHighlighted() const { return m_highlighted; }

    // Large targets: a big handle, and pressing anywhere along it moves it there
    void setLargeTarget(bool on) { m_largeTarget = on; update(); }
};
