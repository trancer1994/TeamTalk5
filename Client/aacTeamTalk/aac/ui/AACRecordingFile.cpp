#include "AACRecordingFile.h"

#include <QAudioBuffer>
#include <QAudioBufferInput>
#include <QAudioDecoder>
#include <QAudioFormat>
#include <QMediaCaptureSession>
#include <QMediaFormat>
#include <QMediaRecorder>
#include <QUrl>
#include <QtEndian>

// --- Writing ---

QByteArray AACRecordingFile::header(qint64 bytes, int sampleRate, int channels)
{
    QByteArray out;
    const auto four = [&out](quint32 v) {
        v = qToLittleEndian(v);
        out.append(reinterpret_cast<const char*>(&v), 4);
    };
    const auto two = [&out](quint16 v) {
        v = qToLittleEndian(v);
        out.append(reinterpret_cast<const char*>(&v), 2);
    };
    out.append("RIFF");
    four(quint32(36 + bytes));
    out.append("WAVEfmt ");
    four(16);
    two(1); // plain sound, not compressed
    two(quint16(channels));
    four(quint32(sampleRate));
    four(quint32(sampleRate * channels * 2));
    two(quint16(channels * 2));
    two(16);
    out.append("data");
    four(quint32(bytes));
    return out;
}

bool AACRecordingFile::open(const QString& path, int sampleRate, int channels)
{
    close();
    if (sampleRate <= 0 || channels <= 0)
        return false;
    m_file.setFileName(path);
    // Never writes over another recording
    if (!m_file.open(QIODevice::ReadWrite | QIODevice::NewOnly))
        return false;
    m_sampleRate = sampleRate;
    m_channels = channels;
    m_bytes = 0;
    return writeHeader();
}

bool AACRecordingFile::writeHeader()
{
    const bool good = m_file.seek(0)
        && m_file.write(header(m_bytes, m_sampleRate, m_channels)) == HeaderSize
        && m_file.seek(HeaderSize + m_bytes)
        && m_file.flush();
    m_bytesInHeader = m_bytes;
    return good;
}

bool AACRecordingFile::write(const QByteArray& pcm)
{
    if (!m_file.isOpen() || isFull())
        return false;
    if (m_file.write(pcm) != pcm.size())
        return false;
    m_bytes += pcm.size();
    // Every few seconds, so that a recording which is cut off can still be played
    if (m_bytes - m_bytesInHeader >= qint64(m_sampleRate) * m_channels * 2 * 5)
        return writeHeader();
    return true;
}

bool AACRecordingFile::close()
{
    if (!m_file.isOpen())
        return true;
    const bool good = writeHeader();
    m_file.close();
    return good;
}

// --- Reading ---

bool AACRecordingFile::read(const QString& path, Sound* sound)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return false;
    const QByteArray start = file.read(HeaderSize);
    if (start.size() < HeaderSize || !start.startsWith("RIFF") || start.mid(8, 8) != "WAVEfmt "
        || start.mid(36, 4) != "data")
        return false;
    sound->channels = qFromLittleEndian<quint16>(start.constData() + 22);
    sound->sampleRate = int(qFromLittleEndian<quint32>(start.constData() + 24));
    sound->bytes = qMin(qint64(qFromLittleEndian<quint32>(start.constData() + 40)), file.size() - HeaderSize);
    return sound->channels > 0 && sound->sampleRate > 0;
}

bool AACRecordingFile::repair(const QString& path)
{
    Sound sound;
    QFile file(path);
    if (!read(path, &sound) || !file.open(QIODevice::ReadWrite))
        return false;
    const qint64 frame = sound.channels * 2;
    const qint64 bytes = (file.size() - HeaderSize) / frame * frame;
    return file.resize(HeaderSize + bytes)
        && file.write(header(bytes, sound.sampleRate, sound.channels)) == HeaderSize && file.flush();
}

bool AACRecordingFile::copyPart(const QString& from, const QString& to, qint64 start, qint64 end)
{
    Sound sound;
    QFile in(from);
    AACRecordingFile out;
    if (!read(from, &sound) || !in.open(QIODevice::ReadOnly))
        return false;
    const qint64 frame = sound.channels * 2;
    start = qBound<qint64>(0, start / frame * frame, sound.bytes);
    end = end < 0 ? sound.bytes : qBound(start, end / frame * frame, sound.bytes);
    if (!out.open(to, sound.sampleRate, sound.channels) || !in.seek(HeaderSize + start))
        return false;
    while (start < end) {
        const QByteArray piece = in.read(qMin<qint64>(end - start, 1024 * 1024));
        if (piece.isEmpty() || !out.write(piece))
            return false;
        start += piece.size();
    }
    return out.close();
}

// --- A small copy ---

static QMediaFormat smallFormat()
{
    QMediaFormat mp3(QMediaFormat::MP3);
    mp3.setAudioCodec(QMediaFormat::AudioCodec::MP3);
    if (mp3.isSupported(QMediaFormat::Encode))
        return mp3;
    QMediaFormat m4a(QMediaFormat::Mpeg4Audio);
    m4a.setAudioCodec(QMediaFormat::AudioCodec::AAC);
    if (m4a.isSupported(QMediaFormat::Encode))
        return m4a;
    return QMediaFormat();
}

