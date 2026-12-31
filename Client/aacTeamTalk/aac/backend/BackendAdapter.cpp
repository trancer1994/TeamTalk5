#include "BackendAdapter.h"
#include "aac/core/AACMessageCodec.h"
#include "AACFramework.h"
#include "AACEarconRouter.h"
#include <QCoreApplication>
#include <QDir>
#include <QTemporaryFile>
#include <QTextStream>
#include <algorithm>
#include <cmath>
#include <utility>

using AACTeamTalk::fromText;
using AACTeamTalk::toText;

BackendAdapter::BackendAdapter(QObject* parent)
    : QObject(parent)
{
    // Initialise TeamTalk instance
    m_tt = TT_InitTeamTalkPoll();
    TT_EnableWholeTextMessages(m_tt, TRUE);

    // Auto‑silence timer
    m_autoSilenceTimer = new QTimer(this);
    m_autoSilenceTimer->setInterval(1000); // 1s tick
    connect(m_autoSilenceTimer, &QTimer::timeout,
            this, &BackendAdapter::onAutoSilenceTick);

    // Plugging in one device gives several events, so wait for the last one
    m_sound = std::make_unique<AACSoundDevices>(m_tt);
    m_soundTimer = new QTimer(this);
    m_soundTimer->setSingleShot(true);
    m_soundTimer->setInterval(500);
    connect(m_soundTimer, &QTimer::timeout,
            this, &BackendAdapter::openSoundDevices);

    // TeamTalk takes a few seconds of a message at a time
    m_speechTimer = new QTimer(this);
    m_speechTimer->setInterval(50);
    connect(m_speechTimer, &QTimer::timeout, this, &BackendAdapter::sendSpeech);

    // The first time as soon as the application is ready to hear the result
    QTimer::singleShot(0, this, &BackendAdapter::openSoundDevices);
}

BackendAdapter::~BackendAdapter()
{
    // Lets go of the microphone and speakers
    m_sound->close();
    if (m_tt)
        TT_CloseTeamTalk(m_tt);
}

//
// ------------------------------------------------------------
// Connection
// ------------------------------------------------------------
//

void BackendAdapter::connectToServer(const QString& host, int port,
                                     const QString& username, const QString& password,
                                     const ServerRoute& route)
{
    m_quietly = false;
    startConnecting({host, port, username, password, route});
}

void BackendAdapter::startConnecting(const Login& login)
{
    if (!m_tt)
        return;

    if (TT_GetFlags(m_tt) & CLIENT_CONNECTION)
        disconnectFromServer();

    m_login = login;

    log(QString("Connecting to %1:%2 as %3")
        .arg(login.host).arg(login.port).arg(login.username));

    emit connectionStateChanged(ConnectionState::Connecting);

    const ServerRoute& route = login.route;
    if (route.encrypted && !prepareEncryption(route.certificates)) {
        connectionFailed(tr("Could not make a secure connection to the server."), false);
        return;
    }

    // Logs in once CLIENTEVENT_CON_SUCCESS arrives
    if (!TT_Connect(m_tt, toText(login.host).c_str(), login.port,
                    route.udpPort > 0 ? route.udpPort : login.port, 0, 0, route.encrypted)) {
        connectionFailed(tr("Could not find the server. Please check its address."));
        return;
    }
    m_answerBy.setRemainingTime(ServerAnswerTimeoutMs);
}

bool BackendAdapter::prepareEncryption(const ServerCertificates& certificates)
{
    // TeamTalk reads certificates from files. Only this user can read these, and they are
    // deleted at the end of this function, when TeamTalk has read them.
    QTemporaryFile authority, client, clientKey;
    const auto save = [](QTemporaryFile& file, const QString& pem, TTCHAR (&path)[TT_STRLEN]) {
        if (pem.isEmpty())
            return true;
        const QByteArray data = pem.toUtf8();
        if (!file.open() || file.write(data) != data.size())
            return false;
        file.close();
        const AACTeamTalk::Text name = toText(QDir::toNativeSeparators(file.fileName()));
        if (name.size() >= TT_STRLEN)
            return false;
        std::copy(name.begin(), name.end(), path);
        return true;
    };

    // Always set, or the certificates of the server before this one would be used
    EncryptionContext context = {};
    context.bVerifyPeer = certificates.checkServer;
    context.nVerifyDepth = certificates.checkServer ? 0 : -1; // -1: any certificate will do
    return save(authority, certificates.authority, context.szCAFile)
        && save(client, certificates.client, context.szCertificateFile)
        && save(clientKey, certificates.clientKey, context.szPrivateKeyFile)
        && TT_SetEncryptionContext(m_tt, &context);
}

BackendAdapter::Login BackendAdapter::lastLogin() const
{
    if (!m_aacFramework || !m_aacFramework->accessibilityManager())
        return {};

    const auto* acc = m_aacFramework->accessibilityManager();
    return {acc->lastHost(), acc->lastPort(), acc->lastUsername(), acc->lastPassword(),
            acc->lastRoute()};
}

void BackendAdapter::reconnectLastServer()
{
    const Login login = lastLogin();
    if (!login.host.isEmpty())
        connectToServer(login.host, login.port, login.username, login.password, login.route);
}

void BackendAdapter::reconnectQuietly()
{
    const Login login = lastLogin();
    if (login.host.isEmpty())
        return;
    m_quietly = true;
    startConnecting(login);
}

bool BackendAdapter::isLastServer() const
{
    const Login last = lastLogin();
    return !last.host.isEmpty() && m_login.port == last.port && m_login.username == last.username
        && m_login.host.compare(last.host, Qt::CaseInsensitive) == 0;
}

bool BackendAdapter::isLoggedIn() const
{
    return m_tt && (TT_GetFlags(m_tt) & CLIENT_AUTHORIZED);
}

bool BackendAdapter::isLoggedInTo(const QString& host, int port, const QString& username) const
{
    return isLoggedIn() && m_login.port == port
        && m_login.host.compare(host, Qt::CaseInsensitive) == 0
        && m_login.username == username;
}

bool BackendAdapter::shouldReconnect() const
{
    // The last server is forgotten when the person removes it from their servers
    return m_worthRetrying && !lastLogin().host.isEmpty()
        && m_aacFramework->accessibilityManager()->modes().autoReconnect;
}

