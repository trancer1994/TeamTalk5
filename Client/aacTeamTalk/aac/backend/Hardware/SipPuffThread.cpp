#include "SipPuffThread.h"
#include "SipPuffManager.h"
#include "SipPuffQtDevice.h"

#include <QGuiApplication>
#include <QRegularExpression>
#include <QSet>

#include <utility>
#include <vector>

#ifdef Q_OS_WIN
#include <windows.h>
#include <mmsystem.h>
#pragma comment(lib, "winmm.lib")
#pragma comment(lib, "user32.lib")
#endif

static constexpr int kReadEveryMs = 15;
static constexpr int kLookEveryMs = 2000; // looking is slower than reading

// False if the joystick is not there. Only Windows joysticks can be read so far.
static bool readButtons(int joystick, quint32& buttons)
{
#ifdef Q_OS_WIN
    JOYINFOEX info = {};
    info.dwSize = sizeof(info);
    info.dwFlags = JOY_RETURNBUTTONS;
    if (joyGetPosEx(UINT(joystick), &info) != JOYERR_NOERROR)
        return false;
    buttons = info.dwButtons;
    return true;
#else
    Q_UNUSED(joystick);
    Q_UNUSED(buttons);
    return false;
#endif
}

#ifdef Q_OS_WIN
// True if something has been connected or unplugged since the last time
static bool devicesChanged(int& lastCount)
{
    UINT count = 0;
    GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST));
    const int before = std::exchange(lastCount, int(count));
    if (before >= 0 && before != lastCount)
        joyConfigChanged(0); // or Windows does not notice a joystick that has just been connected
    return before != lastCount;
}

// The maker and product numbers of the games controllers. Windows also shows those as joysticks,
// and only the names of the devices tell them apart: theirs have IG_ in them.
static QSet<quint32> gamesControllers()
{
    UINT count = 0;
    GetRawInputDeviceList(nullptr, &count, sizeof(RAWINPUTDEVICELIST));
    std::vector<RAWINPUTDEVICELIST> devices(count);
    const UINT got = count ? GetRawInputDeviceList(devices.data(), &count, sizeof(RAWINPUTDEVICELIST)) : 0;

    static const QRegularExpression numbers(
        QStringLiteral("VID[_&]([0-9A-F]{4,8})[_&]PID[_&]([0-9A-F]{4})"), QRegularExpression::CaseInsensitiveOption);
    QSet<quint32> found;
    for (UINT i = 0; got != UINT(-1) && i < got; ++i) {
        wchar_t name[512] = {};
        UINT size = 511;
        if (devices[i].dwType != RIM_TYPEHID
            || int(GetRawInputDeviceInfoW(devices[i].hDevice, RIDI_DEVICENAME, name, &size)) <= 0)
            continue;
        const QString path = QString::fromWCharArray(name);
        if (!path.contains(QLatin1String("IG_"), Qt::CaseInsensitive))
            continue;
        const QRegularExpressionMatch match = numbers.match(path);
        if (match.hasMatch())
            found << (match.captured(1).right(4).toUInt(nullptr, 16) << 16 | match.captured(2).toUInt(nullptr, 16));
    }
    return found;
}
#endif

// Those that can be read now. Games controllers are read by SipPuffQtDevice.
static QList<int> findJoysticks()
{
    QList<int> found;
#ifdef Q_OS_WIN
    const bool withControllers = SipPuffQtDevice::controllerConnected();
    const QSet<quint32> controllers = withControllers ? gamesControllers() : QSet<quint32>();
    const int most = int(joyGetNumDevs()); // that there can be, not that there are
    quint32 buttons = 0;
    for (int i = 0; i < most; ++i) {
        if (!readButtons(i, buttons))
            continue;
        if (withControllers) {
            // One that cannot be told apart could be the controller, which must not be read twice
            JOYCAPSW about = {};
            if (controllers.isEmpty() || joyGetDevCapsW(UINT_PTR(i), &about, sizeof(about)) != JOYERR_NOERROR
                || controllers.contains(quint32(about.wMid) << 16 | about.wPid))
                continue;
        }
        found << i;
    }
#endif
    return found;
}

bool SipPuffThread::joystickConnected()
{
#ifdef Q_OS_WIN
    static int lastCount = -1;
    devicesChanged(lastCount);
#endif
    return !findJoysticks().isEmpty();
}

SipPuffThread::SipPuffThread(AACInputController* c,
                             SipPuffManager* manager)
    : controller(c)
    , m_manager(manager)
{
}

void SipPuffThread::run()
{
    while (!isInterruptionRequested()) {
        const SipPuffEvent event = readSipPuffEvent();
        // AACFocus is on the main thread. If this has been deleted by then, nothing happens.
        if (event != SipPuffEvent::None)
            QMetaObject::invokeMethod(this, [this, event] { act(event); }, Qt::QueuedConnection);
    }
}

