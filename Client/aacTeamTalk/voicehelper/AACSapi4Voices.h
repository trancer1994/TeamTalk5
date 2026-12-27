#pragma once

#include "AACSapiVoices.h"

// Voices from the days of Windows 95 and 98, such as the first Microsoft ones, TruVoice and
// ViaVoice. They need SAPI 4 to be installed, and only work in 32-bit programs, so this is only
// in AACVoiceHelper. It must stay on one thread, and that thread must read its window messages.
//
// Not tried with a real voice yet, because SAPI 4 was not on the computer where it was written.

std::vector<AACSapiVoice> aacSapi4Voices();

class AACSapi4Speaker
{
public:
    AACSapi4Speaker();
    ~AACSapi4Speaker();

    // The same as AACSapiSpeaker::speak
    bool speak(const std::wstring& text, const std::wstring& voiceId, double speed, double pitch,
               const AACSapiGive& give);

private:
    struct Voice;
    std::unique_ptr<Voice> m_voice;
};
