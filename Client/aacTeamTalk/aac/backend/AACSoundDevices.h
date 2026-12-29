#pragma once

#include <QList>
#include <QString>

#include "AACTeamTalk.h"

struct AACSoundDevice {
    QString id;     // stays the same when other devices come and go
    QString name;
};

// Opens the microphone and speakers for TeamTalk.
//
// Nobody has to choose anything: without a choice the computer's own default
// devices are used, and also while a chosen device is missing. Echo and noise
// removal are automatic, so they have no settings either.
class AACSoundDevices {
public:
    explicit AACSoundDevices(TTInstance* tt);

    // The devices which can be chosen
    QList<AACSoundDevice> microphones() const;
    QList<AACSoundDevice> speakers() const;

    // Remembered until changed. An empty id means the computer's default device.
    // Takes effect the next time the devices are opened.
    void choose(const QString& microphoneId, const QString& speakersId);

    // Opens the devices again if they are already open
    void open();
    void close();

    bool microphoneOpen() const;
    bool speakersOpen() const;
    QString microphoneName() const { return nameOf(m_microphone); }
    QString speakersName() const { return nameOf(m_speakers); }

    // Music would be damaged by echo and noise removal
    void enterChannel(const Channel& channel);

    // True while a message is spoken into the channel instead of the microphone
    void setSpeaking(bool speaking);

    // Whether the devices must be opened again because of this event
    bool mustReopen(const TTMessage& event) const;

    // Echo removal needs the microphone and speakers to work as a pair, and some
    // only turn out not to when a channel is joined. True if it was in use, and
    // the devices should be opened again without it.
    bool giveUpEchoRemoval();

private:
    QList<SoundDevice> available() const;
    QList<AACSoundDevice> choices(bool input) const;
    QList<SoundDevice> inOrderOfPreference(const QList<SoundDevice>& devices, bool input) const;
    void removeEchoAndNoise();

    static QString idOf(const SoundDevice& device);
    static QString nameOf(const SoundDevice& device);

    TTInstance* m_tt = nullptr;
    SoundDevice m_microphone = {};
    SoundDevice m_speakers = {};
    QString m_chosenMicrophone;
    QString m_chosenSpeakers;
    bool m_echoRemovalWorks = true;
    bool m_music = false;
    AudioConfig m_channelVolume = {};
    bool m_speaking = false;
};
