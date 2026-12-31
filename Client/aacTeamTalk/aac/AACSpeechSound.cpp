#include "AACSpeechSound.h"

#include <QObject>
#include <QtEndian>
#include <cmath>

#if defined(Q_OS_WIN)
#include <QCoreApplication>
#include <QThread>
#include <algorithm>
#include <atomic>
#include <condition_variable>
#include <mutex>
#include <thread>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Foundation.Collections.h>
#include <winrt/Windows.Media.Core.h>
#include <winrt/Windows.Media.SpeechSynthesis.h>
#include <winrt/Windows.Storage.Streams.h>

#include "AACSapiVoices.h"
#include "AACVoiceHelperLink.h"
#include "../voicehelper/AACVoiceHelperPipe.h"
#else
#include <QAudioFormat>
#include <QTextToSpeech>
#include <QVoice>
#endif

double aacSpeechSpeed(double rate)
{
    rate = qBound(-1.0, rate, 1.0);
    const double step = std::log(2.0);
    if (rate <= 0)
        return std::exp(step * rate);
    return std::exp(step * rate + (std::log(3.5) - step) * rate * rate);
}

#if defined(Q_OS_WIN)

namespace {

namespace Speech = winrt::Windows::Media::SpeechSynthesis;

const QString NewVoices = QStringLiteral("Windows");
const QString OlderVoices = QStringLiteral("SAPI");
const QString HelperVoices = QStringLiteral("SAPI, 32-bit"); // these two need AACVoiceHelper
const QString OldestVoices = QStringLiteral("SAPI 4");

QString text(const winrt::hstring& s) { return QString::fromWCharArray(s.c_str(), int(s.size())); }

QString genderName(bool female)
{
    //: A woman's voice
    return female ? QCoreApplication::translate("AACVoice", "Female")
                  : /*: A man's voice */ QCoreApplication::translate("AACVoice", "Male");
}

AACVoice newVoice(const Speech::VoiceInformation& voice)
{
    return { text(voice.Id()), text(voice.DisplayName()), QLocale(text(voice.Language())),
             genderName(voice.Gender() == Speech::VoiceGender::Female), NewVoices };
}

AACVoice sapiVoice(const AACSapiVoice& voice, const QString& system)
{
    return { QString::fromStdWString(voice.id), QString::fromStdWString(voice.name),
             voice.locale.empty() ? QLocale::c() : QLocale(QString::fromStdWString(voice.locale)),
             voice.gender == AACSapiVoice::Unknown ? QString() : genderName(voice.gender == AACSapiVoice::Female),
             system };
}

// Makes speech with every kind of voice. Each thread has its own.
class Synthesizer
{
public:
    Synthesizer() { m_com = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
    ~Synthesizer()
    {
        m_new = nullptr;
        m_older.reset();
        if (SUCCEEDED(m_com))
            CoUninitialize();
    }

    // Gives each piece as soon as there is one. Stops when "give" says that nobody needs it any more.
    using Give = std::function<bool(const AACSpeechPiece& piece)>;

    void make(const QString& words, const AACVoice& voice, double rate, double pitch, const Give& give)
    {
        m_given = false;
        const Give noticing = [&](const AACSpeechPiece& piece) {
            m_given = m_given || !piece.pcm.isEmpty();
            return give(piece);
        };
        bool done = voice.system == NewVoices || voice.id.isEmpty()
            ? makeNew(words, voice, rate, pitch, noticing)
            : makeOlder(words, voice, rate, pitch, noticing);
        // Nobody should be left without a voice because theirs doesn't work
        if (!done && !m_given)
            done = makeNew(words, AACVoice(), rate, pitch, noticing);

        AACSpeechPiece end;
        end.last = true;
        end.failed = !done && !m_given;
        give(end);
    }

private:
    bool makeNew(const QString& words, const AACVoice& voice, double rate, double pitch, const Give& give)
    {
        try {
            if (!m_new) {
                m_new = Speech::SpeechSynthesizer();
                m_new.Options().IncludeWordBoundaryMetadata(true);
            }
            const QString wanted = voice.id.isEmpty() ? text(Speech::SpeechSynthesizer::DefaultVoice().Id()) : voice.id;
            if (text(m_new.Voice().Id()) != wanted) {
                bool found = false;
                for (const auto& one : Speech::SpeechSynthesizer::AllVoices()) {
                    if (text(one.Id()) == wanted) {
                        m_new.Voice(one);
                        found = true;
                        break;
                    }
                }
                if (!found)
                    return false;
            }
            m_new.Options().SpeakingRate(aacSpeechSpeed(rate));
            m_new.Options().AudioPitch(qBound(0.0, 1 + pitch, 2.0));

            // The sound is made while it is read
            const auto stream = m_new.SynthesizeTextToStreamAsync(winrt::hstring(words.toStdWString())).get();
            winrt::Windows::Storage::Streams::DataReader reader(stream.GetInputStreamAt(0));
            const auto read = [&reader](uint32_t size) {
                size = reader.LoadAsync(size).get();
                QByteArray data(size, Qt::Uninitialized);
                reader.ReadBytes(winrt::array_view<uint8_t>(reinterpret_cast<uint8_t*>(data.data()), size));
                return data;
            };

            quint32 left = 0;
            const int sampleRate = readHeader(read, left);
            if (!sampleRate)
                return false;

            AACSpeechPiece piece;
            for (const auto& track : stream.TimedMetadataTracks()) {
                if (track.Id() != L"SpeechWord")
                    continue;
                for (const auto& cue : track.Cues()) {
                    const auto word = cue.as<winrt::Windows::Media::Core::SpeechCue>();
                    const auto start = word.StartPositionInInput();
                    const auto end = word.EndPositionInInput();
                    if (start && end)
                        piece.words.append({ int(start.Value()), int(end.Value() - start.Value()) + 1,
                                             int(word.StartTime().count() * sampleRate / 10000000) });
                }
            }

            const quint32 most = quint32(sampleRate / 2) * 2; // half a second
            while (left > 0) {
                piece.sampleRate = sampleRate;
                piece.pcm = read(qMin(left, most));
                if (piece.pcm.isEmpty())
                    break;
                left -= quint32(piece.pcm.size());
                if (!give(piece))
                    break;
                piece = AACSpeechPiece();
            }
            return true;
        } catch (const winrt::hresult_error&) {
            m_new = nullptr;
            return false;
        }
    }

    // Up to where the sound itself starts. The parts of a sound file are found by name, because
    // there can be others between them. Gives the sample rate, or 0 if this can't be played.
    static int readHeader(const std::function<QByteArray(uint32_t)>& read, quint32& length)
    {
        const QByteArray file = read(12);
        if (!file.startsWith("RIFF") || !file.endsWith("WAVE"))
            return 0;
        int sampleRate = 0;
        for (;;) {
            const QByteArray part = read(8);
            if (part.size() < 8)
                return 0;
            length = qFromLittleEndian<quint32>(part.constData() + 4);
            if (part.startsWith("data"))
                return sampleRate;
            const QByteArray about = read(length + (length & 1));
            if (!part.startsWith("fmt ") || about.size() < 16)
                continue;
            if (qFromLittleEndian<quint16>(about.constData() + 2) != 1
                || qFromLittleEndian<quint16>(about.constData() + 14) != 16)
                return 0;
            sampleRate = int(qFromLittleEndian<quint32>(about.constData() + 4));
        }
    }

    bool makeOlder(const QString& words, const AACVoice& voice, double rate, double pitch, const Give& give)
    {
        const AACSapiGive giveOn = [&](const AACSapiPiece& made) {
            AACSpeechPiece piece;
            piece.pcm = QByteArray(reinterpret_cast<const char*>(made.sound.data()), qsizetype(made.sound.size() * 2));
            piece.sampleRate = made.sampleRate;
            for (const AACSapiWord& word : made.words)
                piece.words.append({ word.start, word.length, word.frame });
            return give(piece); // also with nothing in it, to hear whether it is still needed
        };
        const std::wstring text = words.toStdWString(), id = voice.id.toStdWString();
        const double speed = aacSpeechSpeed(rate);
        if (voice.system == HelperVoices)
            return m_helper.speak(AACHelperSapi5, text, id, speed, pitch, giveOn);
        if (voice.system == OldestVoices)
            return m_helper.speak(AACHelperSapi4, text, id, speed, pitch, giveOn);
        if (!m_older)
            m_older = std::make_unique<AACSapiSpeaker>();
        return m_older->speak(text, id, speed, pitch, giveOn);
    }

    bool m_given = false; // something can already be heard
    HRESULT m_com = S_OK;
    Speech::SpeechSynthesizer m_new { nullptr };
    std::unique_ptr<AACSapiSpeaker> m_older;
    AACVoiceHelperLink m_helper;
};

} // namespace

QList<AACVoice> aacWindowsVoices()
{
    QList<AACVoice> voices;
    QString own;
    const HRESULT com = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED);
    try {
        for (const auto& voice : Speech::SpeechSynthesizer::AllVoices())
            voices.append(newVoice(voice));
        own = text(Speech::SpeechSynthesizer::DefaultVoice().Id());
    } catch (const winrt::hresult_error&) {
    }

