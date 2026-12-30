#pragma once

#include "AACScreenBase.h"

#include <QElapsedTimer>
#include <QTimer>

class AACKeyButton;
class QLabel;

// A switch box types keys or clicks a mouse button, so the app has to be told which ones are
// switches. A click only counts when nobody has just moved the pointer. The person presses
// the switch that moves, and then the one that chooses. Until then a key does nothing else here,
// apart from Escape. It ends by itself when no switch is pressed, so nobody is left here.
class AACLearnSwitchesScreen : public AACScreenBase
{
    Q_OBJECT
public:
    static constexpr int Seconds = 30; // for each switch

    // With one switch, the app moves by itself and only the switch that chooses is asked for
    AACLearnSwitchesScreen(bool oneSwitch, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { return close(); }
    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }

signals:
    // Each comes after it has closed. The key that moves is 0 with one switch.
    void learned(int moveKey, int chooseKey);
    void alreadyWorks(); // a sip, a puff or a controller, which has no key to learn
    void nothingLearned(const QString& reason);

protected:
    void showEvent(QShowEvent* event) override;
    void hideEvent(QHideEvent* event) override;

private:
    bool take(QKeyEvent* event);
    void takeClick(int clickSwitch);
    void takeSwitch(int key);
    void tick();
    void showStep();
    void say(const QString& text);
    QString question() const;

    const bool m_oneSwitch;
    bool m_running = false;
    int m_moveKey = 0;
    bool m_heldKey = false; // Shift and keys like it, which cannot be learned

    QTimer m_second;
    int m_left = Seconds;
    QElapsedTimer m_sinceAsked;

    QLabel* m_ask = nullptr;
    QLabel* m_count = nullptr;
    QLabel* m_time = nullptr;
};
