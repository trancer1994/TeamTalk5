#include "AACEarconRouter.h"
#include "AACFramework.h"

namespace {

struct Rule {
    AACPriority priority;
    int gapMs;             // the same event again within this time is one event
    bool news;             // waits its turn instead of being dropped
    bool quietWhenTired;   // silent in fatigue mode
    void (AACFeedbackEngine::*sound)();
};

constexpr int kSameImportanceMs = 120;
constexpr int kLessImportantMs = 200;
constexpr int kKeyMs = 50;   // long enough for the sound of a key to finish
constexpr int kNewsMs = 200; // long enough for the sound before it to finish
constexpr int kOnePressMs = 1000;

} // namespace

// AACFeedbackEngine lets only this class play its sounds
struct AACEarconRules
{
    static Rule of(AACEvent ev)
    {
        using F = AACFeedbackEngine;
        using P = AACPriority;
        switch (ev) {
        case AACEvent::NavigateForward:        return {P::Nav,     150, false, false, &F::playStepAdvance};
        case AACEvent::NavigateBack:           return {P::Nav,     150, false, false, &F::playStepAdvance};
        case AACEvent::FocusInitialised:       return {P::Tick,     80, false, false, &F::playFocus};
        case AACEvent::FocusWrapped:           return {P::Tick,     80, false, false, &F::playFocus};
        case AACEvent::Click:                  return {P::Tick,      0, false, true,  &F::playClick};
        case AACEvent::Backspace:              return {P::Tick,      0, false, true,  &F::playBackspace};
        case AACEvent::Enter:                  return {P::Tick,      0, false, true,  &F::playEnter};
        case AACEvent::Action:                 return {P::Tick,      0, false, true,  &F::playAction};
        case AACEvent::MoveCursor:             return {P::Tick,      0, false, true,  &F::playMoveCursor};
        case AACEvent::Activate:               return {P::Low,      60, false, false, &F::playActivate};
        case AACEvent::Confirm:                return {P::Medium,  120, false, false, &F::playDwellComplete};
        case AACEvent::Adjust:                 return {P::Low,      60, false, false, &F::playAdjust};
        case AACEvent::ModeChange:             return {P::Low,     120, false, false, &F::playModeChange};
        case AACEvent::SafetyChange:           return {P::Medium,  120, true,  false, &F::playSafetyChange};
        case AACEvent::Error:                  return {P::High,    300, true,  false, &F::playError};
        case AACEvent::MessageReceived:        return {P::VeryLow, 150, true,  true,  &F::playIncomingMessage};
        case AACEvent::PrivateMessageReceived: return {P::VeryLow, 150, true,  true,  &F::playPrivateMessage};
        case AACEvent::MessageSent:            return {P::Low,     120, true,  false, &F::playMessageSent};
        case AACEvent::ChannelJoin:            return {P::VeryLow, 200, true,  true,  &F::playUserJoin};
        case AACEvent::ChannelLeave:           return {P::VeryLow, 200, true,  true,  &F::playUserLeave};
        case AACEvent::UserJoin:               return {P::VeryLow, 200, true,  true,  &F::playUserJoin};
        case AACEvent::UserLeave:              return {P::VeryLow, 200, true,  true,  &F::playUserLeave};
        case AACEvent::TransmitOn:             return {P::Medium,  150, true,  true,  &F::playTransmitOn};
        case AACEvent::TransmitOff:            return {P::Medium,  150, true,  true,  &F::playTransmitOff};
        case AACEvent::ConnectionLost:         return {P::High,    500, true,  true,  &F::playConnectionLost};
        case AACEvent::ReconnectAttempt:       return {P::Nav,     500, true,  true,  &F::playConnectionLost};
        case AACEvent::ReconnectFailed:        return {P::Nav,     500, true,  true,  &F::playServerError};
        case AACEvent::ReconnectSuccess:       return {P::Nav,     500, true,  true,  &F::playConnectionRestored};
        case AACEvent::Help:                   return {P::Help,    150, false, false, &F::playHelp};
        case AACEvent::None:                   break;
        }
        return {P::Tick, 0, false, false, nullptr};
    }

