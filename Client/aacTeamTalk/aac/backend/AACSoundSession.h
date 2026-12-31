#pragma once

#include <QObject>

// What the system tells about sharing its sound with other apps and with phone calls.
//
// Only iPads and iPhones need it so far. Theirs is in soundsession_ios.mm. AACBackgroundSound
// decides what to do about it.
class AACSoundSession : public QObject {
    Q_OBJECT
public:
    using QObject::QObject;

    // Before the microphone and speakers are opened. False while a phone call or Siri has the
    // sound, and then canContinue comes later.
    virtual bool start() = 0;
    // After they are closed. Music that had stopped for the app can go on.
    virtual void stop() = 0;

    // The system pauses an app in the background that plays nothing. This asks it to wait a
    // little, about half a minute, until timeUp.
    virtual void askForTime() = 0;
    virtual void giveTimeBack() = 0;

    // An iPhone plays through its quiet earpiece unless it is asked for the loudspeaker. This is
    // only about those two: headphones are used whenever there are some.
    virtual void useEarpiece(bool on) = 0;

signals:
    void wentToBackground(); // another app is in front, or the display is locked
    void cameBack();
    void interrupted();      // by a phone call, Siri or an alarm
    void canContinue();      // start has worked again after that
    void deviceLost();       // such as headphones that were unplugged
    void timeUp();
};

#if defined(Q_OS_IOS)
AACSoundSession* makeAppleSoundSession(QObject* parent);
bool deviceHasEarpiece(); // iPhones do, iPads do not
#else
inline bool deviceHasEarpiece() { return false; }
#endif