    // Windows has its own voices in more than one system. "Desktop" is the older copy.
    const auto add = [&voices](const AACVoice& voice) {
        QString name = voice.name;
        if (name.endsWith(QLatin1String(" Desktop")))
            name.chop(8);
        const bool twice = std::any_of(voices.cbegin(), voices.cend(), [&](const AACVoice& other) {
            return (other.name == name || other.name == voice.name) && other.locale == voice.locale;
        });
        if (!twice)
            voices.append(voice);
    };
    for (const AACSapiVoice& voice : aacSapiVoices())
        add(sapiVoice(voice, OlderVoices));
    for (const AACVoiceHelperLink::Voice& one : AACVoiceHelperLink().voices())
        add(sapiVoice(one.voice, one.system == AACHelperSapi4 ? OldestVoices : HelperVoices));
    if (SUCCEEDED(com))
        CoUninitialize();

    const QLocale here = QLocale::system();
    const auto rank = [&](const AACVoice& voice) {
        if (voice.id == own)
            return 0;
        if (voice.locale == here)
            return 1;
        return voice.locale.language() == here.language() ? 2 : 3;
    };
    std::stable_sort(voices.begin(), voices.end(),
                     [&](const AACVoice& a, const AACVoice& b) { return rank(a) < rank(b); });
    return voices;
}

