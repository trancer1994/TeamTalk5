#include "AACSpeechSound.h"

#include <QAudioFormat>
#include <QPointer>
#include <QTextToSpeech>
#include <QThread>
#include <QVoice>
#include <QtEndian>
#include <cmath>
#include <memory>

#if defined(Q_OS_WIN)
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <winrt/Windows.Storage.Streams.h>
#endif

double aacSpeechSpeed(double rate)
{
    rate = qBound(-1.0, rate, 1.0);
    const double step = std::log(2.0);
    if (rate <= 0)
        return std::exp(step * rate);
    return std::exp(step * rate + (std::log(3.5) - step) * rate * rate);
}

double aacQtSpeechRate(double rate, const QString& engine)
{
    const double speed = aacSpeechSpeed(rate);
    if (engine == QLatin1String("winrt")) // 0.5 slower for each 1 down, and 5 faster for each 1 up
        return speed < 1 ? (speed - 1) / 0.5 : (speed - 1) / 5;
    if (engine == QLatin1String("sapi"))  // from a third to three times as fast
        return qBound(-1.0, std::log(speed) / std::log(3.0), 1.0);
    // Engines that have not been measured yet: the middle half of what they can do
    return qBound(-1.0, rate, 1.0) * 0.5;
}

namespace {

struct Sound {
    QByteArray pcm;
    int sampleRate = 0;
    int channels = 0;
};

// Every computer with a Qt voice that can do this
void makeWithQt(const QString& text, const QString& voiceName, double rate, double pitch,
                QObject* context, const AACSpeechSoundReady& ready)
{
    // Its own voice, so that what is being spoken on this device goes on
    auto* tts = new QTextToSpeech(context);
    if (!(tts->engineCapabilities() & QTextToSpeech::Capability::Synthesize)) {
        tts->deleteLater();
        ready(QByteArray(), 0, 0);
        return;
    }
    const auto voices = tts->availableVoices();
    for (const QVoice& voice : voices)
        if (voice.name() == voiceName)
            tts->setVoice(voice);
    tts->setRate(aacQtSpeechRate(rate, tts->engine()));
    tts->setPitch(pitch);

    auto sound = std::make_shared<Sound>();
    auto started = std::make_shared<bool>(false);
    QObject::connect(tts, &QTextToSpeech::stateChanged, context,
                     [tts, sound, started, ready](QTextToSpeech::State state) {
        if (state == QTextToSpeech::Synthesizing || state == QTextToSpeech::Speaking) {
            *started = true;
        } else if (state == QTextToSpeech::Error || (state == QTextToSpeech::Ready && *started)) {
            tts->disconnect();
            tts->deleteLater();
            ready(sound->pcm, sound->sampleRate, sound->channels);
        }
    });
    tts->synthesize(text, context, [sound](const QAudioFormat& format, const QByteArray& piece) {
        if (format.sampleFormat() != QAudioFormat::Int16)
            return;
        sound->sampleRate = format.sampleRate();
        sound->channels = format.channelCount();
        sound->pcm += piece;
    });
}

#if defined(Q_OS_WIN)
// Qt gives only the first part of a message with these voices, so Windows is asked directly
Sound makeWithWindows(const QString& text, const QString& voiceName, double rate, double pitch)
{
    Sound sound;
    try {
        winrt::init_apartment();
        {
            using namespace winrt::Windows::Media::SpeechSynthesis;
            SpeechSynthesizer synthesizer;
            for (const auto& voice : SpeechSynthesizer::AllVoices())
                if (QString::fromWCharArray(voice.DisplayName().c_str()) == voiceName)
                    synthesizer.Voice(voice);
            // As fast and as high as when Qt plays a message with these voices
            synthesizer.Options().SpeakingRate(aacSpeechSpeed(rate));
            synthesizer.Options().AudioPitch(qBound(0.0, 1 + pitch, 2.0));

            const std::wstring words = text.toStdWString();
            const auto stream = synthesizer.SynthesizeTextToStreamAsync(winrt::hstring(words)).get();
            const auto size = uint32_t(stream.Size());
            winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
            reader.LoadAsync(size).get();
            QByteArray file(size, Qt::Uninitialized);
            reader.ReadBytes(winrt::array_view<uint8_t>(reinterpret_cast<uint8_t*>(file.data()), size));

            // A sound file. Its parts are found by name, because there can be others between them.
            if (file.startsWith("RIFF") && file.mid(8, 4) == "WAVE") {
                bool usable = false;
                for (qsizetype at = 12; at + 8 <= file.size();) {
                    const QByteArray name = file.mid(at, 4);
                    const qsizetype length = qFromLittleEndian<quint32>(file.constData() + at + 4);
                    if (name == "fmt " && at + 24 <= file.size()) {
                        usable = qFromLittleEndian<quint16>(file.constData() + at + 22) == 16;
                        sound.channels = qFromLittleEndian<quint16>(file.constData() + at + 10);
                        sound.sampleRate = int(qFromLittleEndian<quint32>(file.constData() + at + 12));
                    } else if (name == "data") {
                        if (usable)
                            sound.pcm = file.mid(at + 8, length);
                        break;
                    }
                    at += 8 + length + (length & 1);
                }
            }
        }
        winrt::uninit_apartment();
    } catch (const winrt::hresult_error&) {
        sound = Sound();
    }
    return sound;
}
#endif

} // namespace

void makeAACSpeechSound(const QString& text, const QString& voiceName, double rate, double pitch,
                        QObject* context, AACSpeechSoundReady ready)
{
#if defined(Q_OS_WIN)
    auto sound = std::make_shared<Sound>();
    QThread* thread = QThread::create([=]() { *sound = makeWithWindows(text, voiceName, rate, pitch); });
    QObject::connect(thread, &QThread::finished, context, [=]() {
        if (sound->pcm.isEmpty())
            makeWithQt(text, voiceName, rate, pitch, context, ready);
        else
            ready(sound->pcm, sound->sampleRate, sound->channels);
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
#else
    makeWithQt(text, voiceName, rate, pitch, context, ready);
#endif
}
