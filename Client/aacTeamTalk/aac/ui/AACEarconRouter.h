#pragma once
#include <QElapsedTimer>
#include <QHash>
#include <QList>
#include <QObject>
#include <QTimer>

class AACAccessibilityManager;

enum class AACEvent {
    None,
    NavigateForward,
    NavigateBack,
    FocusInitialised,
    FocusWrapped,
    Click,
    Backspace,
    Enter,
    Action,
    MoveCursor,
    Activate,
    Confirm,
    Adjust,
    ModeChange,
    SafetyChange,
    Error,
    MessageReceived,
    PrivateMessageReceived,
    MessageSent,
    ChannelJoin,
    ChannelLeave,
    UserJoin,
    UserLeave,
    TransmitOn,
    TransmitOff,
    ConnectionLost,
    ReconnectAttempt,
    ReconnectFailed,
    ReconnectSuccess,
    Help
};

// Most important first
enum class AACPriority {
    High,       // Errors + connection lost
    Help,       // Help earcon
    Medium,     // Confirm + talking on or off
    Nav,        // Navigation + reconnect
    Low,        // Activation + changes + message sent
    VeryLow,    // Messages received + join and leave
    Tick        // Key clicks + focus
};

// Every earcon in the app goes through here. This decides which one plays and when, and
// AACFeedbackEngine makes the sound. There is one, in AACAccessibilityManager, so never
// create another.
class AACEarconRouter : public QObject
{
    Q_OBJECT
public:
    explicit AACEarconRouter(AACAccessibilityManager* aac, QObject* parent = nullptr);

    // Navigation
    void navForward()        { play(AACEvent::NavigateForward); }
    void navBack()           { play(AACEvent::NavigateBack); }

    // Focus
    void focusInit()         { play(AACEvent::FocusInitialised); }
    void focusWrapped()      { play(AACEvent::FocusWrapped); }

    // Pressing and choosing. A press clicks once, even if what it does also calls activate().
    // Backspace, Enter and keys that do something have their own sound instead of the click.
    void click(AACEvent key = AACEvent::Click);
    void activate();
    void confirm()           { play(AACEvent::Confirm); }

    // Settings
    void adjust()            { play(AACEvent::Adjust); }
    void modeChange()        { play(AACEvent::ModeChange); }
    void safetyChange()      { play(AACEvent::SafetyChange); }

    void error()             { play(AACEvent::Error); }

    // Messaging
    void messageReceived()        { play(AACEvent::MessageReceived); }
    void privateMessageReceived() { play(AACEvent::PrivateMessageReceived); }
    void messageSent()            { play(AACEvent::MessageSent); }

    // Channel events
    void channelJoin()       { play(AACEvent::ChannelJoin); }
    void channelLeave()      { play(AACEvent::ChannelLeave); }
    void userJoin()          { play(AACEvent::UserJoin); }
    void userLeave()         { play(AACEvent::UserLeave); }

    // Talking
    void transmitOn()        { play(AACEvent::TransmitOn); }
    void transmitOff()       { play(AACEvent::TransmitOff); }

    // Connection
    void connectionLost()    { play(AACEvent::ConnectionLost); }
    void reconnectAttempt()  { play(AACEvent::ReconnectAttempt); }
    void reconnectFailed()   { play(AACEvent::ReconnectFailed); }
    void reconnectSuccess()  { play(AACEvent::ReconnectSuccess); }

    // Always plays at once
    void help()              { play(AACEvent::Help); }

private:
    bool play(AACEvent ev); // true if it was heard now
    qint64 waitFor(AACPriority p, bool news = false) const; // 0 when it can play now
    void playWaiting();
    void sound(AACEvent ev);

    AACAccessibilityManager* m_aac = nullptr;
    QElapsedTimer m_clock;
    QHash<AACEvent, qint64> m_lastHeard;

    bool m_heardAny = false;
    AACPriority m_lastPriority = AACPriority::Tick;
    qint64 m_lastTime = 0;

    // News that arrived during a more important sound. It plays straight afterwards.
    QList<AACEvent> m_waiting;
    QTimer m_waitTimer;

    QElapsedTimer m_sinceClick;
};
