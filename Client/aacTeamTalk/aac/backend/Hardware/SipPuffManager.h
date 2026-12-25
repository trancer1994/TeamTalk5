#pragma once
#include "SipPuffHidDevice.h"
#include "SipPuffSerial.h"
#include "SipPuffBle.h"
#include "SipPuffQtDevice.h"
#include "SipPuffThread.h"

#include "AACFramework.h"

class HidReader;

class SipPuffManager : public QObject
{
    Q_OBJECT
public:
    explicit SipPuffManager(AACInputController* controller, QObject* parent = nullptr);

    void activate(SipPuffTransport t);
    void deactivate();
    SipPuffTransport autoDetect();

private:
    AACInputController* m_controller;

    SipPuffHidDevice*    m_hid = nullptr;
    SipPuffSerial*       m_serial = nullptr;
    SipPuffBle*          m_ble = nullptr;
    SipPuffQtDevice*     m_qt = nullptr;
    SipPuffThread*       m_thread = nullptr;

    SipPuffTransport m_active = SipPuffTransport::None;

    // helpers
    void activateHid();
    void activateSerial();
    void activateBle();
    void activateQt();
    void activateThread();
    void applyDualSwitch(SipPuffEvent ev);
    HidReader*           m_hidReader = nullptr;

public:
void handleRawSip(int value);
void handleRawPuff(int value);
void handleRawSipHold(int value);
void handleRawPuffHold(int value);
};
