#pragma once

#include "AACSapiVoices.h"

// The app's side of AACVoiceHelper, the small 32-bit program for voices that a 64-bit program
// can't load. It is started when it is first needed, and ends when this has gone.
class AACVoiceHelperLink
{
public:
    AACVoiceHelperLink();
    ~AACVoiceHelperLink();

    struct Voice {
        int system = 0; // AACHelperSystem
        AACSapiVoice voice;
    };
    std::vector<Voice> voices();

    // The same as AACSapiSpeaker::speak. A voice that crashes or gets stuck counts as one that
    // doesn't work, and the next message starts a fresh helper.
    bool speak(int system, const std::wstring& text, const std::wstring& voiceId, double speed, double pitch,
               const AACSapiGive& give);

private:
    struct Helper;
    Helper* helper();

    std::unique_ptr<Helper> m_helper;
    int m_number = 0;
};