    // Only the latest of these two matters, so people always know if they can be heard
    static AACEvent oppositeOf(AACEvent ev)
    {
        if (ev == AACEvent::TransmitOn)
            return AACEvent::TransmitOff;
        if (ev == AACEvent::TransmitOff)
            return AACEvent::TransmitOn;
        return AACEvent::None;
    }
};

AACEarconRouter::AACEarconRouter(AACAccessibilityManager* aac, QObject* parent)
    : QObject(parent)
    , m_aac(aac)
{
    m_clock.start();
    m_waitTimer.setSingleShot(true);
    m_waitTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_waitTimer, &QTimer::timeout, this, &AACEarconRouter::playWaiting);
}

void AACEarconRouter::click(AACEvent key)
{
    if (play(key))
        m_sinceClick.start();
    else
        m_sinceClick.invalidate();
}

void AACEarconRouter::activate()
{
    const bool clicked = m_sinceClick.isValid() && m_sinceClick.elapsed() < kOnePressMs;
    m_sinceClick.invalidate();
    if (!clicked)
        play(AACEvent::Activate);
}

bool AACEarconRouter::play(AACEvent ev)
{
    const Rule rule = AACEarconRules::of(ev);
    if (!m_aac || !rule.sound || (rule.quietWhenTired && m_aac->modes().fatigueMode))
        return false;

    m_waiting.removeAll(AACEarconRules::oppositeOf(ev));

    const auto heard = m_lastHeard.constFind(ev);
    if (heard != m_lastHeard.constEnd() && m_clock.elapsed() - *heard < rule.gapMs)
        return false;

    const qint64 wait = ev == AACEvent::Help ? 0 : waitFor(rule.priority, rule.news);
    if (wait == 0) {
        m_waiting.removeAll(ev);
        sound(ev);
        return true;
    }
    if (!rule.news || m_waiting.contains(ev))
        return false;
    m_waiting << ev;
    if (!m_waitTimer.isActive())
        m_waitTimer.start(int(wait));
    return false;
}

qint64 AACEarconRouter::waitFor(AACPriority p, bool news) const
{
    if (!m_heardAny)
        return 0;
    if (p < m_lastPriority) {
        // News never covers the key press that caused it, or the other way round
        if (news && m_lastPriority == AACPriority::Tick)
            return qMax<qint64>(0, kKeyMs - (m_clock.elapsed() - m_lastTime));
        return 0;
    }
    const int hold = news ? kNewsMs : p == m_lastPriority ? kSameImportanceMs : kLessImportantMs;
    // Quick typing clicks every time
    if (p == AACPriority::Tick && p == m_lastPriority)
        return 0;
    return qMax<qint64>(0, hold - (m_clock.elapsed() - m_lastTime));
}

void AACEarconRouter::playWaiting()
{
    if (m_waiting.isEmpty())
        return;

    int next = 0;
    for (int i = 1; i < m_waiting.size(); ++i)
        if (AACEarconRules::of(m_waiting[i]).priority < AACEarconRules::of(m_waiting[next]).priority)
            next = i;

    const qint64 wait = waitFor(AACEarconRules::of(m_waiting[next]).priority, true);
    if (wait > 0) {
        m_waitTimer.start(int(wait));
        return;
    }
    sound(m_waiting.takeAt(next));
    if (!m_waiting.isEmpty())
        m_waitTimer.start(kNewsMs);
}

void AACEarconRouter::sound(AACEvent ev)
{
    const Rule rule = AACEarconRules::of(ev);
    m_heardAny = true;
    m_lastPriority = rule.priority;
    m_lastTime = m_clock.elapsed();
    m_lastHeard[ev] = m_lastTime;
    m_lastHeard.remove(AACEarconRules::oppositeOf(ev));

    if (AACFeedbackEngine* engine = m_aac->feedbackEngine())
        (engine->*rule.sound)();
}
