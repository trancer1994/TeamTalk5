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

#ifndef NOISEGATE_H
#define NOISEGATE_H

#include <array>
#include <cstddef>

// Silences the microphone while nobody is speaking.
//
// There is nothing to configure. The gate learns how loud the room is and
// opens for whatever is louder. It only turns the sound down, it never stops
// the transmission, so somebody who needs a long time between words is not
// cut off.
class NoiseGate
{
public:
    void Reset() { *this = NoiseGate(); }

    // 'samples' is the number of samples for each channel
    void Process(short* buffer, int samples, int channels, int samplerate);

    bool IsOpen() const { return m_open; }

private:
    void Learn(float level, float msec);
    float OpenLevel() const;

    // quietest level in each of the latest periods
    static constexpr std::size_t PERIODS = 6;
    std::array<float, PERIODS> m_quietest{};
    std::size_t m_periods = 0; // number of periods which have been completed
    float m_period_msec = 0;
    float m_period_quietest = 0;

    float m_level = -100.f; // smoothed level in dB
    float m_open_msec = 0;  // time left before the gate may close
    float m_gain = 0;
    bool m_open = false;
};

#endif