void BackendAdapter::disconnectFromServer()
{
    if (!m_tt)
        return;

    log("Disconnecting from server");
    const bool connected = TT_GetFlags(m_tt) & CLIENT_CONNECTION;
    m_connectionLost = false;
    m_worthRetrying = false;
    forgetServer();

    // TeamTalk does not tell us when we disconnect ourselves
    if (connected)
        emit connectionStateChanged(ConnectionState::Disconnected);
}

void BackendAdapter::shutdown()
{
    disconnectFromServer();
    m_soundTimer->stop();
    m_sound->close();
}

void BackendAdapter::onLoggedIn()
{
    m_loginCommand = 0;
    m_answerBy = QDeadlineTimer::Forever;
    log("Logged in");

    // Only remember a server which let us in
    if (m_aacFramework && m_aacFramework->accessibilityManager()) {
        auto* acc = m_aacFramework->accessibilityManager();
        acc->setLastHost(m_login.host);
        acc->setLastPort(static_cast<quint16>(m_login.port));
        acc->setLastUsername(m_login.username);
        acc->setLastPassword(m_login.password);
        acc->setLastRoute(m_login.route);
        acc->saveProfile();
    }

    if (std::exchange(m_connectionLost, false) &&
        m_aacFramework && m_aacFramework->earcons())
        m_aacFramework->earcons()->reconnectSuccess();

    emit connectionStateChanged(ConnectionState::Connected);
}

// Could not get in
void BackendAdapter::connectionFailed(const QString& reason, bool worthRetrying)
{
    m_worthRetrying = worthRetrying;
    forgetServer();
    if (m_quietly && shouldReconnect()) {
        log(reason);
        emit backendError({reason});
    } else {
        reportError(reason);
    }
    emit connectionStateChanged(ConnectionState::Error);
}

void BackendAdapter::onConnectFailed()
{
    if (m_answerBy.isForever())
        return; // they already know, or stopped it themself

    // The number is from OpenSSL if the server was there and the two could not agree, for
    // example because its certificate is not trusted. Trying again would not change that.
    // Smaller numbers are from Windows: the server was not reached.
    constexpr int FirstOpenSslError = 1 << 23;
    constexpr int HungUp = 294; // SSL_R_UNEXPECTED_EOF_WHILE_READING, as while it restarts
    if (m_secureError >= FirstOpenSslError)
        connectionFailed(tr("Could not make a secure connection to the server."),
                         m_secureError % FirstOpenSslError == HungUp);
    else
        connectionFailed(tr("The server did not respond. Please check your connection."));
}

// Some servers accept the connection and then say nothing. An encrypted one does that while
// it waits for us to start the encryption.
void BackendAdapter::onServerSilent()
{
    const bool maybeEncrypted = !m_login.route.encrypted && m_loginCommand == 0;
    connectionFailed(maybeEncrypted
        ? tr("The server did not answer. If it is an encrypted server, "
             "turn on Encrypted server under Connect manually.")
        : tr("The server did not answer. Please try again."));
}

// Was in, and now is not
void BackendAdapter::connectionEnded(const QString& reason, bool loggedOut)
{
    m_connectionLost = true;
    m_worthRetrying = !m_removedFromServer && !loggedOut;
    endChannelAudio(tr("Recording stopped, because the connection was lost."));
    forgetServer();

    if (m_aacFramework && m_aacFramework->earcons())
        m_aacFramework->earcons()->connectionLost();

    reportError(reason);
    emit connectionStateChanged(ConnectionState::Disconnected);
}

void BackendAdapter::forgetServer()
{
    endChannelAudio(tr("Recording stopped, because you left the server."));
    if (m_speaking)
        endSpeech(false);
    TT_Disconnect(m_tt);
    m_answerBy = QDeadlineTimer::Forever;
    m_secureError = 0;
    m_loginCommand = 0;
    m_joinCommand = 0;
    m_leaveCommand = 0;
    m_leaveReason.clear();
    m_removedFromServer = false;
    m_joinedChannel = false;
    m_users.clear();
    sendChannelUsers();
    updateSelfVoice();
    giveBackMessagesOnTheWay();
}

//
// ------------------------------------------------------------
// Channel operations
// ------------------------------------------------------------
//

void BackendAdapter::refreshChannels()
{
    if (!m_tt)
        return;

    // TeamTalk keeps the list up to date by itself. It is only sent on when
    // asked for, because showing it takes people away from what they are doing.
    INT32 count = 0;
    TT_GetServerChannels(m_tt, nullptr, &count);
    QList<Channel> channels(std::max(count, 0));
    if (count > 0 && !TT_GetServerChannels(m_tt, channels.data(), &count))
        count = 0;
    channels.resize(std::min<qsizetype>(count, channels.size()));

    // Each channel is followed by the channels inside it
    QList<ChannelInfo> list;
    const auto addInside = [&](const auto& self, int parentId) -> void {
        for (const Channel& channel : std::as_const(channels)) {
            if (channel.nParentID != parentId || channel.nChannelID == parentId)
                continue;

            ChannelInfo info;
            info.id = QString::number(channel.nChannelID);
            info.name = channelName(channel.nChannelID);
            list.append(info);
            self(self, channel.nChannelID);
        }
    };
    addInside(addInside, 0);

    emit channelsEnumerated(list);
}

void BackendAdapter::joinChannel(const QString& channelId, const QString& password)
{
    joinChannel(channelId.toInt(), password);
}

void BackendAdapter::joinChannel(int channelId, const QString& password)
{
    if (!m_tt)
        return;

    Channel channel = {};
    if (!TT_GetChannel(m_tt, channelId, &channel)) {
        reportError(mapErrorCode(CMDERR_CHANNEL_NOT_FOUND));
        emit joinFailed();
        return;
    }

    if (channel.bPassword && password.isEmpty()) {
        emit channelPasswordRequired(QString::number(channelId));
        return;
    }

    log(QString("Joining channel %1").arg(channelId));
    m_joinCommand = std::max(0, TT_DoJoinChannelByID(m_tt, channelId, toText(password).c_str()));
    if (m_joinCommand == 0) {
        reportError(mapErrorCode(CMDERR_NOT_LOGGEDIN));
        emit joinFailed();
    }
}

QString BackendAdapter::channelPath(int channelId) const
{
    TTCHAR path[TT_STRLEN] = {};
    if (!m_tt || !TT_GetChannelPath(m_tt, channelId, path))
        return QString();
    return fromText(path);
}

