#pragma once

#include <QComboBox>

class AACAccessibilityManager;

class AACComboBox : public QComboBox {
    Q_OBJECT
public:
    explicit AACComboBox(AACAccessibilityManager* aac,
                         QWidget* parent = nullptr);

signals:
    void focused(); // AAC focus, sent by AACFocusManager
    void hovered(AACComboBox* self);

protected:
    void enterEvent(QEnterEvent* event) override;

private:
    AACAccessibilityManager* m_aac = nullptr;
};
