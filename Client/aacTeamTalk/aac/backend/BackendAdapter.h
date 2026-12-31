#pragma once

#include <QObject>
#include <QFile>
#include <QDateTime>
#include <QTimer>
#include <QDeadlineTimer>
#include <QString>
#include <QList>

#include <memory>

#include "aac/models/AACMessage.h"
#include "aac/models/serverinfo.h"
#include "aac/models/serverroute.h"
#include "AACSoundDevices.h"
#include "BackendEvents.h"
#include "AACTeamTalk.h"
#include "AACFramework.h"   // Needed for feedback + accessibility

class BackendAdapter : public QObject {
    Q_OBJECT

public:
    using ConnectionState = ::ConnectionState;

    explicit BackendAdapter(QObject* parent = nullptr);
    ~BackendAdapter() override;

    // Connection
    void connectToServer(const QString& host, int port,
                         const QString& username = QString(),
                         const QString& password = QString(),
                         const ServerRoute& route = ServerRoute());
    // The last server which let us in, not one that was only tried
    void reconnectLastServer();
    // The same, for StateMachine. What goes wrong is only said if trying again cannot help.
    void reconnectQuietly();
    // True if the connection was lost by accident, and the person wants it back. Not after
    // they disconnected, were removed, or were refused.
    bool shouldReconnect() const;
    // The same, whether or not reconnecting by itself is turned on
    bool lostByAccident() const { return m_worthRetrying; }
    // True if the server they are connecting to is the last one which let them in
    bool isLastServer() const;
    bool isLoggedIn() const;
    // True if they are on this server now, with this login. An empty username is a login too.
    bool isLoggedInTo(const QString& host, int port, const QString& username) const;
    void disconnectFromServer();
    void shutdown();

    // Channel operations
    void refreshChannels();
    void joinChannel(int channelId, const QString& password = QString());
    void joinChannel(const QString& channelId, const QString& password = QString());
    // Its place on the server. The ids can change when the server starts again.
    QString channelPath(int channelId) const;
    int channelIdFromPath(const QString& path) const; // 0 if it is not there
    void rejoinChannel(const QString& path, const QString& password = QString());
    void leaveChannel();
    int currentChannelId() const;
    QString channelName(int channelId) const;
    QString serverName() const; // empty if it has none
    bool channelNeedsPassword(int channelId) const;
    // The server they are logged in to, with their login and the channel they are in.
    // Not valid if they are not logged in.
    ServerInfo currentServer() const;

    // Users
    int selfUserId() const;
    QString selfNickname() const;
    // Everybody in the channel we are in, ourselves included
    QList<ChannelUser> channelUsers() const;
    QString currentUsername() const { return selfNickname(); }
    QString usernameForId(int userId) const;
    int userIdForName(const QString& username) const { return resolveUserId(username); }

    TTInstance* ttInstance() const { return m_tt; }

    // Voice
    enum class AACTransmitMode {
        TapToToggle,
        Continuous,
        VoiceActivation,
        AutoSilence
    };

    void setTransmitMode(AACTransmitMode mode);
    AACTransmitMode transmitMode() const { return m_mode; }
    // The microphone, in every mode. With voice activation, on means that it listens for your voice.
    void setTransmitEnabled(bool enabled);
    bool transmitEnabled() const;
    // Nothing goes out while it is paused. Turning the microphone on or off then counts for when
    // the pause ends. True if it was on, or comes back on.
    bool pauseMicrophone(bool pause);

    // Auto‑silence helpers
    void resetAutoSilence();        // called on speech / activity
    void endAutoSilenceSession();   // called on Done / Clear

    // Microphone and speakers. An empty id means the computer's default device.
    QList<AACSoundDevice> microphones() const;
    QList<AACSoundDevice> speakers() const;
    void chooseSoundDevices(const QString& microphoneId, const QString& speakersId);
    // For AACBackgroundSound. Another app or a phone call may need them, and they stay closed
    // until they are taken back.
    void letGoOfSound();
    void takeSoundBack();
    void openSoundAgain(); // the device they were using has gone
    // Without a sound of its own, and nothing is said. True if it was on.
    bool turnMicrophoneOffQuietly();

