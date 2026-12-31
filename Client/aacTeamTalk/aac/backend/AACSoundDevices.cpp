#include "AACSoundDevices.h"

#include <QSettings>

#include <algorithm>
#include <iterator>

namespace {

const QString MicrophoneKey = QStringLiteral("aac/sound/microphone");
const QString SpeakersKey = QStringLiteral("aac/sound/speakers");

// AudioConfig.nGainLevel is from 0 to this
constexpr float ChannelVolumeMax = 32000.f;

bool usable(const SoundDevice& device, bool input)
{
    return device.nDeviceID != TT_SOUNDDEVICE_ID_TEAMTALK_VIRTUAL &&
           (input ? device.nMaxInputChannels : device.nMaxOutputChannels) > 0;
}

// Echo removal compares what is played with what is recorded, so both devices
// must run together at the same sample rate
bool canWorkAsPair(const SoundDevice& microphone, const SoundDevice& speakers)
{
    return microphone.nSoundSystem == speakers.nSoundSystem &&
           (microphone.uSoundDeviceFeatures & SOUNDDEVICEFEATURE_DUPLEXMODE) &&
           (speakers.uSoundDeviceFeatures & SOUNDDEVICEFEATURE_DUPLEXMODE) &&
           speakers.nDefaultSampleRate > 0 &&
           std::find(std::begin(microphone.inputSampleRates), std::end(microphone.inputSampleRates),
                     speakers.nDefaultSampleRate) != std::end(microphone.inputSampleRates);
}

#if defined(Q_OS_IOS)
// Apple's own echo removal. The library needs it to be shared, and lists it without that.
bool removesEcho(const SoundDevice& device)
{
    return (device.nDeviceID & TT_SOUNDDEVICE_ID_MASK) ==
           (TT_SOUNDDEVICE_ID_VOICEPREPROCESSINGIO & TT_SOUNDDEVICE_ID_MASK);
}
#endif

} // namespace

AACSoundDevices::AACSoundDevices(TTInstance* tt)
    : m_tt(tt)
{
    QSettings s;
    m_chosenMicrophone = s.value(MicrophoneKey).toString();
    m_chosenSpeakers = s.value(SpeakersKey).toString();
}

QString AACSoundDevices::nameOf(const SoundDevice& device)
{
    return AACTeamTalk::fromText(device.szDeviceName);
}

QString AACSoundDevices::idOf(const SoundDevice& device)
{
    // Some Linux sound systems have no id
    const QString id = AACTeamTalk::fromText(device.szDeviceID);
    return id.isEmpty() ? nameOf(device) : id;
}

QList<SoundDevice> AACSoundDevices::available() const
{
    INT32 count = 0;
    if (!TT_GetSoundDevices(nullptr, &count) || count <= 0)
        return {};

    QList<SoundDevice> devices(count);
    if (!TT_GetSoundDevices(devices.data(), &count))
        return {};
    devices.resize(std::min<qsizetype>(count, devices.size()));
    return devices;
}

QList<SoundDevice> AACSoundDevices::inOrderOfPreference(const QList<SoundDevice>& devices, bool input) const
{
    const QString chosen = input ? m_chosenMicrophone : m_chosenSpeakers;
    INT32 microphone = -1, speakers = -1;
    TT_GetDefaultSoundDevices(&microphone, &speakers);
    const INT32 standard = input ? microphone : speakers;

    const auto rank = [&](const SoundDevice& device) {
        if (!chosen.isEmpty() && idOf(device) == chosen)
            return 0;
        // what the computer uses for calls
        if (device.uSoundDeviceFeatures & SOUNDDEVICEFEATURE_DEFAULTCOMDEVICE)
            return 1;
        return device.nDeviceID == standard ? 2 : 3;
    };

    QList<SoundDevice> preferred;
    for (const SoundDevice& device : devices) {
        if (usable(device, input))
            preferred.append(device);
    }
    std::stable_sort(preferred.begin(), preferred.end(),
                     [&](const SoundDevice& a, const SoundDevice& b) { return rank(a) < rank(b); });
    return preferred;
}

