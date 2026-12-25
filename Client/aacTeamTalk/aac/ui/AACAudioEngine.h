#pragma once
#include <QObject>
#include <QAudioSink>
#include <QBuffer>

class AACAudioEngine : public QObject
{
    Q_OBJECT

public:
    explicit AACAudioEngine(QObject* parent = nullptr);

    void playPcm(const QByteArray& pcm, int sampleRate, int channels, bool fatigueMode);
    void stop();
    void pause();
    void resume();

private:
    QAudioSink*   m_output = nullptr;
    QBuffer*      m_buffer = nullptr;
};
