#pragma once

#include <QByteArray>
#include <QList>
#include <QLocale>
#include <QString>
#include <functional>
#include <memory>

class QObject;

// A voice on this device
struct AACVoice
{
    QString id;       // how its own system finds it
    QString name;
    QLocale locale;
    QString details;  // for example "Female", in words because it is also said aloud
    QString system;   // which speech system it belongs to
};

// A message turned into sound instead of being played, so that it can go into the channel.
// The sound is 16-bit. It is empty if this device can't do that.
using AACSpeechSoundReady = std::function<void(const QByteArray& pcm, int sampleRate, int channels)>;

// How many times as fast as the voice's own speed. The rate goes from -1, half as fast, through
// 0, its own speed, to 1, three and a half times as fast. Near 0 a step is the same size in both
// directions, and the steps grow towards the fast end for people who listen very fast.
double aacSpeechSpeed(double rate);

// Rate and pitch are the same as in AACSpeechConfig. The answer comes later, on the thread of
// "context", and not at all if that has gone.
void makeAACSpeechSound(const QString& text, const AACVoice& voice, double rate, double pitch,
                        QObject* context, AACSpeechSoundReady ready);

#if defined(Q_OS_WIN)

// A piece of speech as Windows makes it: 16-bit, one channel
struct AACSpeechPiece
{
    struct Word {
        int start = 0;  // in the text
        int length = 0;
        int frame = 0;  // in the sound, counted from the first piece
    };
    QByteArray pcm;
    int sampleRate = 0;
    QList<Word> words;
    bool last = false;
    bool failed = false; // no voice could say it
};

// Every voice Windows has. The newer ones come first in each language, then the older SAPI ones,
// which many blind people have bought and are used to, also those only made for 32-bit programs. The computer's own language goes before
// the others, and its own voice before everything.
QList<AACVoice> aacWindowsVoices();

// Makes speech on a thread of its own. Only the newest text is made, as it would cut off
// the ones before it. "ready" is called on that thread for each piece, so that a long message
// starts as soon as a short one.
class AACSpeechMaker
{
public:
    using Ready = std::function<void(int number, const AACSpeechPiece& piece)>;
    explicit AACSpeechMaker(Ready ready);
    ~AACSpeechMaker();

    void make(int number, const QString& text, const AACVoice& voice, double rate, double pitch);
    void cancel();

private:
    struct Worker;
    std::unique_ptr<Worker> m_worker;
};

#else

// The same as aacSpeechSpeed for Qt, where every speech engine counts speed in its own way.
// None of these has been measured yet, so this is the middle half of what they can do.
inline double aacQtSpeechRate(double rate) { return qBound(-1.0, rate, 1.0) * 0.5; }

#endif
