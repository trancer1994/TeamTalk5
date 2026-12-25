/*
 * Copyright (c) 2005-2018, BearWare.dk
 *
 * Contact Information:
 *
 * Bjoern D. Rasmussen
 * Kirketoften 5
 * DK-8260 Viby J
 * Denmark
 * Email: contact@bearware.dk
 * Phone: +45 20 20 54 59
 * Web: http://www.bearware.dk
 *
 * This source code is part of the TeamTalk SDK owned by
 * BearWare.dk. Use of this file, or its compiled unit, requires a
 * TeamTalk SDK License Key issued by BearWare.dk.
 *
 * The TeamTalk SDK License Agreement along with its Terms and
 * Conditions are outlined in the file License.txt included with the
 * TeamTalk SDK distribution.
 *
 */

#include "NoiseGate.h"

#include <algorithm>
#include <cmath>

namespace {

// Levels are in dB where 0 is the loudest possible
constexpr float SILENCE = -100.f;
// How much louder than the room a sound must be to open the gate
constexpr float ABOVE_ROOM = 10.f;
// The gate always opens for sounds louder than this, also in a noisy room
constexpr float ALWAYS_OPEN = -38.f;
// The gate never opens for sounds quieter than this
constexpr float NEVER_OPEN = -62.f;
// An open gate stays open for sounds slightly below the opening level
constexpr float HYSTERESIS = 4.f;

constexpr float BLOCK_MSEC = 5.f;
constexpr float PERIOD_MSEC = 500.f;
constexpr float HOLD_MSEC = 500.f;   // don't cut off the end of words
constexpr float CLOSE_MSEC = 150.f;  // fade out
constexpr float SMOOTH_MSEC = 50.f;

float Level(const short* buffer, int samples, int channels)
{
    // the loudest channel decides, a microphone may only be in one of them
    double loudest = 0;
    for (int c = 0; c < channels; ++c)
    {
        double sum = 0;
        for (int i = 0; i < samples; ++i)
        {
            double const s = buffer[(i * channels) + c];
            sum += s * s;
        }
        loudest = std::max(loudest, sum / samples);
    }
    if (loudest <= 0)
        return SILENCE;
    return std::max(SILENCE, static_cast<float>(10. * std::log10(loudest / (32768. * 32768.))));
}

void Fade(short* buffer, int samples, int channels, float from, float to)
{
    if (from == 1.f && to == 1.f)
        return;

    for (int i = 0; i < samples; ++i)
    {
        float const gain = from + ((to - from) * static_cast<float>(i + 1) / static_cast<float>(samples));
        for (int c = 0; c < channels; ++c)
        {
            short& s = buffer[(i * channels) + c];
            s = static_cast<short>(std::lround(static_cast<float>(s) * gain));
        }
    }
}

} // namespace

float NoiseGate::OpenLevel() const
{
    // until the room is known only the quietest sounds are removed
    if (m_periods < PERIODS)
        return NEVER_OPEN;

    float const room = *std::ranges::min_element(m_quietest);
    return std::clamp(room + ABOVE_ROOM, NEVER_OPEN, ALWAYS_OPEN);
}

void NoiseGate::Learn(float level, float msec)
{
    // Speech has short pauses, so the quietest moment is the room itself
    if (m_periods == 0 && m_period_msec == 0)
        m_level = level; // first sound
    m_level += (level - m_level) * std::min(1.f, msec / SMOOTH_MSEC);
    m_period_quietest = std::min(m_period_quietest, m_level);
    m_period_msec += msec;
    if (m_period_msec >= PERIOD_MSEC)
    {
        m_quietest[m_periods % PERIODS] = m_period_quietest;
        // keep counting without ever going back to "unknown room"
        m_periods = m_periods + 1 < 2 * PERIODS ? m_periods + 1 : PERIODS;
        m_period_quietest = 0;
        m_period_msec = 0;
    }
}

void NoiseGate::Process(short* buffer, int samples, int channels, int samplerate)
{
    if (buffer == nullptr || samples <= 0 || channels <= 0 || samplerate <= 0)
        return;

    int const block = std::max(1, static_cast<int>(static_cast<float>(samplerate) * BLOCK_MSEC / 1000.f));

    for (int pos = 0; pos < samples; pos += block)
    {
        int const n = std::min(block, samples - pos);
        float const msec = 1000.f * static_cast<float>(n) / static_cast<float>(samplerate);
        short* const cur = &buffer[pos * channels];

        float const level = Level(cur, n, channels);
        float const openlevel = OpenLevel();
        Learn(level, msec);

        if (level >= (m_open ? openlevel - HYSTERESIS : openlevel))
        {
            m_open = true;
            m_open_msec = HOLD_MSEC;
        }
        else if (m_open)
        {
            m_open_msec -= msec;
            m_open = m_open_msec > 0;
        }

        float const from = m_gain;
        m_gain = m_open ? 1.f : std::max(0.f, m_gain - (msec / CLOSE_MSEC));
        Fade(cur, n, channels, from, m_gain);
    }
}
