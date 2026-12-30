#pragma once
#include "AACFramework.h"
#include "AACInputController.h"

class SipPuffManager;
#include <QElapsedTimer>
#include <QList>
#include <QMutex>
#include <QThread>

// A sip or puff is known to be one when it ends. Started comes first, and Ended after a hold.
enum class SipPuffEvent { None, Sip, Puff, SipHold, PuffHold, SipStarted, PuffStarted, Ended };

inline constexpr int SipPuffHoldMs = 1000; // a slow breath is not a hold

// Reads sip and puff devices that work as a joystick, on a thread of its own. Button 1 is a sip
// and button 2 is a puff, unless the person has taught or swapped them. Some have small switches which choose that they work this way.
class SipPuffThread : public QThread
{
    Q_OBJECT
public:
    explicit SipPuffThread(AACInputController* controller,
                           SipPuffManager* manager);

    // For the main thread. Games controllers do not count.
    static bool joystickConnected();

    // For the main thread too
    // How strong a sip and a puff must be, of 100, for a device that says so
    void setBreaths(const AACBreathSettings& breaths, double sipLimit, double puffLimit);

    // The joystick is moved in a way that no breath does
    static constexpr int NotPressure = 1000;

signals:
    void deviceFound(bool late, const QString& device); // late: it was not there when the thread started
    // Only while they are taught. The pressure is from -100 to 100, or NotPressure.
    void buttonsChanged(const QString& device, quint32 down, int pressure);
    void strengthFelt(bool puff, int strength); // only while it is measured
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
    struct Joystick {
        int number = 0;
        QString name; // see AACBreathSettings
        std::optional<quint32> said; // by buttonsChanged
        int saidPressure = 0;

        // How far it can move, and where it is when nobody breathes
        double middle = 0;
        double half = 0;
        bool   centred = false;
        double restX = 0;
        double restY = 0;
        double stillX = 0;
        double stillY = 0;
        QElapsedTimer still;
        int    breathing = 0; // -1 is a sip, and 1 is a puff
        bool   ignoreButtons = false;
    };
    static int pressureOf(Joystick& joystick, double x, double y);
    QList<Joystick> m_joysticks;
    QList<Joystick> findThem() const;
    QMutex m_lock; // for m_breaths, which the main thread changes
    AACBreathSettings m_breaths;
    double m_sipLimit = 100;
    double m_puffLimit = 100;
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
