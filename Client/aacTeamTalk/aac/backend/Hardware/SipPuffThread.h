#pragma once
#include "AACInputController.h"

class SipPuffManager;
#include <QElapsedTimer>
#include <QList>
#include <QThread>

// A sip or puff is known to be one when it ends. Started comes first, and Ended after a hold.
enum class SipPuffEvent { None, Sip, Puff, SipHold, PuffHold, SipStarted, PuffStarted, Ended };

inline constexpr int SipPuffHoldMs = 1000; // a slow breath is not a hold

// Reads sip and puff devices that work as a joystick, on a thread of its own. Button 1 is a sip
// and button 2 is a puff. Some have small switches which choose that they work this way.
class SipPuffThread : public QThread
{
    Q_OBJECT
public:
    explicit SipPuffThread(AACInputController* controller,
                           SipPuffManager* manager);

    // For the main thread. Games controllers do not count.
    static bool joystickConnected();

signals:
    void deviceFound(bool late); // late: it was not there when the thread started
    void deviceLost();

protected:
    void run() override;

private:
    // Waits for the next one. None when the thread has to stop.
    SipPuffEvent readSipPuffEvent();
    void act(SipPuffEvent event); // on the main thread
    bool m_movedAtStart = false;  // only for the main thread

    // Only for this thread
    SipPuffEvent readBreath();
    void lookForJoysticks();
    QList<int>    m_joysticks;
    int           m_deviceCount = -1; // of every kind, to notice when one is connected
    bool          m_looked = false;
    QElapsedTimer m_lastLook;
    SipPuffEvent  m_breath = SipPuffEvent::None; // the one going on now
    QElapsedTimer m_breathTime;
    bool          m_saidStarted = false;
    bool          m_ignoreBreath = false; // until they stop

    AACInputController* controller;
    SipPuffManager*     m_manager;
};
