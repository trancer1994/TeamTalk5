#include "StateMachine.h"

#include <utility>

StateMachine::StateMachine(QObject* parent)
    : QObject(parent)
{
    // Create reconnect timer
    m_reconnectTimer = new QTimer(this);
    m_reconnectTimer->setSingleShot(true);

    // When the timer fires, attempt a reconnect
    connect(m_reconnectTimer, &QTimer::timeout,
            this, &StateMachine::attemptReconnect);
}
//
// UI → StateMachine
//

void StateMachine::onConnectRequested(const QString& host, int port)
{
    if (!m_backend)
        return;

    // Update internal state
    m_state.connectionState = ConnectionState::Connecting;
    emit connectionStateChanged(ConnectionState::Connecting);

    // Delegate to backend
    m_backend->connectToServer(host, port);
}

void StateMachine::onRefreshChannelsRequested()
{
    if (!m_backend)
        return;

    m_backend->refreshChannels();
}

void StateMachine::onJoinChannelRequested(int channelId)
{
    if (!m_backend)
        return;

    m_backend->joinChannel(channelId);
}

void StateMachine::onLeaveChannelRequested()
{
    if (!m_backend)
        return;

    m_backend->leaveChannel();
}

void StateMachine::onTransmitToggled(bool on)
{
    if (!m_backend)
        return;

    m_backend->setTransmitEnabled(on);
}

void StateMachine::onChannelsEnumerated(const QList<ChannelInfo>& channels)
{
    // Store in backend state
    m_state.channels = channels;

    // Convert to UI-friendly format
    QList<QPair<int, QString>> uiList;
    for (const auto& ch : channels) {
        uiList.append({ ch.id.toInt(), ch.name });
    }

    // Notify UI
    emit channelListChanged(uiList);
}

//
// Backend → StateMachine wiring
//

void StateMachine::attachBackend(BackendAdapter* backend)
{
    m_backend = backend;

    connect(backend, &BackendAdapter::channelsEnumerated,
            this, &StateMachine::onChannelsEnumerated);

    connect(backend, &BackendAdapter::connectionStateChanged,
            this, &StateMachine::onConnectionStateChanged);

    connect(backend, &BackendAdapter::channelEvent,
            this, &StateMachine::onChannelEvent);

    // Removed from it, or it was closed
    connect(backend, &BackendAdapter::channelForcedLeave,
            this, [this]() { m_channelPath.clear(); });

    connect(backend, &BackendAdapter::joinFailed, this, [this]() {
        if (stopGoingBack())
            emit rejoinFailed();
    });
    // It is asked for on its own screen
    connect(backend, &BackendAdapter::channelPasswordRequired,
            this, &StateMachine::stopGoingBack);

    connect(backend, &BackendAdapter::backendError,
            this, &StateMachine::onErrorOccurred);

    connect(backend, &BackendAdapter::selfVoiceEvent,
            this, &StateMachine::onSelfVoiceEvent);

    connect(backend, &BackendAdapter::audioDeviceEvent,
            this, &StateMachine::onAudioDeviceEvent);

    connect(backend, &BackendAdapter::aacMessageReceived,
            this, &StateMachine::onAACMessageReceived);
}
//
// Backend → UI translation
//

void StateMachine::onConnectionStateChanged(ConnectionState state)
{
    // Update internal state
    m_state.connectionState = state;
    emit connectionStateChanged(state);

    switch (state) {
    case ConnectionState::Connecting:
        // Somebody chose a server themself, so that one comes first
        if (m_reconnecting && !m_reconnectInProgress)
            stopAutoReconnect();
        m_linkChannel = std::exchange(m_nextChannel, ServerChannel());
        m_goingBack = m_linkChannel.isEmpty() && !m_lostChannelPath.isEmpty() && m_backend->isLastServer();
        break;

    case ConnectionState::Connected:
        // AACMainWindow refreshes the channels, once it has saved the server
        emit notifyUser(QStringLiteral("Connected to server"));
        if (!m_goingBack)
            forgetLostChannel(); // it was on another server
        // Otherwise it stops once they are back in their channel
        if (!m_reconnecting || m_channelPath.isEmpty())
            finishReconnecting();
        break;

    case ConnectionState::Disconnected:
    case ConnectionState::Error:
        // Clear channel list
        m_state.channels.clear();
        emit channelListChanged({});

        // Reset channel ID
        m_state.currentChannelId = -1;
        emit channelChanged(-1);

        if (state == ConnectionState::Disconnected)
            emit notifyUser(QStringLiteral("Disconnected from server"));
        else if (m_reconnecting)
            emit notifyUser(QStringLiteral("Reconnect failed"));

        // Kept even if it does not reconnect by itself, for when they do
        m_goingBack = false;
        if (state == ConnectionState::Disconnected && m_backend->lostByAccident()) {
            if (m_channelPath.isEmpty()) // lost again on the way to it
                m_channelPath = m_linkChannel.isEmpty() ? m_lostChannelPath : m_linkChannel.path;
            m_lostChannelPath = m_channelPath;
        }
        m_linkChannel = ServerChannel();

        // A server that never let them in is not tried again by itself
        m_reconnectInProgress = false;
        if (state == ConnectionState::Disconnected || m_reconnecting)
            tryAgainLater();
        break;
    }
}