int BackendAdapter::channelIdFromPath(const QString& path) const
{
    return m_tt ? TT_GetChannelIDFromPath(m_tt, toText(path).c_str()) : 0;
}

void BackendAdapter::rejoinChannel(const QString& path, const QString& password)
{
    joinChannel(channelIdFromPath(path), password);
}

void BackendAdapter::leaveChannel()
{
    if (!m_tt || currentChannelId() <= 0)
        return;

    log("Leaving channel");
    m_leaveCommand = std::max(0, TT_DoLeaveChannel(m_tt));
}

int BackendAdapter::currentChannelId() const
{
    return m_tt ? TT_GetMyChannelID(m_tt) : 0;
}

QString BackendAdapter::channelName(int channelId) const
{
    Channel channel = {};
    if (!m_tt || !TT_GetChannel(m_tt, channelId, &channel))
        return QString();
    if (channel.szName[0])
        return fromText(channel.szName);

    // The first channel has no name of its own, so use the server's
    const QString server = serverName();
    //: The channel that every server has, which all its other channels are in
    return server.isEmpty() ? tr("Main channel") : server;
}

QString BackendAdapter::serverName() const
{
    ServerProperties server = {};
    if (!m_tt || !TT_GetServerProperties(m_tt, &server))
        return QString();
    return fromText(server.szServerName);
}

bool BackendAdapter::channelNeedsPassword(int channelId) const
{
    Channel channel = {};
    return m_tt && TT_GetChannel(m_tt, channelId, &channel) && channel.bPassword;
}

ServerInfo BackendAdapter::currentServer() const
{
    ServerInfo server;
    if (!isLoggedIn())
        return server;
    server.name     = serverName();
    server.host     = m_login.host;
    server.tcpPort  = m_login.port;
    server.setRoute(m_login.route);
    server.username = m_login.username;
    server.password = m_login.password;
    if (const int channelId = currentChannelId(); channelId > 0)
        server.channel = channelPath(channelId);
    return server;
}

QList<ChannelUser> BackendAdapter::channelUsers() const
{
    QList<ChannelUser> users;
    const int channelId = currentChannelId();
    if (channelId <= 0)
        return users;

    for (const auto& user : m_users)
        if (user.channelId == channelId)
            users.append({user.userId, user.username, user.userId == selfUserId()});
    return users;
}

void BackendAdapter::sendChannelUsers()
{
    // Wait until everybody who was already there is known
    if (!m_joinedChannel)
        emit channelUsersChanged(channelUsers());
}

int BackendAdapter::selfUserId() const
{
    return m_tt ? TT_GetMyUserID(m_tt) : 0;
}

QString BackendAdapter::selfNickname() const
{
    return usernameForId(selfUserId());
}

void BackendAdapter::onUserJoined(const User& user)
{
    const QString name = nameOf(user);
    upsertUser(user.nUserID, name, user.nChannelID);

    if (user.nUserID == selfUserId()) {
        Channel channel = {};
        if (TT_GetChannel(m_tt, user.nChannelID, &channel))
            m_sound->enterChannel(channel);

        // If somebody moved us, there is no command to wait for
        m_joinedChannel = true;
        if (m_joinCommand == 0)
            onJoinFinished();
        return;
    }

    // AAC: restore per-user volume on join (keyed by username)
    if (m_aacFramework && m_aacFramework->accessibilityManager()) {
        const auto volumes = m_aacFramework->accessibilityManager()->allUserVolumes();
        if (volumes.contains(name))
            setUserVolume(user.nUserID, volumes.value(name));
    }

    // While we are joining, TeamTalk tells us who was already there
    if (user.nChannelID == currentChannelId() && m_joinCommand == 0) {
        sendChannelUsers();
        emit userJoinedAAC(name);
    }
}

void BackendAdapter::onJoinFinished()
{
    m_joinCommand = 0;
    if (!std::exchange(m_joinedChannel, false))
        return;

    const int channelId = currentChannelId();
    sendChannelUsers();
    emit channelEvent({ChannelEventType::Joined, channelId});
    emit channelJoined(QString::number(channelId));
    updateSelfVoice();
}

void BackendAdapter::onUserLeft(const User& user, int channelId)
{
    if (user.nUserID != selfUserId()) {
        // Still on the server, so private messages can still reach them
        upsertUser(user.nUserID, nameOf(user), 0);
        if (channelId == currentChannelId()) {
            sendChannelUsers();
            emit userLeftAAC(nameOf(user));
        }
        return;
    }

    upsertUser(user.nUserID, nameOf(user), 0);
    endChannelAudio(tr("Recording stopped, because you left the channel."));
    if (m_speaking)
        endSpeech(false);
    m_joinedChannel = false;
    sendChannelUsers();
    updateSelfVoice();

    // The connection ends next, and says why
    if (m_removedFromServer) {
        emit channelEvent({ChannelEventType::Left, channelId});
        return;
    }

    const QString reason = std::exchange(m_leaveReason, QString());

    // Joining another channel also leaves this one
    if (reason.isEmpty() && (m_leaveCommand > 0 || m_joinCommand > 0)) {
        if (m_leaveCommand > 0 && m_aacFramework && m_aacFramework->earcons())
            m_aacFramework->earcons()->channelLeave();

        emit channelEvent({ChannelEventType::Left, channelId});
        return;
    }

    emit channelForcedLeave(reason.isEmpty() ? tr("Channel closed") : reason);
}

void BackendAdapter::onKicked(bool fromChannel)
{
    // TeamTalk then tells us that we left
    m_removedFromServer = !fromChannel;
    m_leaveReason = fromChannel ? tr("You were removed from the channel.")
                                : tr("You were removed from the server.");
}

//
// ------------------------------------------------------------
// Voice
// ------------------------------------------------------------
//

void BackendAdapter::setTransmitMode(AACTransmitMode mode)
{
    if (!m_tt)
        return;

    // If leaving Auto‑Silence, ensure transmit is OFF
    if (m_mode == AACTransmitMode::AutoSilence &&
        mode != AACTransmitMode::AutoSilence)
    {
        setTransmitEnabled(false);
    }

    // What the microphone does after a message is decided below
    if (m_speaking) {
        m_microphoneAfter = mode != AACTransmitMode::TapToToggle;
        m_mode = mode;
        setTransmitEnabled(m_microphoneAfter);
        return;
    }

    m_mode = mode;

    // Voice activation and the other modes switch the microphone in different ways
    if (mode == AACTransmitMode::VoiceActivation)
        TT_EnableVoiceTransmission(m_tt, false);
    else
        TT_EnableVoiceActivation(m_tt, false);

    // Only Toggle transmit waits for you to turn the microphone on
    setTransmitEnabled(mode != AACTransmitMode::TapToToggle);
    updateSelfVoice();
}