QList<AACSoundDevice> AACSoundDevices::choices(bool input) const
{
    const QList<SoundDevice> devices = available();

    // Windows lists each device once for every sound system it has
    INT32 microphone = -1, speakers = -1;
    TT_GetDefaultSoundDevices(&microphone, &speakers);
    const auto standard = std::find_if(devices.begin(), devices.end(), [&](const SoundDevice& device) {
        return device.nDeviceID == (input ? microphone : speakers);
    });

    QList<AACSoundDevice> found;
    for (const SoundDevice& device : devices) {
        if (usable(device, input) &&
            (standard == devices.end() || device.nSoundSystem == standard->nSoundSystem))
            found.append({idOf(device), nameOf(device)});
    }
    return found;
}

QList<AACSoundDevice> AACSoundDevices::microphones() const { return choices(true); }
QList<AACSoundDevice> AACSoundDevices::speakers() const { return choices(false); }

void AACSoundDevices::choose(const QString& microphoneId, const QString& speakersId)
{
    m_chosenMicrophone = microphoneId;
    m_chosenSpeakers = speakersId;
    m_echoRemovalWorks = true; // it may work with the new ones

    QSettings s;
    s.setValue(MicrophoneKey, m_chosenMicrophone);
    s.setValue(SpeakersKey, m_chosenSpeakers);
}

void AACSoundDevices::open()
{
    if (!m_tt)
        return;

    close();
#if !defined(Q_OS_IOS)
    TT_RestartSoundSystem(); // finds devices which have been plugged in
#endif
    // An iPad or iPhone always has the same ones, and the system chooses where the sound goes.
    // Starting again would also stop the music in other apps, see AACSoundSession.

    const QList<SoundDevice> devices = available();
    const QList<SoundDevice> microphones = inOrderOfPreference(devices, true);
    const QList<SoundDevice> speakers = inOrderOfPreference(devices, false);

#if defined(Q_OS_IOS)
    if (m_echoRemovalWorks) {
        const auto device = std::find_if(devices.begin(), devices.end(), removesEcho);
        if (device != devices.end() &&
            TT_InitSoundInputDevice(m_tt, TT_SOUNDDEVICE_ID_VOICEPREPROCESSINGIO) &&
            TT_InitSoundOutputDevice(m_tt, TT_SOUNDDEVICE_ID_VOICEPREPROCESSINGIO)) {
            m_microphone = m_speakers = *device;
            removeEchoAndNoise();
            return;
        }
        close();
    }
#endif

    if (m_echoRemovalWorks && !microphones.isEmpty() && !speakers.isEmpty() &&
        canWorkAsPair(microphones.first(), speakers.first()) &&
        TT_InitSoundDuplexDevices(m_tt, microphones.first().nDeviceID, speakers.first().nDeviceID)) {
        m_microphone = microphones.first();
        m_speakers = speakers.first();
    }
    else {
        for (const SoundDevice& device : microphones) {
            if (TT_InitSoundInputDevice(m_tt, device.nDeviceID)) {
                m_microphone = device;
                break;
            }
        }
        for (const SoundDevice& device : speakers) {
            if (TT_InitSoundOutputDevice(m_tt, device.nDeviceID)) {
                m_speakers = device;
                break;
            }
        }
    }
    removeEchoAndNoise();
}

void AACSoundDevices::close()
{
    if (!m_tt)
        return;

    if (TT_GetFlags(m_tt) & CLIENT_SNDINOUTPUT_DUPLEX) {
        TT_CloseSoundDuplexDevices(m_tt);
    }
    else {
        TT_CloseSoundInputDevice(m_tt);
        TT_CloseSoundOutputDevice(m_tt);
    }
    m_microphone = {};
    m_speakers = {};
}

bool AACSoundDevices::microphoneOpen() const
{
    return m_tt && (TT_GetFlags(m_tt) & CLIENT_SNDINPUT_READY);
}

bool AACSoundDevices::speakersOpen() const
{
    return m_tt && (TT_GetFlags(m_tt) & CLIENT_SNDOUTPUT_READY);
}

