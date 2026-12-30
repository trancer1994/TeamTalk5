#pragma once

#include <QObject>
#include <QPoint>
#include <QTimer>
#include <functional>

class AACAccessibilityManager;

// During the first setup, the app does not know yet how somebody uses it. When nothing happens for
// a while, it moves through the choices by itself, so that one switch, sip or puff is enough. Any
// other way of using it stops that. It rests after three times round, and tries again later.
class AACSetupHelp : public QObject
{
    Q_OBJECT
public:
    explicit AACSetupHelp(AACAccessibilityManager* aac, QObject* parent = nullptr);

    std::function<bool()> inSetup; // is a setup screen of the first setup in front?

    bool isMoving() const { return m_state == State::Moving; }
    // Stops, and waits for nothing to happen again
    void waitAgain();
    // Two switches have just worked, and one of them moves. A controller button, a sip or a puff
    // has no key, so the modes alone don't show that.
    void setTwoSwitchesWork(bool work) { m_twoSwitchesWork = work; check(); }
    // After another screen has opened
    void check();

signals:
    void started();

protected:
    bool eventFilter(QObject* object, QEvent* event) override;

private:
    enum class State { Waiting, Telling, Moving };
    static constexpr int WaitMs = 15000;
    static constexpr int LongWaitMs = 60000; // after a rest, or for somebody who can move by themself
    static constexpr int TellMs = 5000;      // time to hear what is about to happen
    static constexpr int Rounds = 3;

    void goOn();
    void onPress();
    void onOtherUse();
    void onRound();
    void lookForPointer();

    AACAccessibilityManager* m_aac;
    QTimer m_timer;
    QTimer m_look;
    QPoint m_pointer;
    State m_state = State::Waiting;
    bool m_twoSwitchesWork = false;
    int m_waitMs = WaitMs;
    int m_rounds = 0;
};