bool BackendAdapter::transmitEnabled() const
{
    if (!m_tt)
        return false;
    if (m_speaking)
        return m_microphoneAfter;
    if (m_paused)
        return m_pausedOn;

    const UINT32 flag = m_mode == AACTransmitMode::VoiceActivation
        ? CLIENT_SNDINPUT_VOICEACTIVATED : CLIENT_TX_VOICE;
    return TT_GetFlags(m_tt) & flag;
}

void BackendAdapter::setTransmitEnabled(bool enabled)
{
    if (!m_tt)
        return;

    log(QString("Transmit %1").arg(enabled ? "ON" : "OFF"));

    // AAC feedback for transmit on/off
    if (m_aacFramework && m_aacFramework->earcons()) {
        if (enabled)
            m_aacFramework->earcons()->transmitOn();
        else
            m_aacFramework->earcons()->transmitOff();
    }

    emit transmitStateChanged(enabled);

    // The time limit starts again whenever the microphone is turned on
    if (m_mode == AACTransmitMode::AutoSilence) {
        m_autoSilenceElapsedMs = 0;
        if (enabled)
            m_autoSilenceTimer->start();
        else
            m_autoSilenceTimer->stop();
    }

    // Turning it on again would start a new voice stream each time
    if (transmitEnabled() == enabled)
        return;

    // A message is being spoken in its place. It changes when that has finished.
    if (m_speaking) {
        m_microphoneAfter = enabled;
        return;
    }

    if (!setMicrophone(enabled)) {
        log("Transmit could not be changed");
        emit transmitStateChanged(transmitEnabled());
        return;
    }

    updateSelfVoice();

    // TeamTalk does not say that nobody can hear you
    if (enabled && (m_microphoneFailed || !m_sound->microphoneOpen()))
        reportMicrophoneFailed();
}

bool BackendAdapter::pauseMicrophone(bool pause)
{
    if (!m_tt || pause == m_paused)
        return false;
    if (pause) {
        // A message that is being spoken turns the microphone back on by itself when it ends
        const bool on = !m_speaking && transmitEnabled();
        if (on)
            setMicrophone(false);
        m_paused = true;
        m_pausedOn = on;
        updateSelfVoice();
        return transmitEnabled();
    }
    m_paused = false;
    const bool on = std::exchange(m_pausedOn, false);
    if (on && !setMicrophone(true)) {
        emit transmitStateChanged(false);
        reportError(tr("The microphone could not be turned back on. Please turn it on again."));
        return false;
    }
    updateSelfVoice();
    return on;
}

bool BackendAdapter::setMicrophone(bool on)
{
    if (m_paused) {
        m_pausedOn = on;
        return true;
    }
    return m_mode == AACTransmitMode::VoiceActivation
        ? TT_EnableVoiceActivation(m_tt, on)
        : TT_EnableVoiceTransmission(m_tt, on);
}

//
// ------------------------------------------------------------
// Speaking a message into the channel
// ------------------------------------------------------------
//

bool BackendAdapter::canSpeakIntoChannel(QString* why) const
{
    if (currentChannelId() <= 0) {
        *why = tr("You are not in a channel.");
        return false;
    }
    UserAccount account = {};
    if (TT_GetMyUserAccount(m_tt, &account) && !(account.uUserRights & USERRIGHT_TRANSMIT_VOICE)) {
        *why = tr("You are not allowed to talk on this server.");
        return false;
    }
    return true;
}

bool BackendAdapter::speakIntoChannel(const QByteArray& pcm, int sampleRate, int channels, QString* why)
{
    if (!canSpeakIntoChannel(why))
        return false;
    if (pcm.isEmpty() || sampleRate <= 0 || channels <= 0) {
        *why = tr("This voice cannot be heard in the channel.");
        return false;
    }
    m_speech << Speech{pcm, sampleRate, channels};
    if (m_speaking)
        return true; // after the one before it

    // TeamTalk sends a message as our voice, and can't send the microphone at the same time
    m_microphoneAfter = transmitEnabled();
    if (m_microphoneAfter)
        setMicrophone(false);
    m_speaking = true;
    m_sound->setSpeaking(true);
    m_speechEnding = false;
    m_speechSent = 0;
    m_speechWaits = 0;
    ++m_speechStream;
    updateSelfVoice();
    m_speechTimer->start();
    sendSpeech();
    return true;
}

void BackendAdapter::sendSpeech()
{
    if (!m_speaking)
        return;

    // Everything has been given to TeamTalk, which has not finished speaking it yet
    if (m_speechEnding) {
        // Normally it says when it has. This is in case it never does.
        if (++m_speechWaits > 20 * 10)
            endSpeech(true);
        return;
    }

    while (!m_speech.isEmpty()) {
        const Speech& speech = m_speech.first();
        const qsizetype frame = speech.channels * qsizetype(sizeof(short));
        const qsizetype most = speech.sampleRate / 10 * frame;
        const qsizetype size = std::min(most, speech.pcm.size() - m_speechSent) / frame * frame;
        if (size <= 0) {
            m_speechSent = 0;
            const Speech before = m_speech.takeFirst();
            // Another kind of sound needs a stream of its own
            if (!m_speech.isEmpty() && (m_speech.first().sampleRate != before.sampleRate
                                        || m_speech.first().channels != before.channels))
                ++m_speechStream;
            continue;
        }

        AudioBlock block = {};
        block.nStreamID = m_speechStream;
        block.nSampleRate = speech.sampleRate;
        block.nChannels = speech.channels;
        block.lpRawAudio = const_cast<char*>(speech.pcm.constData() + m_speechSent);
        block.nSamples = INT32(size / frame);
        if (!TT_InsertAudioBlock(m_tt, &block)) {
            // Full for now, unless it goes on for ten seconds
            if (++m_speechWaits > 20 * 10)
                endSpeech(false);
            return;
        }
        m_speechWaits = 0;
        m_speechSent += size;
    }

    TT_InsertAudioBlock(m_tt, nullptr);
    m_speechEnding = true;
    m_speechWaits = 0;
}

