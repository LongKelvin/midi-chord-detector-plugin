#pragma once

namespace Sound::dsp {

/**
 * Shared 4096-point sine lookup with linear interpolation (~1e-6 error).
 * The table is filled during static initialisation (SineTable.cpp), i.e.
 * before any audio callback can run — lookups are lock- and allocation-free.
 */
constexpr int kSineTableSize = 4096;
extern float gSineTable[kSineTableSize + 2];   // filled during static initialisation

/** sin(2*pi*phase) for any finite phase (in cycles). */
inline float sin01 (float phase) noexcept
{
    int ip = static_cast<int> (phase);
    if (phase < static_cast<float> (ip))
        --ip;
    const float frac = phase - static_cast<float> (ip);     // [0, 1]
    const float pos = frac * static_cast<float> (kSineTableSize);
    const int i = static_cast<int> (pos);
    const float f = pos - static_cast<float> (i);
    const float a = gSineTable[i];
    return a + f * (gSineTable[i + 1] - a);
}

} // namespace Sound::dsp