struct AACSpeechMaker::Worker
{
    struct Request {
        int number = 0; // none
        QString text;
        AACVoice voice;
        double rate = 0.0;
        double pitch = 0.0;
    };

    explicit Worker(Ready r)
        : ready(std::move(r))
        , thread([this]() { run(); })
    {
    }

    ~Worker()
    {
        ask({}, true);
        thread.join();
    }

    void ask(const Request& request, bool stop = false)
    {
        {
            std::lock_guard<std::mutex> lock(mutex);
            next = request;
            quit = stop;
            ++newest;
        }
        changed.notify_one();
    }

    void run()
    {
        Synthesizer synthesizer;
        for (;;) {
            Request request;
            int asked = 0;
            {
                std::unique_lock<std::mutex> lock(mutex);
                changed.wait(lock, [this]() { return quit || next.number; });
                if (quit)
                    return;
                request = next;
                next = {};
                asked = newest;
            }
            int skipped = 0;
            bool begun = false;
            synthesizer.make(request.text, request.voice, request.rate, request.pitch,
                             [&](AACSpeechPiece piece) {
                if (newest != asked)
                    return false;
                if (piece.pcm.isEmpty() && piece.words.isEmpty() && !piece.last)
                    return true;
                if (!begun)
                    begun = skipSilence(piece, skipped);
                for (AACSpeechPiece::Word& word : piece.words)
                    word.frame = qMax(0, word.frame - skipped);
                ready(request.number, piece);
                return true;
            });
        }
    }

    // Windows voices are silent for up to a fifth of a second first, which is long for somebody
    // who hears every letter they type. False while there is nothing but silence.
    static bool skipSilence(AACSpeechPiece& piece, int& skipped)
    {
        const auto* samples = reinterpret_cast<const qint16*>(piece.pcm.constData());
        const int count = int(piece.pcm.size() / 2);
        int start = 0;
        while (start < count && qAbs(int(samples[start])) < 32)
            ++start;
        const bool begins = start < count;
        if (begins)
            start = qMax(0, start - piece.sampleRate / 100); // a soft start stays whole
        skipped += start;
        piece.pcm.remove(0, start * 2);
        return begins;
    }

    Ready ready;
    std::mutex mutex;
    std::condition_variable changed;
    Request next;
    bool quit = false;
    std::atomic<int> newest { 0 };
    std::thread thread; // last, so that everything it uses is there
};

AACSpeechMaker::AACSpeechMaker(Ready ready)
    : m_worker(std::make_unique<Worker>(std::move(ready)))
{
}

AACSpeechMaker::~AACSpeechMaker() = default;

void AACSpeechMaker::make(int number, const QString& text, const AACVoice& voice, double rate, double pitch)
{
    m_worker->ask({ number, text, voice, rate, pitch });
}

void AACSpeechMaker::cancel()
{
    m_worker->ask({});
}

void makeAACSpeechSound(const QString& text, const AACVoice& voice, double rate, double pitch,
                        QObject* context, AACSpeechSoundReady ready)
{
    // Its own thread, so that what is being spoken on this device goes on
    auto sound = std::make_shared<AACSpeechPiece>();
    QThread* thread = QThread::create([=]() {
        Synthesizer().make(text, voice, rate, pitch, [&](const AACSpeechPiece& piece) {
            sound->pcm += piece.pcm;
            if (piece.sampleRate)
                sound->sampleRate = piece.sampleRate;
            return true;
        });
    });
    QObject::connect(thread, &QThread::finished, context, [=]() {
        ready(sound->pcm, sound->sampleRate, sound->pcm.isEmpty() ? 0 : 1);
    });
    QObject::connect(thread, &QThread::finished, thread, &QObject::deleteLater);
    thread->start();
}

#else

// Planned: each system's own speech, as on Windows. Until then Qt makes it.
void makeAACSpeechSound(const QString& text, const AACVoice& voice, double rate, double pitch,
                        QObject* context, AACSpeechSoundReady ready)
{
    struct Sound {
        QByteArray pcm;
        int sampleRate = 0;
        int channels = 0;
    };

    // Its own voice, so that what is being spoken on this device goes on
    auto* tts = new QTextToSpeech(context);
    if (!(tts->engineCapabilities() & QTextToSpeech::Capability::Synthesize)) {
        tts->deleteLater();
        ready(QByteArray(), 0, 0);
        return;
    }
    const auto voices = tts->findVoices();
    for (const QVoice& one : voices)
        if (one.name() == voice.name && one.locale() == voice.locale)
            tts->setVoice(one);
    tts->setRate(aacQtSpeechRate(rate));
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

#endif
