#pragma once

#include <QString>
#include <QList>

// ------------------------------------------------------------
// Connection state
// ------------------------------------------------------------
enum class ConnectionState {
    Connecting,
    Connected,      // logged in, so the channels are known
    Disconnected,
    Error           // could not connect or log in
};

// ------------------------------------------------------------
// Channel info
// ------------------------------------------------------------
#include "aac/channelinfo.h"

// ------------------------------------------------------------
// Somebody in the channel we are in
// ------------------------------------------------------------
struct ChannelUser {
    int id = 0;
    QString name;
    bool isSelf = false;
};

// ------------------------------------------------------------
// Channel events
// ------------------------------------------------------------
enum class ChannelEventType {
    Joined,
    Left
};

struct ChannelEvent {
    ChannelEventType type;
    int channelId;
};

// ------------------------------------------------------------
// Error events
// ------------------------------------------------------------
struct ErrorEvent {
    QString message;
    bool said = false; // out loud, so nobody else has to
};

// ------------------------------------------------------------
// Microphone and speakers
// ------------------------------------------------------------
enum class AudioDeviceEventType {
    Ready,
    MicrophoneFailed,
    SpeakersFailed
};

struct AudioDeviceEvent {
    AudioDeviceEventType type;
    QString message;    // for the user
};

// ------------------------------------------------------------
// Self voice state
// ------------------------------------------------------------
enum class SelfVoiceState {
    Silent,
    Transmitting
};

struct SelfVoiceEvent {
    SelfVoiceState state;
};

// ------------------------------------------------------------
// Other users' voice state
// ------------------------------------------------------------
enum class OtherUserVoiceState {
    Silent,
    Speaking
};

struct OtherUserVoiceEvent {
    int userId;
    QString username;
    OtherUserVoiceState state;
};
