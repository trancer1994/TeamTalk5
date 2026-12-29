#pragma once

#include "AACKeyButton.h"
#include <QIcon>
#include <QString>

class AACAccessibilityManager;

// A key that shows a word, with a picture above it if it has one
class AACSymbolButton : public AACKeyButton {
    Q_OBJECT
public:
    AACSymbolButton(const QString& label,
                    const QString& iconPath,
                    AACAccessibilityManager* aac,
                    QWidget* parent = nullptr);

public:
Q_INVOKABLE void setHighlighted(bool on) override;
void startDwell();
void cancelDwell();
void completeDwell();
    void updateDwellProgress(float p);

signals:
    void symbolActivated(const QString& label);

protected:
    void onActivated() override;
    void paintEvent(QPaintEvent* e) override;
    void paintWords(QPainter& p, const QStyleOptionButton& look) override;

private:
    float m_dwellProgress = 0.0f;
    AACAccessibilityManager* m_aac = nullptr;
    QString m_label;
    QString m_iconPath;
    QIcon m_icon;
};
