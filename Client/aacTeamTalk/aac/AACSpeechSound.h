#pragma once

#include <QByteArray>
#include <QString>
#include <functional>

class QObject;

// A message turned into sound instead of being played, so that it can go into the channel.
// The sound is 16-bit. It is empty if this device can't do that.
using AACSpeechSoundReady = std::function<void(const QByteArray& pcm, int sampleRate, int channels)>;

// How many times as fast as the voice's own speed. The rate goes from -1, half as fast, through
// 0, its own speed, to 1, three and a half times as fast. Near 0 a step is the same size in both
// directions, and the steps grow towards the fast end for people who listen very fast.
double aacSpeechSpeed(double rate);
// The same for Qt, where every speech engine counts speed in its own way
double aacQtSpeechRate(double rate, const QString& engine);

// Rate and pitch are the same as in AACSpeechConfig. The answer comes later, on the thread of
// "context", and not at all if that has gone.
void makeAACSpeechSound(const QString& text, const QString& voiceName, double rate, double pitch,
                        QObject* context, AACSpeechSoundReady ready);
