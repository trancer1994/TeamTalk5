#include "AACBackgroundSound.h"

#include "AACFramework.h"
#include "AACSoundSession.h"
#include "BackendAdapter.h"
#include "StateMachine.h"

#include <utility>

AACBackgroundSound::AACBackgroundSound(AACSoundSession* session, BackendAdapter* backend,
                                       StateMachine* stateMachine, AACAccessibilityManager* aac,
                                       QObject* parent)
    : QObject(parent)
    , m_session(session)
    , m_backend(backend)
    , m_stateMachine(stateMachine)
    , m_aac(aac)
{
    m_session->setParent(this);
    connect(m_session, &AACSoundSession::wentToBackground, this, &AACBackgroundSound::onWentToBackground);
    connect(m_session, &AACSoundSession::cameBack, this, &AACBackgroundSound::onCameBack);
    connect(m_session, &AACSoundSession::interrupted, this, &AACBackgroundSound::onInterrupted);
    connect(m_session, &AACSoundSession::canContinue, this, &AACBackgroundSound::onCanContinue);
    connect(m_session, &AACSoundSession::timeUp, this, &AACBackgroundSound::onTimeUp);
    connect(m_session, &AACSoundSession::deviceLost, this, [this]() {
        // Without headphones, people near them would hear private messages
        m_aac->speechEngine()->hidePrivateMessages();
        m_backend->openSoundAgain();
    });
    m_session->useEarpiece(m_aac->modes().useEarpiece);
    connect(m_aac, &AACAccessibilityManager::modesChanged, m_session, [this](const AACModeFlags& modes) {
        m_session->useEarpiece(modes.useEarpiece);
    });

    // A moment later, when the state machine knows about it too
    m_check.setSingleShot(true);
    connect(&m_check, &QTimer::timeout, this, &AACBackgroundSound::check);
    const auto checkSoon = [this]() {
        if (m_background)
            m_check.start(0);
    };
    connect(m_backend, &BackendAdapter::channelEvent, this, checkSoon);
    connect(m_backend, &BackendAdapter::channelForcedLeave, this, checkSoon);
    connect(m_backend, &BackendAdapter::connectionStateChanged, this, checkSoon);
    connect(m_stateMachine, &StateMachine::reconnecting, this, checkSoon);
    connect(m_stateMachine, &StateMachine::reconnectStopped, this, checkSoon);
    connect(m_stateMachine, &StateMachine::rejoinFailed, this, checkSoon);
}

void AACBackgroundSound::onWentToBackground()
{
    if (std::exchange(m_background, true))
        return;
    m_timeUp = false;
    m_session->askForTime(); // until it is clear what is still needed
    if (!m_interrupted) {
        m_aac->speechEngine()->setNotices(AACSpeechEngine::Notices::Important);
        if (m_backend->currentChannelId() > 0 && m_backend->transmitEnabled())
            m_aac->speechEngine()->speakNotification(tr("Your microphone is still on."), SpeechPriority::Critical);
    }
    m_check.start(0);
}

void AACBackgroundSound::onCameBack()
{
    m_background = false;
    m_timeUp = false;
    m_check.stop();
    if (!m_interrupted) {
        m_aac->speechEngine()->setNotices(AACSpeechEngine::Notices::All);
        takeSound();
    }
    // The next try could be half a minute away
    m_stateMachine->reconnectNow();
    m_session->giveTimeBack();
}

void AACBackgroundSound::onInterrupted()
{
    if (std::exchange(m_interrupted, true))
        return;
    if (m_background)
        m_session->askForTime();
    // The system has silenced the voice, so it would never say that it has finished
    m_aac->speechEngine()->stop();
    m_aac->speechEngine()->setNotices(AACSpeechEngine::Notices::Wait);
    if (m_backend->turnMicrophoneOffQuietly())
        m_microphoneWasOn = true;
    m_backend->letGoOfSound();
    m_letGo = true;
}

void AACBackgroundSound::onCanContinue()
{
    m_interrupted = false;
    m_aac->speechEngine()->setNotices(m_background ? AACSpeechEngine::Notices::Important
                                                   : AACSpeechEngine::Notices::All);
    if (!m_background || needsSound())
        takeSound();
    // They may have turned it on again themself
    if (std::exchange(m_microphoneWasOn, false) && !m_interrupted && !m_backend->transmitEnabled()) {
        const QString words = tr("The sound was interrupted, so your microphone is off. "
                                 "Turn it on again when you want to talk.");
        m_aac->speechEngine()->speakNotification(words, SpeechPriority::Critical);
        //: Short for "your microphone is off"
        emit microphoneTurnedOff(words, tr("Microphone is off"));
    }
    if (m_background)
        m_check.start(0);
}

void AACBackgroundSound::onTimeUp()
{
    m_timeUp = true;
    if (!m_background || m_interrupted || (m_backend->currentChannelId() > 0 && !m_stateMachine->isGoingBack()))
        return;
    letGo(); // the app is paused now, and goes on when they come back
}

bool AACBackgroundSound::needsSound() const
{
    return m_backend->currentChannelId() > 0 || m_stateMachine->isGoingBack();
}

void AACBackgroundSound::check()
{
    if (!m_background || m_interrupted)
        return;

    if (m_stateMachine->isGoingBack()) {
        // Nothing is playing now, so without this the system would pause the app
        if (!m_timeUp) {
            m_session->askForTime();
            takeSound();
        }
    } else if (needsSound()) {
        m_timeUp = false;
        takeSound();
        m_session->giveTimeBack();
    } else if (!m_timeUp && m_aac->speechEngine()->hasMoreToSay()) {
        m_check.start(500); // their own message, or why they are not in the channel any more
    } else {
        letGo();
        m_session->giveTimeBack();
    }
}

void AACBackgroundSound::takeSound()
{
    if (!m_letGo)
        return;
    if (!m_session->start()) {
        onInterrupted();
        return;
    }
    m_letGo = false;
    m_backend->takeSoundBack();
}

void AACBackgroundSound::letGo()
{
    if (std::exchange(m_letGo, true))
        return;
    m_backend->letGoOfSound();
    m_session->stop();
}
