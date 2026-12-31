#pragma once

#include <QObject>
#include <QTimer>

class AACAccessibilityManager;
class AACSoundSession;
class BackendAdapter;
class StateMachine;

// Keeps people in their channel while another app is in front or the display is locked, and
// brings the sound back after a phone call or Siri.
//
// - The microphone and speakers are only kept in the background while they are in a channel, or
//   on the way back to it.
// - The microphone stays as they left it, and they are told if it is on. Only after an
//   interruption it is off until they turn it on again, because they may not know that people
//   can hear them.
// - In the background only messages and problems are spoken, in the app's own voice.
class AACBackgroundSound : public QObject {
    Q_OBJECT
public:
    // Takes over the session
    AACBackgroundSound(AACSoundSession* session, BackendAdapter* backend, StateMachine* stateMachine,
                       AACAccessibilityManager* aac, QObject* parent = nullptr);

signals:
    // To show it too. It has been spoken.
    void microphoneTurnedOff(const QString& words, const QString& fewWords);

private:
    void onWentToBackground();
    void onCameBack();
    void onInterrupted();
    void onCanContinue();
    void onTimeUp();
    void check(); // whether the sound is still needed in the background
    bool needsSound() const;
    void takeSound();
    void letGo();

    AACSoundSession* m_session = nullptr;
    BackendAdapter* m_backend = nullptr;
    StateMachine* m_stateMachine = nullptr;
    AACAccessibilityManager* m_aac = nullptr;
    QTimer m_check;
    bool m_background = false;
    bool m_interrupted = false;
    bool m_letGo = false;
    bool m_timeUp = false;
    bool m_microphoneWasOn = false; // when it was interrupted
};
