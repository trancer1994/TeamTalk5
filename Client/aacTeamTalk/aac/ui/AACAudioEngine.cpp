#include "AACAudioEngine.h"
#include "AACRecordingFile.h"
#include <QAudioFormat>
#include <QFile>

AACAudioEngine::AACAudioEngine(QObject* parent)
    : QObject(parent)
{
}

// Part of a recording on the disk
class AACFilePart : public QIODevice
{
public:
    AACFilePart(const QString& path, qint64 start, qint64 length, QObject* parent)
        : QIODevice(parent), m_file(path), m_start(start), m_length(length) {}

    bool openPart()
    {
        return m_file.open(QIODevice::ReadOnly) && m_file.seek(m_start) && open(QIODevice::ReadOnly);
    }
    bool isSequential() const override { return true; }
    qint64 bytesAvailable() const override { return m_length - m_read + QIODevice::bytesAvailable(); }
    bool atEnd() const override { return bytesAvailable() <= 0; }

protected:
    qint64 readData(char* data, qint64 most) override
    {
        const qint64 got = m_file.read(data, qMin(most, m_length - m_read));
        m_read += qMax<qint64>(0, got);
        return got;
    }
    qint64 writeData(const char*, qint64) override { return -1; }

private:
    QFile m_file;
    qint64 m_start;
    qint64 m_length;
    qint64 m_read = 0;
};

void AACAudioEngine::playPcm(const QByteArray& pcm, int sampleRate, int channels, bool fatigueMode)
{
    stop(); // clean start

    auto* buffer = new QBuffer(this);
    buffer->setData(pcm);
    buffer->open(QIODevice::ReadOnly);
    play(buffer, sampleRate, channels, fatigueMode);
}

bool AACAudioEngine::playFile(const QString& path, qint64 start, qint64 length, bool fatigueMode)
{
    stop();

    AACRecordingFile::Sound sound;
    if (!AACRecordingFile::read(path, &sound))
        return false;
    const qint64 frame = sound.channels * 2;
    start = qMax<qint64>(0, start / frame * frame);
    const qint64 left = sound.bytes - start;
    length = length < 0 ? left : qMin(length / frame * frame, left);
    if (length <= 0)
        return false;

    auto* part = new AACFilePart(path, AACRecordingFile::HeaderSize + start, length, this);
    if (!part->openPart()) {
        delete part;
        return false;
    }
    play(part, sound.sampleRate, sound.channels, fatigueMode);
    return true;
}

void AACAudioEngine::play(QIODevice* sound, int sampleRate, int channels, bool fatigueMode)
{
    m_sound = sound;

    QAudioFormat fmt;
    fmt.setSampleRate(sampleRate);
    fmt.setChannelCount(channels);
    fmt.setSampleFormat(QAudioFormat::Int16);

    m_output = new QAudioSink(fmt, this);

    // Fatigue‑mode shaping (simple, AAC‑friendly)
    const qreal normalVolume  = 0.9;
    const qreal fatigueVolume = 0.55;
    m_output->setVolume(fatigueMode ? fatigueVolume : normalVolume);

    connect(m_output, &QAudioSink::stateChanged, this, [this](QAudio::State state) {
        // Idle is also sent when the disk is slow, so only the end counts
        if (state == QAudio::IdleState && m_sound && m_sound->atEnd())
            QMetaObject::invokeMethod(this, &AACAudioEngine::stop, Qt::QueuedConnection);
    });
    m_output->start(m_sound);
    emit playingChanged();
}

bool AACAudioEngine::isPaused() const
{
    return m_output && m_output->state() == QAudio::SuspendedState;
}

void AACAudioEngine::stop()
{
    const bool wasPlaying = isPlaying();
    if (m_output) {
        m_output->disconnect(this);
        m_output->stop();
        m_output->deleteLater();
        m_output = nullptr;
    }

    if (m_sound) {
        m_sound->close();
        m_sound->deleteLater();
        m_sound = nullptr;
    }
    if (wasPlaying)
        emit playingChanged();
}

void AACAudioEngine::pause()
{
    if (!m_output)
        return;
    m_output->suspend();
    emit playingChanged();
}

void AACAudioEngine::resume()
{
    if (!m_output)
        return;
    m_output->resume();
    emit playingChanged();
}
