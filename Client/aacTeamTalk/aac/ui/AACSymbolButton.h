#pragma once

#include <QPushButton>
#include <QString>

class AACAccessibilityManager;

class AACSymbolButton : public QPushButton {
    Q_OBJECT
public:
    AACSymbolButton(const QString& label,
                    const QString& iconPath,
                    AACAccessibilityManager* aac,
                    QWidget* parent = nullptr);

public:
Q_INVOKABLE void setHighlighted(bool on);
void startDwell();
void cancelDwell();
void completeDwell();
    void updateDwellProgress(float p);

signals:
    void symbolActivated(const QString& label);

private slots:
    void handleClick();

private:
    float m_dwellProgress = 0.0f;
    AACAccessibilityManager* m_aac = nullptr;
    QString m_label;
    QString m_iconPath;
};
