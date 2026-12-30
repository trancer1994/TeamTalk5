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

// For devices that say how strong a breath is, of 100
static constexpr double kNoise = 3;       // less than this is never a breath
static constexpr double kEnds = 0.6;      // of the strength that starts one, so that a wobble does not end it
static constexpr double kSame = 2;        // both directions of the joystick move together
static constexpr double kNearMiddle = 10; // where it can rest
static constexpr double kStill = 1;
static constexpr int kStillMs = 2000;

// False if the joystick is not there. Only Windows joysticks can be read so far.
static bool readButtons(int joystick, quint32& buttons, double* x = nullptr, double* y = nullptr)
{
#ifdef Q_OS_WIN
    JOYINFOEX info = {};
    info.dwSize = sizeof(info);
    info.dwFlags = JOY_RETURNBUTTONS | (x && y ? JOY_RETURNX | JOY_RETURNY : 0);
    if (joyGetPosEx(UINT(joystick), &info) != JOYERR_NOERROR)
        return false;
    buttons = info.dwButtons;
    if (x && y) {
        *x = info.dwXpos;
        *y = info.dwYpos;
    }
    return true;
#else
    Q_UNUSED(joystick);
    Q_UNUSED(buttons);
    Q_UNUSED(x);
    Q_UNUSED(y);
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

// By its maker and product numbers, so that another kind is not given the same buttons
static QString nameOf(int joystick)
{
#ifdef Q_OS_WIN
    JOYCAPSW about = {};
    if (joyGetDevCapsW(UINT_PTR(joystick), &about, sizeof(about)) == JOYERR_NOERROR)
        return QStringLiteral("joystick %1:%2").arg(uint(about.wMid), 4, 16, QLatin1Char('0'))
                                               .arg(uint(about.wPid), 4, 16, QLatin1Char('0'));
#else
    Q_UNUSED(joystick);
#endif
    return QStringLiteral("joystick");
}

QList<SipPuffThread::Joystick> SipPuffThread::findThem() const
{
    QList<Joystick> found;
    for (int number : findJoysticks()) {
        Joystick joystick;
        joystick.number = number;
        joystick.name = nameOf(number);
#ifdef Q_OS_WIN
        JOYCAPSW about = {};
        if (joyGetDevCapsW(UINT_PTR(number), &about, sizeof(about)) == JOYERR_NOERROR && about.wXmax > about.wXmin) {
            joystick.half = (double(about.wXmax) - about.wXmin) / 2;
            joystick.middle = about.wXmin + joystick.half;
        }
#endif
        found << joystick;
    }
    return found;
}

void SipPuffThread::setBreaths(const AACBreathSettings& breaths, double sipLimit, double puffLimit)
{
    const QMutexLocker locker(&m_lock);
    m_breaths = breaths;
    m_sipLimit = qMax(kNoise, sipLimit);
    m_puffLimit = qMax(kNoise, puffLimit);
}

// A device that says how strong a breath is moves both directions of its joystick by the same
// amount. 0 when it rests.
int SipPuffThread::pressureOf(Joystick& joystick, double x, double y)
{
    if (joystick.half <= 0)
        return 0;
    // From -100 to 100
    x = (x - joystick.middle) / joystick.half * 100;
    y = (y - joystick.middle) / joystick.half * 100;
    const bool nearMiddle = qMax(qAbs(x), qAbs(y)) <= kNearMiddle;
    if (!joystick.centred && !nearMiddle)
        return 0; // some have no joystick, and always say that it is in a corner
    joystick.centred = true;

    // It may not rest exactly in the middle
    if (!joystick.still.isValid() || qAbs(x - joystick.stillX) > kStill || qAbs(y - joystick.stillY) > kStill) {
        joystick.stillX = x;
        joystick.stillY = y;
        joystick.still.start();
    } else if (nearMiddle && !joystick.breathing && joystick.still.hasExpired(kStillMs)) {
        joystick.restX = x;
        joystick.restY = y;
    }

    const double moved = x - joystick.restX;
    if (qAbs(moved - (y - joystick.restY)) > kSame)
        return NotPressure;
    return qBound(-100, qRound(moved), 100);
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
    if (QGuiApplication::applicationState() != Qt::ApplicationActive || m_manager->isTeaching())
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

    // A button does not say how strong it was, so each one is at full strength
    switch (event) {
        case SipPuffEvent::Sip:
            m_manager->handleRawSip(100);
            break;

        case SipPuffEvent::Puff:
            m_manager->handleRawPuff(100);
            break;

        case SipPuffEvent::SipHold:
        case SipPuffEvent::PuffHold:
            m_manager->longButton(event == SipPuffEvent::PuffHold);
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
        m_joysticks = findThem();
        if (!hadOne && !m_joysticks.isEmpty()) {
            // A button that is already held when it connects is not a new breath
            m_breath = SipPuffEvent::None;
            m_ignoreBreath = true;
            emit deviceFound(m_looked, m_joysticks.first().name);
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

    AACBreathSettings breaths;
    double sipLimit = 0, puffLimit = 0;
    {
        const QMutexLocker locker(&m_lock);
        breaths = m_breaths;
        sipLimit = m_sipLimit;
        puffLimit = m_puffLimit;
    }
    const bool teaching = m_manager->isTeaching();
    bool measured = false;
    bool sips = false, puffs = false, longSips = false, longPuffs = false;
    for (qsizetype i = m_joysticks.size() - 1; i >= 0; --i) {
        Joystick& joystick = m_joysticks[i];
        quint32 pressed = 0;
        double x = 0, y = 0;
        if (!readButtons(joystick.number, pressed, &x, &y)) {
            m_joysticks.removeAt(i);
            continue;
        }
        const int pressure = pressureOf(joystick, x, y);
        if (!teaching)
            joystick.said.reset();
        else if (joystick.said != pressed || joystick.saidPressure != pressure) {
            joystick.said = pressed;
            joystick.saidPressure = pressure;
            emit buttonsChanged(joystick.name, pressed, pressure);
        }
        const AACBreathButtons mean = breaths.of(joystick.name);
        if (mean.strength) {
            const int breath = pressure == NotPressure ? 0 : pressure * mean.strength;
            const int strength = qAbs(breath);
            const auto limit = [&](bool puff) { return puff ? puffLimit : sipLimit; };
            if (m_manager->isMeasuringNow()) {
                measured = true;
                joystick.breathing = 0;
                if (strength > kNoise)
                    emit strengthFelt(breath > 0, strength);
                continue;
            }
            if (joystick.breathing && ((breath > 0) != (joystick.breathing > 0)
                                       || strength < limit(joystick.breathing > 0) * kEnds))
                joystick.breathing = 0;
            if (!joystick.breathing && strength >= limit(breath > 0))
                joystick.breathing = breath > 0 ? 1 : -1;
            sips |= joystick.breathing < 0;
            puffs |= joystick.breathing > 0;

            // It presses its buttons as well, for the same breath. Buttons on their own mean that
            // it has been set to work with those again.
            if (strength >= kNoise)
                joystick.ignoreButtons = true;
            else if (!pressed)
                joystick.ignoreButtons = false;
            if (joystick.ignoreButtons)
                continue;
        }
        sips |= bool(pressed & mean.sip);
        puffs |= bool(pressed & mean.puff);
        longSips |= bool(pressed & mean.longSip);
        longPuffs |= bool(pressed & mean.longPuff);
    }
    if (m_joysticks.isEmpty()) {
        m_breath = SipPuffEvent::None; // it was not finished
        emit deviceLost();
        return SipPuffEvent::None;
    }

    const SipPuffEvent now = sips ? SipPuffEvent::Sip : puffs ? SipPuffEvent::Puff : SipPuffEvent::None;
    const bool isLong = longSips || longPuffs;
    if (teaching || measured) { // and the breath that ends it does nothing here
        m_breath = SipPuffEvent::None;
        m_ignoreBreath = true;
        return SipPuffEvent::None;
    }
    if (m_ignoreBreath) {
        m_ignoreBreath = now != SipPuffEvent::None || isLong;
        return m_ignoreBreath ? SipPuffEvent::None : SipPuffEvent::Ended;
    }
    if (isLong) {
        m_breath = SipPuffEvent::None;
        m_ignoreBreath = true;
        return longSips ? SipPuffEvent::SipHold : SipPuffEvent::PuffHold;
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