    // Speaks a message to everybody in the channel, in place of the microphone. The microphone
    // comes back by itself afterwards. False if nobody would hear it, and then "why" says so.
    bool speakIntoChannel(const QByteArray& pcm, int sampleRate, int channels, QString* why);
    bool canSpeakIntoChannel(QString* why) const;
    bool isSpeakingIntoChannel() const { return m_speaking; }

    // Everybody in the channel mixed into one sound, ourselves included, with the pauses.
    // It comes through channelAudio. False if this channel does not allow recording.
    bool startChannelAudio(QString* why);
    void stopChannelAudio();
    int channelAudioRate() const { return m_audioFormat.nSampleRate; }
    int channelAudioChannels() const { return m_audioFormat.nChannels; }

    // Volume, in percent. 50 is TeamTalk's own volume.
    int listeningVolume() const { return m_listeningVolume; }
    void setListeningVolume(int percent);
    void setUserVolume(int userId, int percent);

    // Text messaging
    // A message has no length limit and is never cut. False means it could not
    // be sent at all. If it fails later, messageNotSent gives it back.
    bool sendChannelMessage(const AACMessage& msg);
    bool sendPrivateMessage(const AACMessage& msg);

    // Event pump
    void processEvents();

    // AACFramework wiring
    void setAACFramework(AACFramework* fw);

signals:
    // Backend → StateMachine
    void transmitStateChanged(bool enabled);
    void channelsEnumerated(const QList<ChannelInfo>& channels);
    void connectionStateChanged(ConnectionState state);
    void channelEvent(const ChannelEvent& event);
    void backendError(const ErrorEvent& error);
    void channelForcedLeave(const QString& reason);
    void channelJoined(const QString& channelId);
    void channelPasswordRequired(const QString& channelId);
    void joinFailed(); // backendError has just said why
    // Sent before channelJoined, and whenever somebody comes, goes or changes their name
    void channelUsersChanged(const QList<ChannelUser>& users);
    // Somebody else, in the channel we are in
    void userJoinedAAC(const QString& username);
    void userLeftAAC(const QString& username);
    void selfVoiceEvent(const SelfVoiceEvent& event);
    void otherUserVoiceEvent(const OtherUserVoiceEvent& event);
    void audioDeviceEvent(const AudioDeviceEvent& event);

    // AAC text message event (channel + private)
    void aacMessageReceived(const AACMessage& msg);
    // The server refused the message, or the connection was lost before it answered
    void messageNotSent(const AACMessage& msg);
    void channelAudio(const QByteArray& pcm);
    // It stopped by itself, such as when we left the channel
    void channelAudioEnded(const QString& reason);
    // Part of a spoken message could not be sent
    void speechNotHeard();

private:
    // TeamTalk instance
    TTInstance* m_tt = nullptr;

    // Microphone and speakers
    std::unique_ptr<AACSoundDevices> m_sound;
    QTimer* m_soundTimer = nullptr;
    bool m_microphoneFailed = false;
    bool m_speakersFailed = false;
    bool m_soundProblemSpoken = false;
    bool m_soundLetGo = false;
    int m_listeningVolume = AACAccessibilityManager::NormalVolume;

    // Transmit mode
    AACTransmitMode m_mode = AACTransmitMode::TapToToggle;

    // The sound of the channel, for the conversation recorder
    AudioFormat m_audioFormat = {};
    bool m_channelAudio = false;
    int m_audioChannel = 0;
    quint32 m_nextSample = 0;
    bool mayRecord(QString* why) const;
    void receiveChannelAudio(int source, StreamTypes types);
    void checkChannelAudio();
    void endChannelAudio(const QString& reason);

