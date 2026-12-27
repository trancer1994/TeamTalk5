#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

// The older SAPI voices of Windows, which many blind people have bought and are used to.
// Without Qt, because AACVoiceHelper uses it too: that is a small 32-bit program for the voices
// that are only made for 32-bit programs. See voicehelper/main.cpp.

struct AACSapiVoice
{
    enum Gender { Unknown, Female, Male };
    std::wstring id;
    std::wstring name;
    std::wstring locale; // like "en-GB"
    int gender = Unknown;
};

struct AACSapiWord
{
    int start = 0;  // in the text
    int length = 0;
    int frame = 0;  // in the sound, counted from the first piece
};

// 16-bit sound with one channel
struct AACSapiPiece
{
    std::vector<short> sound;
    int sampleRate = 0;
    std::vector<AACSapiWord> words;
};

// Gets each piece as soon as there is one, and also empty ones while the voice is busy.
// Its answer is whether the rest is still needed.
using AACSapiGive = std::function<bool(const AACSapiPiece& piece)>;

std::vector<AACSapiVoice> aacSapiVoices();

// COM must have been started on the thread that uses this
class AACSapiSpeaker
{
public:
    AACSapiSpeaker();
    ~AACSapiSpeaker();

    // Speed is how many times as fast as the voice's own, and pitch goes from -1 to 1.
    // False if the voice doesn't work.
    bool speak(const std::wstring& text, const std::wstring& voiceId, double speed, double pitch,
               const AACSapiGive& give);

private:
    struct Voice;
    std::unique_ptr<Voice> m_voice;
};

// Some voices send minutes of silence after each sentence. This leaves a second of it.
class AACSapiSilence
{
public:
    void shorten(std::vector<short>& sound, int sampleRate);
    int frame(int before) const; // where a place in the sound is now

private:
    struct Cut { int before; int removed; };
    std::vector<Cut> m_cuts;
    int m_quiet = 0; // how long it has been silent
    int m_count = 0;
    int m_removed = 0;
};
