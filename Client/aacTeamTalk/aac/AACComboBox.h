#pragma once

#include <QComboBox>

class AACAccessibilityManager;
class QStyledItemDelegate;

class AACComboBox : public QComboBox {
    Q_OBJECT
public:
    explicit AACComboBox(AACAccessibilityManager* aac,
                         QWidget* parent = nullptr);

    // Puts long choices on more lines when the display is too narrow for them
    void setWordWrap(bool on);
    bool hasHeightForWidth() const override { return m_wordWrap; }
    int heightForWidth(int width) const override;
    QSize minimumSizeHint() const override;

    // Large targets: every choice in the open list is big too
    void setLargeTarget(bool on) { m_largeTarget = on; }
    void showPopup() override;

    Q_INVOKABLE void choose(); // opens AACChangeValueScreen

signals:
    void focused(); // AAC focus, sent by AACFocusManager
    void hovered(AACComboBox* self);

protected:
    bool event(QEvent* e) override;
    void enterEvent(QEnterEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

private:
    AACAccessibilityManager* m_aac = nullptr;
    int roomForWords(int width) const;
    int linesFor(int width) const;
    void sayValue(const QString& value);
    bool m_wordWrap = false;
    bool m_largeTarget = false;
    QStyledItemDelegate* m_bigChoices = nullptr;
};