void BackendAdapter::endSpeech(bool heard)
{
    if (!m_speaking)
        return;

    // Something else to say arrived while the last of it was being spoken
    if (heard && !m_speech.isEmpty()) {
        m_speechEnding = false;
        m_speechSent = 0;
        m_speechWaits = 0;
        ++m_speechStream;
        return;
    }

    m_speechTimer->stop();
    m_speech.clear();
    if (!m_speechEnding)
        TT_InsertAudioBlock(m_tt, nullptr);
    m_speaking = false;
    m_sound->setSpeaking(false);
    m_speechEnding = false;
    if (!heard)
        emit speechNotHeard();

    if (m_microphoneAfter) {
        // TeamTalk needs a moment before it takes the microphone again
        auto* retry = new QTimer(this);
        retry->setInterval(50);
        connect(retry, &QTimer::timeout, this, [this, retry, tries = 0]() mutable {
            // The person may have turned it off, or spoken again, in the meantime
            const bool wanted = m_microphoneAfter && !m_speaking;
            const bool on = wanted && setMicrophone(true);
            if (wanted && !on && ++tries < 60)
                return;
            retry->deleteLater();
            retry->stop();
            if (wanted && !on) {
                emit transmitStateChanged(false);
                reportError(tr("The microphone could not be turned back on. Please turn it on again."));
            }
            updateSelfVoice();
        });
        retry->start();
    }
    updateSelfVoice();
}

//
// ------------------------------------------------------------
// The sound of the channel, for the conversation recorder
// ------------------------------------------------------------
//

bool BackendAdapter::mayRecord(QString* why) const
{
    Channel channel = {};
    if (currentChannelId() <= 0 || !TT_GetChannel(m_tt, currentChannelId(), &channel)) {
        *why = tr("You are not in a channel, so there is nothing to record.");
        return false;
    }
    // Some accounts may record anywhere
    UserAccount account = {};
    const bool anywhere = TT_GetMyUserAccount(m_tt, &account) && (account.uUserRights & USERRIGHT_RECORD_VOICE);
    if ((channel.uChannelType & CHANNEL_NO_RECORDING) && !anywhere) {
        *why = tr("This channel does not allow recording.");
        return false;
    }
    return true;
}

bool BackendAdapter::startChannelAudio(QString* why)
{
    if (m_channelAudio)
        return true;
    if (!mayRecord(why))
        return false;

    // In stereo only if the channel is
    Channel channel = {};
    TT_GetChannel(m_tt, currentChannelId(), &channel);
    m_audioFormat = {};
    m_audioFormat.nAudioFmt = AFF_WAVE_FORMAT;
    m_audioFormat.nSampleRate = 48000;
    m_audioFormat.nChannels = channel.audiocodec.nCodec == OPUS_CODEC
        && channel.audiocodec.opus.nChannels == 2 ? 2 : 1;
    m_nextSample = 0;
    if (!TT_EnableAudioBlockEventEx(m_tt, TT_MUXED_USERID, STREAMTYPE_VOICE | STREAMTYPE_MEDIAFILE_AUDIO,
                                    &m_audioFormat, TRUE)) {
        *why = tr("The channel could not be recorded.");
        return false;
    }
    m_channelAudio = true;
    m_audioChannel = currentChannelId();
    return true;
}

void BackendAdapter::stopChannelAudio()
{
    if (!m_channelAudio)
        return;
    // The last of it is still waiting
    receiveChannelAudio(TT_MUXED_USERID, STREAMTYPE_VOICE | STREAMTYPE_MEDIAFILE_AUDIO);
    m_channelAudio = false;
    TT_EnableAudioBlockEventEx(m_tt, TT_MUXED_USERID, STREAMTYPE_VOICE | STREAMTYPE_MEDIAFILE_AUDIO,
                               &m_audioFormat, FALSE);
}

void BackendAdapter::endChannelAudio(const QString& reason)
{
    if (!m_channelAudio)
        return;
    stopChannelAudio();
    emit channelAudioEnded(reason);
}

// Somebody can forbid recording while it is going on
void BackendAdapter::checkChannelAudio()
{
    QString why;
    if (m_channelAudio && !mayRecord(&why))
        //: %1 is a sentence that says why
        endChannelAudio(tr("Recording stopped. %1").arg(why));
}

void BackendAdapter::receiveChannelAudio(int source, StreamTypes types)
{
    while (AudioBlock* block = TT_AcquireUserAudioBlock(m_tt, types, source)) {
        // PCM is 16-bit signed
        const int frame = block->nChannels * int(sizeof(short));
        QByteArray pcm(static_cast<const char*>(block->lpRawAudio), qsizetype(block->nSamples) * frame);
        const quint32 first = block->uSampleIndex;
        const quint32 after = first + quint32(block->nSamples);
        const bool ours = block->nSampleRate == m_audioFormat.nSampleRate
            && block->nChannels == m_audioFormat.nChannels;
        TT_ReleaseUserAudioBlock(m_tt, block);
        if (!m_channelAudio || !ours)
            continue;
        // If this computer was too busy to take some of it, a pause keeps the rest in its place
        const qint64 missed = qint64(first) - m_nextSample;
        if (missed > 0 && missed < 60LL * m_audioFormat.nSampleRate)
            pcm.prepend(QByteArray(missed * frame, '\0'));
        m_nextSample = after;
        emit channelAudio(pcm);
    }
}

//
// ------------------------------------------------------------
// Microphone and speakers
// ------------------------------------------------------------
//

QList<AACSoundDevice> BackendAdapter::microphones() const
{
    return m_sound->microphones();
}

QList<AACSoundDevice> BackendAdapter::speakers() const
{
    return m_sound->speakers();
}

void BackendAdapter::chooseSoundDevices(const QString& microphoneId, const QString& speakersId)
{
    m_sound->choose(microphoneId, speakersId);
    openSoundDevices();
}

void BackendAdapter::letGoOfSound()
{
    m_soundLetGo = true;
    m_soundTimer->stop();
    m_sound->close();
}

void BackendAdapter::takeSoundBack()
{
    if (std::exchange(m_soundLetGo, false))
        openSoundDevices();
}

void BackendAdapter::openSoundAgain()
{
    m_soundTimer->start();
}

bool BackendAdapter::turnMicrophoneOffQuietly()
{
    if (!m_tt || !transmitEnabled())
        return false;
    m_autoSilenceTimer->stop();
    if (m_speaking) // otherwise it would come back after the message
        m_microphoneAfter = false;
    else
        setMicrophone(false);
    emit transmitStateChanged(false);
    updateSelfVoice();
    return true;
}

