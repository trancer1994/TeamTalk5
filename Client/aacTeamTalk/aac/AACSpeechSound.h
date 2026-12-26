#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

class QObject;

// A message turned into sound instead of being played, so that it can go into the channel.
// The sound is 16-bit. It is empty if this device can't do that.
using AACSpeechSoundReady = std::function<void(const QByteArray& pcm, int sampleRate, int channels)>;

// Rate and pitch are the same as in AACSpeechConfig. The answer comes later, on the thread of
// "context", and not at all if that has gone.
void makeAACSpeechSound(const QString& text, const QString& voiceName, double rate, double pitch,
                        QObject* context, AACSpeechSoundReady ready);
