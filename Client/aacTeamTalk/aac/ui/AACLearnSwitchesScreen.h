#pragma once

#include "AACScreenBase.h"

#include <QElapsedTimer>
#include <QTimer>

class AACKeyButton;
class QLabel;

// A switch box types keys or clicks a mouse button, so the app has to be told which ones are
// switches. A click only counts when nobody has just moved the pointer. The person presses
// the switch that moves, and then the one that chooses. Until then a key does nothing else here,
// apart from Escape. When holding one switch will choose, they try a short press and a hold here,
// because some switch boxes only send a quick press. It ends by itself when no switch is pressed, so nobody is left here.
class AACLearnSwitchesScreen : public AACScreenBase
{
    Q_OBJECT
public:
    static constexpr int Seconds = 30; // for each switch

    enum class Kind {
        MovesByItself, // only the switch that chooses is asked for
        TwoSwitches,
        HoldToChoose,  // one switch, a short press moves and holding it chooses
        OneOrTwo       // they show which: by holding the same switch, or by pressing another
    };
    AACLearnSwitchesScreen(Kind kind, AACAccessibilityManager* aac, QWidget* parent = nullptr);

    bool goBack() override { return close(); }
    QString contextualHelp() const override;
    QString screenLevelHelp() const override { return contextualHelp(); }

signals:
    // Each comes after it has closed. The key that moves is 0 with one switch. With two, either
    // can be AACInputController::FirstHeld or SecondHeld: a controller button, a sip or a puff.
    void learned(int moveKey, int chooseKey);
    // The one switch is one of those, which have no key to learn. True if they held it to choose.
    void alreadyWorks(bool held);
    void nothingLearned(const QString& reason, const QString& more = {}); // the title bar only has room for the reason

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
    bool canHold() const { return m_kind == Kind::HoldToChoose || m_kind == Kind::OneOrTwo; }

    void takeBreath(int key);
    void needsBoth();
    void letGo(int key);
    void heldLongEnough();

    const Kind m_kind;
    int m_oneSwitch = 0;  // the one to hold, once it has been pressed
    bool m_down = false;
    int m_tooShort = 0;   // or the same sip or puff again
    bool m_breath = false; // the first one was a sip or a puff
    QTimer m_hold;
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