void BackendAdapter::setAACFramework(AACFramework* fw)
{
    m_aacFramework = fw;
    if (fw && fw->accessibilityManager())
        setListeningVolume(fw->accessibilityManager()->globalListeningVolume());
}

void BackendAdapter::setListeningVolume(int percent)
{
    m_listeningVolume = std::clamp(percent, 0, 100);
    if (m_tt)
        TT_SetSoundOutputVolume(m_tt, refVolume(m_listeningVolume));
}

void BackendAdapter::setUserVolume(int userId, int percent)
{
    if (m_tt)
        TT_SetUserVolume(m_tt, userId, STREAMTYPE_VOICE, refVolume(percent));
}

void BackendAdapter::openSoundDevices()
{
    if (!m_tt || m_soundLetGo)
        return;

    m_soundTimer->stop();
    m_microphoneFailed = false;
    m_speakersFailed = false;
    m_sound->open();
    setListeningVolume(m_listeningVolume);
    log(QString("Microphone: %1. Speakers: %2")
        .arg(m_sound->microphoneName(), m_sound->speakersName()));

    if (!m_sound->microphoneOpen())
        reportMicrophoneFailed();
    if (!m_sound->speakersOpen())
        reportSpeakersFailed();
    if (m_sound->microphoneOpen() && m_sound->speakersOpen()) {
        const QString message = tr("Using microphone %1 and speakers %2")
            .arg(m_sound->microphoneName(), m_sound->speakersName());

        // Only worth hearing after hearing that something was wrong
        if (std::exchange(m_soundProblemSpoken, false))
            speakProblem(message);
        emit audioDeviceEvent({AudioDeviceEventType::Ready, message});
    }
}

void BackendAdapter::onSoundDeviceFailed(int error)
{
    if (error != INTERR_SNDINPUT_FAILURE && error != INTERR_SNDOUTPUT_FAILURE)
        return;

    if (m_sound->giveUpEchoRemoval()) {
        log("Echo removal does not work with these sound devices");
        openSoundDevices();
    }
    else if (error == INTERR_SNDINPUT_FAILURE)
        reportMicrophoneFailed();
    else
        reportSpeakersFailed();
}

void BackendAdapter::reportMicrophoneFailed()
{
    log("Microphone is not working");
    m_microphoneFailed = true;
    m_soundProblemSpoken = true;
    const QString message = tr("Your microphone is not working, so nobody can hear you.");
    speakProblem(message);
    emit audioDeviceEvent({AudioDeviceEventType::MicrophoneFailed, message});
}

void BackendAdapter::reportSpeakersFailed()
{
    // TeamTalk reports it again for every user in the channel
    if (m_speakersFailed)
        return;

    log("Speakers are not working");
    m_speakersFailed = true;
    m_soundProblemSpoken = true;
    const QString message = tr("Your speakers are not working, so you cannot hear anybody.");
    speakProblem(message);
    emit audioDeviceEvent({AudioDeviceEventType::SpeakersFailed, message});
}

void BackendAdapter::onAutoSilenceTick()
{
    if (!m_tt)
        return;

    if (m_mode != AACTransmitMode::AutoSilence)
        return;

    m_autoSilenceElapsedMs += m_autoSilenceTimer->interval();

    if (m_autoSilenceElapsedMs >= AutoSilenceTimeoutMs) {
        log("Auto‑silence timeout reached, stopping transmit");
        setTransmitEnabled(false);
    }
}

void BackendAdapter::resetAutoSilence()
{
    if (!m_tt)
        return;

    if (m_mode != AACTransmitMode::AutoSilence)
        return;

    // In Auto‑Silence, we assume the user is still in a “speaking session”.
    // Ensure transmit is ON while they are active.
    setTransmitEnabled(true);
}

void BackendAdapter::endAutoSilenceSession()
{
    if (!m_tt)
        return;

    if (m_mode != AACTransmitMode::AutoSilence)
        return;

    log("Auto‑silence session ended explicitly");
    setTransmitEnabled(false);
}

//
// ------------------------------------------------------------
// Text messaging
// ------------------------------------------------------------
//

bool BackendAdapter::sendChannelMessage(const AACMessage& aac)
{
    if (!m_tt)
        return false;

    AACMessage msg = aac;
    msg.isPrivate = false;
    if (msg.channelId == 0)
        msg.channelId = TT_GetMyChannelID(m_tt);

    return sendWholeMessage(msg);
}

bool BackendAdapter::sendPrivateMessage(const AACMessage& aac)
{
    if (!m_tt)
        return false;

    AACMessage msg = aac;
    msg.isPrivate = true;

    // Fallback: resolve by username if ID is not set
    if (msg.toUserId == 0 && !msg.toUsername.isEmpty())
        msg.toUserId = resolveUserId(msg.toUsername);

    // Never to somebody else, if the person has gone
    if (msg.toUserId == 0 || usernameForId(msg.toUserId).isEmpty())
        return false;

    return sendWholeMessage(msg);
}

bool BackendAdapter::sendWholeMessage(const AACMessage& msg)
{
    const TextMessage to = AACMessageCodec::address(msg);
    const int command = TT_DoWholeTextMessage(m_tt, &to, AACMessageCodec::encodeText(msg.text).c_str());
    if (command <= 0)
        return false;

    m_messagesOnTheWay.append({command, msg});
    return true;
}

bool BackendAdapter::takeMessageOnTheWay(int command, AACMessage* msg)
{
    for (int i = 0; i < m_messagesOnTheWay.size(); ++i) {
        if (m_messagesOnTheWay.at(i).first == command) {
            *msg = m_messagesOnTheWay.takeAt(i).second;
            return true;
        }
    }
    return false;
}

void BackendAdapter::giveBackMessagesOnTheWay()
{
    const auto messages = std::exchange(m_messagesOnTheWay, {});
    for (const auto& message : messages) {
        AACMessage msg = message.second;
        msg.toUserId = 0; // ids mean nothing to the next connection
        emit messageNotSent(msg);
    }
}