    // Messages being spoken into the channel
    struct Speech {
        QByteArray pcm;
        int sampleRate = 0;
        int channels = 0;
    };
    QList<Speech> m_speech;
    qsizetype m_speechSent = 0;
    int m_speechStream = 0;
    bool m_speaking = false;
    bool m_speechEnding = false;
    int m_speechWaits = 0;
    bool m_microphoneAfter = false; // whether it was on before the message
    QTimer* m_speechTimer = nullptr;
    void sendSpeech();
    void endSpeech(bool heard);
    bool setMicrophone(bool on);
    bool m_paused = false;
    bool m_pausedOn = false; // whether it is on after the pause

    // Auto‑silence state
    QTimer* m_autoSilenceTimer = nullptr;
    int m_autoSilenceElapsedMs = 0;
    static constexpr int AutoSilenceTimeoutMs = 300000; // 5 minutes

    // Connection info
    struct Login {
        QString host;
        int     port = 0;
        QString username;
        QString password;
        ServerRoute route;
    };
    Login m_login;          // the server being used or tried
    bool m_connectionLost = false;
    bool m_worthRetrying = false;
    bool m_quietly = false;
    // For connecting and logging in. Windows needs 21 seconds to give up on an address that
    // is not there, and a server can have more than one.
    static constexpr int ServerAnswerTimeoutMs = 30000;
    QDeadlineTimer m_answerBy{QDeadlineTimer::Forever}; // Forever: not waiting for a server
    int m_secureError = 0;  // why encryption failed, until TeamTalk says that connecting did
    void startConnecting(const Login& login);
    // Before connecting to an encrypted server. False if its certificates cannot be used.
    bool prepareEncryption(const ServerCertificates& certificates);
    Login lastLogin() const; // without a host if there is none

    // Commands the server has not answered yet, by TeamTalk command
    int m_loginCommand = 0;
    int m_joinCommand = 0;
    bool m_joinedChannel = false;   // but the server is still saying who is there
    int m_leaveCommand = 0;
    QString m_leaveReason;
    bool m_removedFromServer = false;
    bool m_selfTalking = false;

    // User tracking
    struct UserInfo {
        int userId = 0;
        QString username;
        int channelId = 0;
    };
    QList<UserInfo> m_users;

    // AAC framework (for feedback + accessibility)
    AACFramework* m_aacFramework = nullptr;

    // Messages the server has not answered yet, by TeamTalk command
    QList<QPair<int, AACMessage>> m_messagesOnTheWay;

    // Helpers
    bool sendWholeMessage(const AACMessage& msg);
    bool takeMessageOnTheWay(int command, AACMessage* msg);
    void giveBackMessagesOnTheWay();
    void receiveMessages();
    void openSoundDevices();
    void onSoundDeviceFailed(int error);
    void reportMicrophoneFailed();
    void reportSpeakersFailed();
    void onLoggedIn();
    void onCommandFailed(int command, const ClientErrorMsg& error);
    void onKicked(bool fromChannel);
    void onUserJoined(const User& user);
    void onJoinFinished();
    void sendChannelUsers();
    void onUserLeft(const User& user, int channelId);
    void onUserStateChanged(const User& user);
    void connectionFailed(const QString& reason, bool worthRetrying = true);
    void onConnectFailed();
    void onServerSilent();
    void connectionEnded(const QString& reason, bool loggedOut = false);
    void forgetServer();
    void updateSelfVoice();
    void reportError(const QString& message);
    void speakProblem(const QString& message);
    QString nameOf(const User& user) const;
    QString mapErrorCode(int code, const QString& raw = QString());
    void log(const QString& message);

    int findUserIndex(int userId) const;
    int findUserIndexByName(const QString& name) const;
    int resolveUserId(const QString& username) const;   // REQUIRED for username-based private messaging
    void upsertUser(int userId, const QString& username, int channelId);
    void removeUser(int userId);

    int refVolume(int percent) const; // convert 0–100% to TT volume

private slots:
    void onAutoSilenceTick();
};
