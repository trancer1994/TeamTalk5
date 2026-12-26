#pragma once

#include <QByteArray>
#include <QFile>
#include <QObject>
#include <QString>
#include <memory>

class QAudioBufferInput;
class QAudioDecoder;
class QMediaCaptureSession;
class QMediaRecorder;

// A sound file that is written while people talk. Nothing is kept in memory, and the file
// can be played even if the app or the computer stops in the middle of it.
class AACRecordingFile
{
public:
    static constexpr int HeaderSize = 44;
    // The most that this kind of file can hold is a little over this
    static constexpr qint64 MostBytes = 4000000000LL;

    AACRecordingFile() = default;
    ~AACRecordingFile() { close(); }

    bool open(const QString& path, int sampleRate, int channels);
    // False if it could not be written, such as when the disk is full
    bool write(const QByteArray& pcm);
    bool close();
    bool isOpen() const { return m_file.isOpen(); }
    bool isFull() const { return m_bytes >= MostBytes; }

    qint64 bytes() const { return m_bytes; }
    int sampleRate() const { return m_sampleRate; }
    int channels() const { return m_channels; }

    static QByteArray header(qint64 bytes, int sampleRate, int channels);

    // What a finished file holds. False if it is not one of ours.
    struct Sound {
        int sampleRate = 0;
        int channels = 0;
        qint64 bytes = 0;
        int bytesPerSecond() const { return sampleRate * channels * 2; }
    };
    static bool read(const QString& path, Sound* sound);
    // Copies part of a recording into a file of its own. Without an end, up to the end.
    static bool copyPart(const QString& from, const QString& to, qint64 start = 0, qint64 end = -1);
    // The rest of the length and header, for a recording that was cut off
    static bool repair(const QString& path);

private:
    bool writeHeader();

    QFile m_file;
    int m_sampleRate = 0;
    int m_channels = 0;
    qint64 m_bytes = 0;
    qint64 m_bytesInHeader = 0;
};

// Makes a small copy of a recording, for sending to people or for devices without much room.
// It is an MP3 where the computer can make one, and otherwise an M4A.
class AACSmallCopy : public QObject
{
    Q_OBJECT
public:
    explicit AACSmallCopy(QObject* parent = nullptr);
    ~AACSmallCopy() override;

    // "mp3" or "m4a", or nothing if this computer can't make either
    static QString suffix();

    void start(const QString& from, const QString& to);

signals:
    void progress(int percent);
    // Sent once. Only a copy that has been read back and is as long as the recording is good.
    void finished(bool good);

private:
    void feed();
    void check();
    void finish(bool good);

    QFile m_from;
    QString m_to;
    int m_sampleRate = 0;
    int m_channels = 0;
    qint64 m_total = 0;
    qint64 m_sent = 0;
    int m_percent = -1;
    bool m_endSent = false;
    bool m_finished = false;
    qint64 m_readBack = 0; // microseconds
    // Taken apart in this order: what uses the others goes first
    std::unique_ptr<QAudioDecoder> m_decoder;
    std::unique_ptr<QMediaRecorder> m_recorder;
    std::unique_ptr<QAudioBufferInput> m_input;
    std::unique_ptr<QMediaCaptureSession> m_session;
};