void BackendAdapter::receiveMessages()
{
    INT64 length = 0;
    while (TT_GetWholeTextMessage(m_tt, nullptr, nullptr, &length)) {
        AACMessageCodec::Text text(size_t(length), 0);
        TextMessage from = {};
        if (!TT_GetWholeTextMessage(m_tt, &from, text.data(), &length))
            break;
        text.resize(size_t(length) - 1);
        emit aacMessageReceived(
            AACMessageCodec::decode(from, text, usernameForId(from.nFromUserID)));
    }
}

//
// ------------------------------------------------------------
// Event pump
// ------------------------------------------------------------
//

void BackendAdapter::processEvents()
{
    if (!m_tt)
        return;

    TTMessage msg = {};
    INT32 wait = 0;
    while (TT_GetMessage(m_tt, &msg, &wait)) {

        switch (msg.nClientEvent) {

        // --------------------------------------------------------
        // Connecting and logging in
        // --------------------------------------------------------
        case CLIENTEVENT_CON_SUCCESS:
        {
            QString nickname;
            if (m_aacFramework && m_aacFramework->accessibilityManager())
                nickname = m_aacFramework->accessibilityManager()->userProfile().nickname;

            m_loginCommand = TT_DoLoginEx(m_tt, toText(nickname).c_str(),
                                          toText(m_login.username).c_str(),
                                          toText(m_login.password).c_str(),
                                          toText(QCoreApplication::applicationName()).c_str());
            if (m_loginCommand <= 0)
                connectionFailed(tr("Could not log in to the server."));
            break;
        }

        case CLIENTEVENT_CON_FAILED:
            onConnectFailed();
            break;

        case CLIENTEVENT_CON_CRYPT_ERROR:
            // CLIENTEVENT_CON_FAILED always comes next, so that they are only told once
            m_secureError = msg.clienterrormsg.nErrorNo;
            break;

        case CLIENTEVENT_CON_LOST:
            if (m_loginCommand > 0)
                connectionFailed(tr("The server closed the connection."));
            else
                connectionEnded(m_removedFromServer ? m_leaveReason
                                                    : tr("The connection to the server was lost."));
            break;

        case CLIENTEVENT_CMD_MYSELF_LOGGEDOUT:
            connectionEnded(m_removedFromServer ? m_leaveReason
                                                : tr("You were logged out of the server."), true);
            break;

        case CLIENTEVENT_CMD_MYSELF_KICKED:
            onKicked(msg.nSource > 0);
            break;

        // --------------------------------------------------------
        // Answers to commands
        // --------------------------------------------------------
        case CLIENTEVENT_CMD_SUCCESS:
        {
            AACMessage sent;
            takeMessageOnTheWay(msg.nSource, &sent);

            // The server sends the channels before it answers the login
            if (msg.nSource == m_loginCommand)
                onLoggedIn();
            else if (msg.nSource == m_joinCommand)
                onJoinFinished();
            else if (msg.nSource == m_leaveCommand)
                m_leaveCommand = 0;
            break;
        }

        case CLIENTEVENT_CMD_ERROR:
            onCommandFailed(msg.nSource, msg.clienterrormsg);
            break;

        // --------------------------------------------------------
        // Users
        // --------------------------------------------------------
        case CLIENTEVENT_CMD_USER_LOGGEDIN:
            upsertUser(msg.user.nUserID, nameOf(msg.user), msg.user.nChannelID);
            break;

        case CLIENTEVENT_CMD_USER_UPDATE:
        {
            const bool renamed = usernameForId(msg.user.nUserID) != nameOf(msg.user);
            upsertUser(msg.user.nUserID, nameOf(msg.user), msg.user.nChannelID);
            if (renamed && msg.user.nChannelID > 0 && msg.user.nChannelID == currentChannelId())
                sendChannelUsers();
            break;
        }

        case CLIENTEVENT_CMD_USER_LOGGEDOUT:
            removeUser(msg.user.nUserID);
            break;

        case CLIENTEVENT_CMD_USER_JOINED:
            onUserJoined(msg.user);
            break;

        case CLIENTEVENT_CMD_USER_LEFT:
            onUserLeft(msg.user, msg.nSource);
            break;

        // --------------------------------------------------------
        // Voice
        // --------------------------------------------------------
        case CLIENTEVENT_USER_STATECHANGE:
            onUserStateChanged(msg.user);
            break;

        case CLIENTEVENT_VOICE_ACTIVATION:
            updateSelfVoice();
            break;

        case CLIENTEVENT_USER_AUDIOBLOCK:
            receiveChannelAudio(msg.nSource, msg.nStreamType);
            break;

        case CLIENTEVENT_AUDIOINPUT:
            // Nothing left and nothing sent is how TeamTalk says that it has finished
            if (m_speechEnding && msg.audioinputprogress.nStreamID == m_speechStream
                && msg.audioinputprogress.uQueueMSec == 0 && msg.audioinputprogress.uElapsedMSec == 0)
                endSpeech(true);
            break;

        case CLIENTEVENT_CMD_CHANNEL_UPDATE:
            if (msg.channel.nChannelID == currentChannelId())
                checkChannelAudio();
            break;

        // --------------------------------------------------------
        // Text messages (channel + private)
        // --------------------------------------------------------
        case CLIENTEVENT_CMD_USER_WHOLETEXTMSG:
            receiveMessages();
            break;

        // --------------------------------------------------------
        // Microphone and speakers
        // --------------------------------------------------------
        case CLIENTEVENT_INTERNAL_ERROR:
            onSoundDeviceFailed(msg.clienterrormsg.nErrorNo);
            break;

        case CLIENTEVENT_SOUNDDEVICE_ADDED:
        case CLIENTEVENT_SOUNDDEVICE_REMOVED:
        case CLIENTEVENT_SOUNDDEVICE_UNPLUGGED:
        case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_INPUT:
        case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_OUTPUT:
        case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_INPUT_COMDEVICE:
        case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_OUTPUT_COMDEVICE:
            if (m_sound->mustReopen(msg))
                m_soundTimer->start();
            break;

        default:
            break;
        }
    }
    // TeamTalk drops events when too many are waiting, but it keeps the messages
    receiveMessages();

    // Last, so that an answer which has just arrived still counts
    if (m_answerBy.hasExpired())
        onServerSilent();
}

