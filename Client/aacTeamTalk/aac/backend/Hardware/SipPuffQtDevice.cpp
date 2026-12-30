#include "SipPuffQtDevice.h"
#include "SipPuffManager.h"

#include <QGuiApplication>
#include <QPointer>

#ifdef Q_OS_WIN
#include <windows.h>
#include <Xinput.h>
#endif

static constexpr int kTogetherMs = 80;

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
    bool a = false;
    bool b = false;
    bool longSip = false;
    bool longPuff = false;
    quint32 down = 0;
    const bool wasConnected = m_controllerSlot >= 0;
    if (!wasConnected)
        m_controllerSlot = findController();

#ifdef Q_OS_WIN
    XINPUT_STATE state = {};
    if (m_controllerSlot >= 0) {
        if (XInputGetState(DWORD(m_controllerSlot), &state) == ERROR_SUCCESS) {
            down = state.Gamepad.wButtons;
            const AACBreathButtons mean = controller->modes().breaths.of(AACBreathSettings::controller());
            a = down & mean.sip;
            b = down & mean.puff;
            longSip = down & mean.longSip;
            longPuff = down & mean.longPuff;
        } else {
            m_controllerSlot = -1; // unplugged
        }
    }
#endif

    s_slotInUse = m_controllerSlot;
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

    const bool teaching = m_manager->isTeaching() && isConnected;
    if (!teaching)
        m_said.reset();
    else if (m_said != down) {
        m_said = down;
        m_manager->buttonsAre(AACBreathSettings::controller(), down);
    }

    // A button already held when the controller connects, or when they come back here, is not a
    // new press
    if (!wasConnected || !inFront || teaching) {
        m_longSipDown = longSip;
        m_longPuffDown = longPuff;
        m_press = SipPuffEvent::None;
        m_aDown = a;
        m_bDown = b;
        return;
    }
    const QPointer<SipPuffQtDevice> here(this); // what a sip or puff does can close this device
    readButtons(a, b);
    if (here)
        readLong(longSip, longPuff);
}

void SipPuffQtDevice::readLong(bool sip, bool puff)
{
    const bool newSip = sip && !m_longSipDown;
    const bool newPuff = puff && !m_longPuffDown;
    m_longSipDown = sip;
    m_longPuffDown = puff;
    if (newSip || newPuff)
        m_manager->longButton(!newSip);
}

void SipPuffQtDevice::readButtons(bool a, bool b)
{
    bool newA = a && !m_aDown;
    bool newB = b && !m_bDown;
    // Both at the same moment is one press by accident. A little later it is a quick one, which
    // counts even if the other button is not let go yet.
    if (a && b && !(newA && newB) && m_pressTime.isValid() && !m_pressTime.hasExpired(kTogetherMs))
        newA = newB = false;
    if (newA)
        newB = false;
    if (m_aDown && !a)
        controller->letGoOfSwitch(false);
    if (m_bDown && !b)
        controller->letGoOfSwitch(true);
    m_aDown = a;
    m_bDown = b;

    // What a sip or puff does can close this device
    const QPointer<SipPuffQtDevice> here(this);

    if (m_press != SipPuffEvent::None) {
        const bool isSip = m_press == SipPuffEvent::Sip;
        if (!(isSip ? a : b) || newA || newB) { // let go, or on to the other button, so it was short
            m_press = SipPuffEvent::None;
            if (isSip)
                emit sip();
            else
                emit puff();
            if (!here)
                return;
        } else if (m_pressTime.hasExpired(SipPuffHoldMs)) {
            m_press = SipPuffEvent::None;
            if (isSip)
                emit sipHold();
            else
                emit puffHold();
            return;
        }
    }

    if (!newA && !newB)
        return;
    m_pressTime.start();
    if (controller->holdsToChoose() && !m_manager->isMeasuring()) {
        controller->pressSwitch(newB); // how long it is held decides, and nothing else does
        return;
    }
    // It acts at once, unless holding this button does something else
    if (controller->modes().sipPuffHoldBehaviour == (newA ? 1 : 2))
        m_press = newA ? SipPuffEvent::Sip : SipPuffEvent::Puff;
    else {
        if (newA)
            emit sip();
        else
            emit puff();
        if (here)
            controller->holdSwitch(newB);
    }
}