void AACSoundDevices::enterChannel(const Channel& channel)
{
    m_music = channel.audiocodec.nCodec == OPUS_CODEC &&
              channel.audiocodec.opus.nApplication == OPUS_APPLICATION_AUDIO;
    m_channelVolume = channel.audiocfg;
    removeEchoAndNoise();
}

void AACSoundDevices::setSpeaking(bool speaking)
{
    if (m_speaking == speaking)
        return;

    m_speaking = speaking;
    // Setting it up again makes echo removal start learning the room again, so
    // only where it matters
    if (m_channelVolume.bEnableAGC)
        removeEchoAndNoise();
}

void AACSoundDevices::removeEchoAndNoise()
{
    if (!m_tt)
        return;

    // The noise gate is in the TeamTalk library and is always on
    AudioPreprocessor processing = {};
    processing.nPreprocessor = WEBRTC_AUDIOPREPROCESSOR;
    auto& webrtc = processing.webrtc;
    webrtc.preamplifier.fFixedGainFactor = 1;
    webrtc.noisesuppression.bEnable = !m_music;
    webrtc.noisesuppression.nLevel = 2;
    // A spoken message has no echo, and with echo removal on TeamTalk would not
    // make it as loud as everybody else
    const bool levelSpeech = m_speaking && m_channelVolume.bEnableAGC;
    webrtc.echocanceller.bEnable = !m_music && !levelSpeech &&
                                   (TT_GetFlags(m_tt) & CLIENT_SNDINOUTPUT_DUPLEX);

    // Some channels make everybody equally loud
    webrtc.gaincontroller2.bEnable = m_channelVolume.bEnableAGC;
    if (m_channelVolume.bEnableAGC) {
        webrtc.gaincontroller2.fixeddigital.fGainDB =
            WEBRTC_GAINCONTROLLER2_FIXEDGAIN_MAX * float(m_channelVolume.nGainLevel) / ChannelVolumeMax;
    }
    auto& adaptive = webrtc.gaincontroller2.adaptivedigital;
    adaptive.bEnable = TRUE;
    adaptive.fHeadRoomDB = 5;
    adaptive.fInitialGainDB = 15;
    adaptive.fMaxGainDB = 50;
    adaptive.fMaxGainChangeDBPerSecond = 6;
    adaptive.fMaxOutputNoiseLevelDBFS = -50;

    TT_SetSoundInputPreprocessEx(m_tt, &processing);
}

bool AACSoundDevices::giveUpEchoRemoval()
{
#if defined(Q_OS_IOS)
    const bool inUse = m_echoRemovalWorks && microphoneOpen() && removesEcho(m_microphone);
#else
    const bool inUse = m_tt && (TT_GetFlags(m_tt) & CLIENT_SNDINOUTPUT_DUPLEX);
#endif
    if (!inUse)
        return false;

    m_echoRemovalWorks = false;
    return true;
}

bool AACSoundDevices::mustReopen(const TTMessage& event) const
{
    switch (event.nClientEvent) {
    case CLIENTEVENT_SOUNDDEVICE_ADDED:
    {
        const QString id = idOf(event.sounddevice);
        return id == m_chosenMicrophone || id == m_chosenSpeakers ||
               !microphoneOpen() || !speakersOpen();
    }
    case CLIENTEVENT_SOUNDDEVICE_REMOVED:
    case CLIENTEVENT_SOUNDDEVICE_UNPLUGGED:
    {
        const QString id = idOf(event.sounddevice);
        return id == idOf(m_microphone) || id == idOf(m_speakers);
    }
    case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_INPUT:
    case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_INPUT_COMDEVICE:
        return m_chosenMicrophone.isEmpty() || idOf(m_microphone) != m_chosenMicrophone;
    case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_OUTPUT:
    case CLIENTEVENT_SOUNDDEVICE_NEW_DEFAULT_OUTPUT_COMDEVICE:
        return m_chosenSpeakers.isEmpty() || idOf(m_speakers) != m_chosenSpeakers;
    default:
        return false;
    }
}