void StateMachine::tryAgainLater()
{
    if (!m_backend || !m_backend->shouldReconnect() || m_reconnectAttempts >= m_maxReconnectAttempts) {
        giveUp();
        return;
    }

    // Exponential backoff: 3s, 6s, 12s, 24s, capped at 30s
    const int delay = qMin(30000, 3000 * (1 << m_reconnectAttempts));
    m_reconnecting = true;
    m_reconnectAttempts++;
    m_reconnectTimer->start(delay);
    emit reconnecting(m_reconnectAttempts, delay);
}

void StateMachine::giveUp()
{
    m_reconnectTimer->stop();
    m_reconnectAttempts = 0;
    m_reconnectInProgress = false;
    m_channelPath.clear();
    if (!std::exchange(m_reconnecting, false))
        return;

    emit notifyUser(QStringLiteral("Reconnect attempts stopped"));
    emit reconnectFailed();
    emit reconnectStopped();
}

void StateMachine::onChannelEvent(const ChannelEvent& event)
{
    if (event.type == ChannelEventType::Joined) {
        m_state.currentChannelId = event.channelId;
        m_channelPath = m_backend->channelPath(event.channelId);
        m_linkChannel = ServerChannel();
        forgetLostChannel();
        finishReconnecting();
        emit channelChanged(event.channelId);
    } else if (event.type == ChannelEventType::Left) {
        m_state.currentChannelId = -1;
        m_channelPath.clear();
        emit channelChanged(-1);
    }
}

void StateMachine::onErrorOccurred(const ErrorEvent& error)
{
    emit errorOccurred(error.message);
}

void StateMachine::onSelfVoiceEvent(const SelfVoiceEvent& event)
{
    emit selfVoiceStateChanged(event.state);
}

void StateMachine::onAudioDeviceEvent(const AudioDeviceEvent& event)
{
    emit audioDeviceStateChanged(event.type);
}

void StateMachine::onAACMessageReceived(const AACMessage& msg)
{
    emit incomingTextMessage(msg.fromUserId, msg.text);
}

void StateMachine::attemptReconnect()
{
    // The setting may have been turned off, or the server removed, while it waited
    if (!m_backend || !m_backend->shouldReconnect()) {
        giveUp();
        return;
    }

    m_reconnectInProgress = true;
    emit notifyUser(QStringLiteral("Reconnecting…"));
    m_backend->reconnectQuietly();
}

bool StateMachine::reconnectNow()
{
    if (!m_reconnecting)
        return false;
    if (!m_reconnectInProgress) {
        m_reconnectTimer->stop();
        attemptReconnect();
    }
    return true;
}

void StateMachine::rejoinChannel()
{
    // A copy, because it is forgotten as soon as the backend says that it did not work
    const ServerChannel channel = m_linkChannel.isEmpty() && m_goingBack
        ? ServerChannel{m_lostChannelPath, QString()} : m_linkChannel;
    if (!channel.isEmpty())
        m_backend->rejoinChannel(channel.path, channel.password);
}

void StateMachine::goToChannel(const ServerChannel& channel)
{
    m_linkChannel = channel;
    rejoinChannel();
}

// Connected, but the channel could not be opened. False if they were not on the way back to it.
bool StateMachine::stopGoingBack()
{
    if (!isGoingBack())
        return false;
    finishReconnecting();
    forgetLostChannel();
    m_linkChannel = ServerChannel();
    if (m_backend->currentChannelId() <= 0) // otherwise they are still in the one from before
        m_channelPath.clear();
    return true;
}

void StateMachine::forgetLostChannel()
{
    m_lostChannelPath.clear();
    m_goingBack = false;
}

void StateMachine::stopAutoReconnect()
{
    const bool trying = m_reconnectInProgress;
    if (!finishReconnecting())
        return;

    m_channelPath.clear();
    m_goingBack = false;
    m_linkChannel = ServerChannel();
    // Also on the way back to the channel, or it would open after they left
    if (trying)
        m_backend->disconnectFromServer();
}

bool StateMachine::finishReconnecting()
{
    m_reconnectTimer->stop();
    m_reconnectAttempts = 0;
    m_reconnectInProgress = false;
    if (!std::exchange(m_reconnecting, false))
        return false;

    // By then the person is on the next screen, so AACFocus does not stop at Reconnect on the way
    QTimer::singleShot(0, this, &StateMachine::reconnectStopped);
    return true;
}
