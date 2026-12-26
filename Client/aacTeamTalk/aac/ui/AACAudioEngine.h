#pragma once
#include <QObject>
#include <QAudioSink>
#include <QBuffer>
#include <QString>

class AACAudioEngine : public QObject
{
    Q_OBJECT

public:
    explicit AACAudioEngine(QObject* parent = nullptr);

    void playPcm(const QByteArray& pcm, int sampleRate, int channels, bool fatigueMode);
    // Plays part of a recording straight from the disk, however long it is. Without a length,
    // it plays to the end. False if there is nothing to play.
    bool playFile(const QString& path, qint64 start, qint64 length, bool fatigueMode);
    bool isPlaying() const { return m_output != nullptr; }
    bool isPaused() const;
    void stop();
    void pause();
    void resume();

signals:
    // Playing, pausing, going on or stopping, also when the sound has come to its end
    void playingChanged();

private:
    void play(QIODevice* sound, int sampleRate, int channels, bool fatigueMode);

    QAudioSink*   m_output = nullptr;
    QIODevice*    m_sound = nullptr;
};