QString AACSmallCopy::suffix()
{
    switch (smallFormat().fileFormat()) {
    case QMediaFormat::MP3:        return QStringLiteral("mp3");
    case QMediaFormat::Mpeg4Audio: return QStringLiteral("m4a");
    default:                       return QString();
    }
}

AACSmallCopy::AACSmallCopy(QObject* parent)
    : QObject(parent)
{
}

AACSmallCopy::~AACSmallCopy() = default;

void AACSmallCopy::start(const QString& from, const QString& to)
{
    AACRecordingFile::Sound sound;
    m_from.setFileName(from);
    m_to = to;
    if (suffix().isEmpty() || !AACRecordingFile::read(from, &sound) || sound.bytes == 0
        || !m_from.open(QIODevice::ReadOnly) || !m_from.seek(AACRecordingFile::HeaderSize)) {
        finish(false);
        return;
    }
    m_sampleRate = sound.sampleRate;
    m_channels = sound.channels;
    m_total = sound.bytes;

    QAudioFormat format;
    format.setSampleRate(m_sampleRate);
    format.setChannelCount(m_channels);
    format.setSampleFormat(QAudioFormat::Int16);

    m_session = std::make_unique<QMediaCaptureSession>();
    m_input = std::make_unique<QAudioBufferInput>(format);
    m_recorder = std::make_unique<QMediaRecorder>();
    m_session->setAudioBufferInput(m_input.get());
    m_session->setRecorder(m_recorder.get());
    m_recorder->setMediaFormat(smallFormat());
    // Setting the sample rate or channels here as well makes Windows write an empty file
    m_recorder->setEncodingMode(QMediaRecorder::AverageBitRateEncoding);
    m_recorder->setAudioBitRate(64000 * m_channels);
    m_recorder->setAutoStop(true);
    m_recorder->setOutputLocation(QUrl::fromLocalFile(to));

    // Queued, because these can arrive while one of the calls below is still busy
    connect(m_input.get(), &QAudioBufferInput::readyToSendAudioBuffer,
            this, &AACSmallCopy::feed, Qt::QueuedConnection);
    connect(m_recorder.get(), &QMediaRecorder::errorOccurred,
            this, [this]() { finish(false); }, Qt::QueuedConnection);
    connect(m_recorder.get(), &QMediaRecorder::recorderStateChanged,
            this, [this](QMediaRecorder::RecorderState state) {
        if (state == QMediaRecorder::StoppedState)
            check();
    }, Qt::QueuedConnection);
    m_recorder->record();
}

// A little at a time, so that the app can still be used
void AACSmallCopy::feed()
{
    const qint64 frame = m_channels * 2;
    // Windows counts each piece as one part of an MP3, which has 1152 samples. With longer
    // pieces it writes the wrong length in the file, and players stop there.
    const qint64 perPiece = m_sampleRate / 50 * frame;
    for (int i = 0; i < 200 && !m_endSent && !m_finished; ++i) {
        if (m_sent >= m_total) {
            m_endSent = m_input->sendAudioBuffer(QAudioBuffer());
            return;
        }
        m_from.seek(AACRecordingFile::HeaderSize + m_sent);
        const QByteArray piece = m_from.read(qMin(perPiece, m_total - m_sent));
        if (piece.isEmpty()) {
            finish(false);
            return;
        }
        const qint64 when = m_sent / frame * 1000000 / m_sampleRate;
        if (!m_input->sendAudioBuffer(QAudioBuffer(piece, m_input->format(), when)))
            return; // full. It asks again when there is room.
        m_sent += piece.size();
        const int percent = int(m_sent * 100 / m_total);
        if (percent != m_percent) {
            m_percent = percent;
            emit progress(percent);
        }
    }
    if (!m_endSent && !m_finished)
        QMetaObject::invokeMethod(this, &AACSmallCopy::feed, Qt::QueuedConnection);
}

// Some computers say that all went well and leave an empty file, so it is read back
void AACSmallCopy::check()
{
    if (m_finished || m_decoder)
        return;
    if (!m_endSent) {
        finish(false);
        return;
    }
    m_decoder = std::make_unique<QAudioDecoder>();
    m_decoder->setSource(QUrl::fromLocalFile(m_to));
    connect(m_decoder.get(), &QAudioDecoder::bufferReady, this, [this]() {
        while (m_decoder->bufferAvailable())
            m_readBack += m_decoder->read().duration();
    });
    connect(m_decoder.get(), &QAudioDecoder::finished, this, [this]() {
        const qint64 length = m_total / (m_channels * 2) * 1000000 / m_sampleRate;
        finish(qAbs(length - m_readBack) < 1000000 && m_readBack > 0);
    }, Qt::QueuedConnection);
    connect(m_decoder.get(), qOverload<QAudioDecoder::Error>(&QAudioDecoder::error),
            this, [this]() { finish(false); }, Qt::QueuedConnection);
    m_decoder->start();
}

void AACSmallCopy::finish(bool good)
{
    if (m_finished)
        return;
    m_finished = true;
    // Lets go of both files first, so that the new one can be given its real name
    QMetaObject::invokeMethod(this, [this, good]() {
        m_decoder.reset();
        m_recorder.reset();
        m_input.reset();
        m_session.reset();
        m_from.close();
        emit finished(good);
    }, Qt::QueuedConnection);
}
