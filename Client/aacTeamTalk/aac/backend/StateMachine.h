#pragma once

#include <QObject>
#include <QTimer>
#include "BackendEvents.h"
#include "BackendAdapter.h"
#include "BackendState.h"

class StateMachine : public QObject {
    Q_OBJECT
public:
    explicit StateMachine(QObject* parent = nullptr);
    // After the connection was lost by accident, it tries the last server again until it
    // answers, somebody stops it, or it has tried often enough. It also goes back to the
    // channel they were in, and so does the person if they connect again themself.
    bool isReconnecting() const { return m_reconnecting; }
    // True while their own channel comes next, so the channel list is not shown first
    bool isGoingBack() const { return m_reconnecting || m_goingBack || !m_linkChannel.isEmpty(); }
    // The channel a link or code leads to, for the next time it connects. Call this just before.
    void setNextChannel(const ServerChannel& channel) { m_nextChannel = channel; }
    // The same, when they are on that server already
    void goToChannel(const ServerChannel& channel);
    void stopAutoReconnect();
    // Tries now instead of waiting. False if it is not reconnecting.
    bool reconnectNow();
    // For AACMainWindow, once it has the channels
    void rejoinChannel();

    void attachBackend(BackendAdapter* backend);

signals:
    // UI-facing signals
    void channelListChanged(const QList<QPair<int, QString>>& channels);
    void connectionStateChanged(ConnectionState state);
    void channelChanged(int channelId);
    void errorOccurred(const QString& message);

    void notifyUser(const QString& message);
    // Sent when the connection is lost, and after every try that did not work
    void reconnecting(int attempt, int delayMs);
    void reconnectFailed(); // it has given up, just before reconnectStopped
    void reconnectStopped();
    void rejoinFailed(); // connected, but not back in the channel, or not in the one from a link

    void selfVoiceStateChanged(SelfVoiceState state);
    void audioDeviceStateChanged(AudioDeviceEventType type);
    void incomingTextMessage(int fromUserId, const QString& message);

public slots:
    // UI → StateMachine
    void onConnectRequested(const QString& host, int port);
    void onRefreshChannelsRequested();
    void onJoinChannelRequested(int channelId);
    void onLeaveChannelRequested();
    void onTransmitToggled(bool on);

private slots:
    void onConnectionStateChanged(ConnectionState state);
    void attemptReconnect();
    void onChannelEvent(const ChannelEvent& event);
    void onErrorOccurred(const ErrorEvent& error);
    void onChannelsEnumerated(const QList<ChannelInfo>& channels);

    void onSelfVoiceEvent(const SelfVoiceEvent& event);
    void onAudioDeviceEvent(const AudioDeviceEvent& event);
    void onAACMessageReceived(const AACMessage& msg);

private:
    void tryAgainLater();
    void giveUp();
    void forgetLostChannel();
    bool stopGoingBack();
    bool finishReconnecting(); // false if it was not

    QTimer* m_reconnectTimer = nullptr;
    int m_reconnectAttempts = 0;
    int m_maxReconnectAttempts = 10;

    BackendAdapter* m_backend = nullptr;
    BackendState m_state;
    QString m_channelPath;              // the channel they are in, kept while reconnecting
    QString m_lostChannelPath;          // the channel an accident took them out of, until they are back
    ServerChannel m_nextChannel;        // from a link, until it connects
    ServerChannel m_linkChannel;        // from a link, until they are in it
    bool m_goingBack = false;           // connecting to the server which that channel is on
    bool m_reconnecting = false;        // from losing the connection until it stops
    bool m_reconnectInProgress = false; // one try, while it is waiting for the server
};
