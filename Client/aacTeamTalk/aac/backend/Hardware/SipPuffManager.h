#pragma once
#include "SipPuffHidDevice.h"
#include "SipPuffSerial.h"
#include "SipPuffBle.h"
#include "SipPuffQtDevice.h"
#include "SipPuffThread.h"

enum class SipPuffTransport {
    None,
    Hid,
    Serial,
    Ble,
    QtDevice,
    Thread
};

class SipPuffManager : public QObject
{
    Q_OBJECT
public:
    explicit SipPuffManager(AACInputController* controller, QObject* parent = nullptr);

    void activate(SipPuffTransport t);
    void deactivate();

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
SipPuffTransport autoDetect();

void handleRawSip(int value);
void handleRawPuff(int value);
void handleRawSipHold(int value);
void handleRawPuffHold(int value);
};

class HidReader; // forward

private:
    AACInputController* m_controller;

    SipPuffHidDevice*    m_hid = nullptr;
    SipPuffSerial*       m_serial = nullptr;
    SipPuffBle*          m_ble = nullptr;
    SipPuffQtDevice*     m_qt = nullptr;
    SipPuffThread*       m_thread = nullptr;
    HidReader*           m_hidReader = nullptr;