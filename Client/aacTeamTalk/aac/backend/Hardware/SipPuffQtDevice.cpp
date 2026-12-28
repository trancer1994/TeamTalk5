#include "SipPuffQtDevice.h"
#include "SipPuffManager.h"

#include <QGuiApplication>

#ifdef Q_OS_WIN
#include <windows.h>
#include <Xinput.h>
#pragma comment(lib, "Xinput9_1_0.lib")
#endif

// The first connected controller, or -1. Only Windows controllers can be read so far.
static int findController()
{
#ifdef Q_OS_WIN
    for (DWORD slot = 0; slot < XUSER_MAX_COUNT; ++slot) {
        XINPUT_STATE state = {};
        if (XInputGetState(slot, &state) == ERROR_SUCCESS)
            return int(slot);
    }
#endif
    return -1;
}

SipPuffQtDevice::SipPuffQtDevice(AACInputController* c,
                                 SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
    connect(this, &SipPuffQtDevice::sip,     this, &SipPuffQtDevice::onSip);
    connect(this, &SipPuffQtDevice::puff,    this, &SipPuffQtDevice::onPuff);
    connect(this, &SipPuffQtDevice::sipHold, this, &SipPuffQtDevice::onSipHold);
    connect(this, &SipPuffQtDevice::puffHold,this, &SipPuffQtDevice::onPuffHold);
    connect(&m_controllerTimer, &QTimer::timeout, this, &SipPuffQtDevice::readController);
}

void SipPuffQtDevice::onSip()      { m_manager->handleRawSip(100); }
void SipPuffQtDevice::onPuff()     { m_manager->handleRawPuff(100); }
void SipPuffQtDevice::onSipHold()  { m_manager->handleRawSipHold(100); }
void SipPuffQtDevice::onPuffHold() { m_manager->handleRawPuffHold(100); }

bool SipPuffQtDevice::controllerConnected()
{
    return findController() >= 0;
}

void SipPuffQtDevice::watchController()
{
    m_controllerSlot = -1;
    m_controllerTimer.start(0);
}

void SipPuffQtDevice::readController()
{
    bool down = false;
    const bool wasConnected = m_controllerSlot >= 0;
    if (!wasConnected)
        m_controllerSlot = findController();

#ifdef Q_OS_WIN
    XINPUT_STATE state = {};
    if (m_controllerSlot >= 0) {
        if (XInputGetState(DWORD(m_controllerSlot), &state) == ERROR_SUCCESS)
            down = state.Gamepad.wButtons & XINPUT_GAMEPAD_A;
        else
            m_controllerSlot = -1; // unplugged
    }
#endif

    const bool isConnected = m_controllerSlot >= 0;
    if (isConnected != wasConnected) {
        if (isConnected)
            emit controllerFound();
        else
            emit controllerLost();
    }

    // Looking for a controller is slow, so do that less often than reading one
    m_controllerTimer.start(m_controllerSlot >= 0 ? 15 : 2000);

    // Windows gives every program the buttons, also while somebody plays a game. They are only
    // meant for this one when it is in front, like the keys of a keyboard.
    const bool inFront = QGuiApplication::applicationState() == Qt::ApplicationActive;

    // A button already held when the controller connects, or when they come back here, is not a
    // new press
    const bool pressed = down && !m_buttonDown && wasConnected && inFront;
    m_buttonDown = down;
    if (pressed)
        emit sip();
}