void BackendAdapter::onCommandFailed(int command, const ClientErrorMsg& error)
{
    const QString reason = mapErrorCode(error.nErrorNo, fromText(error.szErrorMsg));
    log(QString("Error: %1").arg(reason));

    AACMessage refused;
    if (takeMessageOnTheWay(command, &refused)) {
        // Whoever shows the message again also says that it was not sent
        emit backendError({reason});
        emit messageNotSent(refused);
        return;
    }

    if (command > 0 && command == m_loginCommand) {
        // A wrong password stays wrong, and the server could ban somebody who keeps trying it.
        // A full server, or one that has not noticed yet that we were gone, lets us in later.
        connectionFailed(reason, error.nErrorNo == CMDERR_MAX_SERVER_USERS_EXCEEDED
                                     || error.nErrorNo == CMDERR_MAX_LOGINS_PER_IPADDRESS_EXCEEDED
                                     || error.nErrorNo == CMDERR_ALREADY_LOGGEDIN);
        return;
    }

    const bool joining = command > 0 && command == m_joinCommand;
    if (joining)
        m_joinCommand = 0;
    else if (command == m_leaveCommand)
        m_leaveCommand = 0;
    reportError(reason);
    if (joining)
        emit joinFailed();
}

void BackendAdapter::onUserStateChanged(const User& user)
{
    upsertUser(user.nUserID, nameOf(user), user.nChannelID);

    OtherUserVoiceEvent event;
    event.userId   = user.nUserID;
    event.username = nameOf(user);
    event.state    = (user.uUserState & USERSTATE_VOICE)
        ? OtherUserVoiceState::Speaking
        : OtherUserVoiceState::Silent;
    emit otherUserVoiceEvent(event);
}

// TeamTalk has no event for our own voice
void BackendAdapter::updateSelfVoice()
{
    const UINT32 flags = TT_GetFlags(m_tt);
    const bool activated = (flags & CLIENT_SNDINPUT_VOICEACTIVATED) && (flags & CLIENT_SNDINPUT_VOICEACTIVE);
    const bool talking = currentChannelId() > 0 && ((flags & CLIENT_TX_VOICE) || activated || m_speaking);
    if (talking == m_selfTalking)
        return;

    m_selfTalking = talking;
    emit selfVoiceEvent({talking ? SelfVoiceState::Transmitting : SelfVoiceState::Silent});
}

//
// ------------------------------------------------------------
// Helpers
// ------------------------------------------------------------
//

void BackendAdapter::reportError(const QString& message)
{
    log(message);
    emit backendError({message, true});
    speakProblem(message);
}

// Spoken in fatigue mode too, only more softly. Otherwise nobody would know
// why nothing happens.
void BackendAdapter::speakProblem(const QString& message)
{
    if (m_aacFramework && m_aacFramework->speechEngine())
        m_aacFramework->speechEngine()->speakNotification(message, SpeechPriority::Critical);
}

QString BackendAdapter::mapErrorCode(int code, const QString& raw)
{
    switch (code) {

    case CMDERR_INVALID_USERNAME:
        return tr("Incorrect username.");

    case CMDERR_INVALID_ACCOUNT:
        // The server does not say which one
        return tr("Incorrect username or password.");

    case CMDERR_INCORRECT_CHANNEL_PASSWORD:
        return tr("Incorrect password.");

    case CMDERR_MAX_SERVER_USERS_EXCEEDED:
        return tr("The server is full. Try again later.");

    case CMDERR_SERVER_BANNED:
        return tr("You are banned from this server.");

    case CMDERR_NOT_LOGGEDIN:
        return tr("You are not connected to the server.");

    case CMDERR_NOT_AUTHORIZED:
        return tr("You are not allowed to do that.");

    case CMDERR_CHANNEL_NOT_FOUND:
        return tr("The channel no longer exists.");

    case CMDERR_ALREADY_IN_CHANNEL:
        return tr("You are already in this channel.");

    case CMDERR_MAX_CHANNEL_USERS_EXCEEDED:
        return tr("The channel is full.");

    case CMDERR_CHANNEL_BANNED:
        return tr("You are banned from this channel.");

    default:
        return raw.isEmpty()
            ? tr("An unknown error occurred.")
            : raw;
    }
}

void BackendAdapter::log(const QString& message)
{
    QFile f("backend.log");
    if (f.open(QIODevice::Append | QIODevice::Text)) {
        QTextStream out(&f);
        out << QDateTime::currentDateTime().toString(Qt::ISODate)
            << " - " << message << "\n";
    }
}

int BackendAdapter::findUserIndex(int userId) const
{
    for (int i = 0; i < m_users.size(); ++i) {
        if (m_users[i].userId == userId)
            return i;
    }
    return -1;
}

int BackendAdapter::findUserIndexByName(const QString& name) const
{
    for (int i = 0; i < m_users.size(); ++i) {
        if (m_users[i].username == name)
            return i;
    }
    return -1;
}

QString BackendAdapter::nameOf(const User& user) const
{
    const QString nickname = fromText(user.szNickname);
    //: Somebody with no nickname. %1 is their number.
    return nickname.isEmpty() ? tr("User %1").arg(user.nUserID) : nickname;
}

QString BackendAdapter::usernameForId(int userId) const
{
    int idx = findUserIndex(userId);
    if (idx >= 0)
        return m_users[idx].username;

    // Fallback: ask TT directly if our table is stale
    User user = {};
    if (m_tt && TT_GetUser(m_tt, userId, &user))
        return nameOf(user);

    return QString();
}

void BackendAdapter::upsertUser(int userId, const QString& username, int channelId)
{
    int idx = findUserIndex(userId);
    if (idx >= 0) {
        m_users[idx].username = username;
        m_users[idx].channelId = channelId;
    } else {
        UserInfo info;
        info.userId   = userId;
        info.username = username;
        info.channelId = channelId;
        m_users.append(info);
    }
}

void BackendAdapter::removeUser(int userId)
{
    int idx = findUserIndex(userId);
    if (idx >= 0)
        m_users.removeAt(idx);
}

int BackendAdapter::resolveUserId(const QString& username) const
{
    // If two people have the name, nobody can tell which one is meant
    int found = 0;
    for (const auto& user : m_users) {
        if (user.username != username || user.userId == selfUserId())
            continue;
        if (found != 0)
            return 0;
        found = user.userId;
    }
    return found;
}

int BackendAdapter::refVolume(int percent) const
{
    // People hear loudness on a curve, so every step has to sound the same size.
    // The curve is the one that the other TeamTalk apps use: 50% is TeamTalk's normal volume.
    if (percent <= 0)
        return 0;
    return int(82.832 * std::exp(0.0508 * std::min(percent, 100)) - 50);
}
