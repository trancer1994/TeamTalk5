#pragma once
#include "AACInputController.h"
#include "SipPuffThread.h"

class SipPuffManager;
#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class SipPuffQtDevice : public QObject
{
    Q_OBJECT
public:
    explicit SipPuffQtDevice(AACInputController* controller,
                             SipPuffManager* manager);
    ~SipPuffQtDevice() override { s_slotInUse = -1; }

    // The one whose buttons are being used, so that it is the one that vibrates, or -1
    static int slotInUse() { return s_slotInUse; }

    // A game controller, or an adaptive controller with a switch plugged in.
    // Its A button is a sip and its B button is a puff, while this app is in front, unless the
    // person has taught or swapped them. The rest do nothing, so that pressing one by accident does no harm.
    static bool controllerConnected();
    void watchController();

signals:
    void sip();
    void puff();
    void sipHold();
    void puffHold();
    void controllerFound(); // the first time, and when it is back
    void controllerLost();  // unplugged, out of power, or switched off

private slots:
    void onSip();
    void onPuff();
    void onSipHold();
    void onPuffHold();

private:
    void readController();
    void readButtons(bool a, bool b); // the one for a sip, and the one for a puff
    void readLong(bool sip, bool puff);
    bool   m_longSipDown = false;
    bool   m_longPuffDown = false;
    std::optional<quint32> m_said; // to somebody who teaches the buttons
    QTimer m_controllerTimer;
    int    m_controllerSlot = -1;
    static inline int s_slotInUse = -1;
    bool   m_aDown = false;
    bool   m_bDown = false;
    SipPuffEvent  m_press = SipPuffEvent::None; // only while it can still become a hold
    QElapsedTimer m_pressTime; // since the last press that counted

    AACInputController* controller;
    SipPuffManager*     m_manager;
};