void SipPuffThread::act(SipPuffEvent event)
{
    const bool started = event == SipPuffEvent::SipStarted || event == SipPuffEvent::PuffStarted;
    if (started)
        m_movedAtStart = false;

    // Every program gets the buttons, also while somebody plays a game. They are only meant for
    // this one when it is in front, like the keys of a keyboard.
    if (QGuiApplication::applicationState() != Qt::ApplicationActive)
        return;

    // The switch that moves in step scanning acts at once, and goes on until it is let go
    if (started) {
        const bool puff = event == SipPuffEvent::PuffStarted;
        if (controller->holdsToChoose() && !m_manager->isMeasuring()) {
            m_movedAtStart = true; // how long it is held decides, and nothing else does
            controller->pressSwitch(puff);
            return;
        }
        if (controller->repeatsWhileHeld(puff)) {
            m_movedAtStart = true;
            if (puff)
                m_manager->handleRawPuff(100);
            else
                m_manager->handleRawSip(100);
            controller->holdSwitch(puff);
        }
        return;
    }
    const bool ended = event != SipPuffEvent::SipHold && event != SipPuffEvent::PuffHold;
    if (ended) {
        controller->letGoOfSwitch(false);
        controller->letGoOfSwitch(true);
    }
    if (m_movedAtStart) {
        m_movedAtStart = !ended;
        return;
    }

    // Somebody whose breaths are always long must not lose them. A hold that has not been given
    // anything to do is an ordinary sip or puff.
    const int holdDoes = controller->modes().sipPuffHoldBehaviour;
    if (event == SipPuffEvent::SipHold && holdDoes != 1)
        event = SipPuffEvent::Sip;
    if (event == SipPuffEvent::PuffHold && holdDoes != 2)
        event = SipPuffEvent::Puff;

    // A button does not say how strong it was, so each one is at full strength
    switch (event) {
        case SipPuffEvent::Sip:
            m_manager->handleRawSip(100);
            break;

        case SipPuffEvent::Puff:
            m_manager->handleRawPuff(100);
            break;

        case SipPuffEvent::SipHold:
            m_manager->handleRawSipHold(100);
            break;

        case SipPuffEvent::PuffHold:
            m_manager->handleRawPuffHold(100);
            break;

        default:
            break;
    }
}

SipPuffEvent SipPuffThread::readSipPuffEvent()
{
    while (!isInterruptionRequested()) {
        if (!m_lastLook.isValid() || m_lastLook.hasExpired(kLookEveryMs))
            lookForJoysticks();

        const SipPuffEvent event = readBreath();
        if (event != SipPuffEvent::None)
            return event;

        // Never rests for long, so that it can be stopped
        msleep(m_joysticks.isEmpty() ? 100 : kReadEveryMs);
    }
    return SipPuffEvent::None;
}

void SipPuffThread::lookForJoysticks()
{
    m_lastLook.start();
#ifdef Q_OS_WIN
    const bool changed = devicesChanged(m_deviceCount);
    if (changed || m_joysticks.isEmpty()) {
        const bool hadOne = !m_joysticks.isEmpty();
        m_joysticks = findJoysticks();
        if (!hadOne && !m_joysticks.isEmpty()) {
            // A button that is already held when it connects is not a new breath
            m_breath = SipPuffEvent::None;
            m_ignoreBreath = true;
            emit deviceFound(m_looked);
        } else if (hadOne && m_joysticks.isEmpty()) {
            emit deviceLost();
        }
    }
#endif
    m_looked = true;
}

SipPuffEvent SipPuffThread::readBreath()
{
    if (m_joysticks.isEmpty())
        return SipPuffEvent::None;

    quint32 buttons = 0;
    for (qsizetype i = m_joysticks.size() - 1; i >= 0; --i) {
        quint32 pressed = 0;
        if (readButtons(m_joysticks.at(i), pressed))
            buttons |= pressed;
        else
            m_joysticks.removeAt(i);
    }
    if (m_joysticks.isEmpty()) {
        m_breath = SipPuffEvent::None; // it was not finished
        emit deviceLost();
        return SipPuffEvent::None;
    }

    const SipPuffEvent now = buttons & 1 ? SipPuffEvent::Sip
                           : buttons & 2 ? SipPuffEvent::Puff : SipPuffEvent::None;
    if (m_ignoreBreath) {
        m_ignoreBreath = now != SipPuffEvent::None;
        return m_ignoreBreath ? SipPuffEvent::None : SipPuffEvent::Ended;
    }

    // It is only known to be short when it ends. So one breath is never both a sip and a hold.
    const SipPuffEvent before = m_breath;
    if (now != before) {
        m_breath = now;
        m_breathTime.start();
        m_saidStarted = false;
        if (before != SipPuffEvent::None)
            return before;
    }
    if (now != SipPuffEvent::None && !m_saidStarted) {
        m_saidStarted = true;
        return now == SipPuffEvent::Sip ? SipPuffEvent::SipStarted : SipPuffEvent::PuffStarted;
    }
    if (now != SipPuffEvent::None && m_breathTime.hasExpired(SipPuffHoldMs)) {
        m_breath = SipPuffEvent::None;
        m_ignoreBreath = true;
        return now == SipPuffEvent::Sip ? SipPuffEvent::SipHold : SipPuffEvent::PuffHold;
    }
    return SipPuffEvent::None;
}
