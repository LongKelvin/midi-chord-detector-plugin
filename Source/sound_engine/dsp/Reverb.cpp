#include "Reverb.h"
#include <algorithm>

namespace Sound::dsp {

namespace {
// Classic tunings at 44.1 kHz; the right channel is offset by kStereoSpread.
constexpr int kCombTunings[]    = { 1116, 1188, 1277, 1356, 1422, 1491, 1557, 1617 };
constexpr int kAllpassTunings[] = { 556, 441, 341, 225 };
constexpr int kStereoSpread = 23;
} // namespace

void Reverb::prepare (double sampleRate)
{
    const double scale = (sampleRate > 0.0 ? sampleRate : 44100.0) / 44100.0;
    auto len = [scale] (int samples) { return static_cast<size_t> (std::max (1.0, samples * scale)); };

    for (size_t i = 0; i < kNumCombs; ++i)
    {
        combL_[i].buffer.assign (len (kCombTunings[i]), 0.0f);
        combR_[i].buffer.assign (len (kCombTunings[i] + kStereoSpread), 0.0f);
    }
    for (size_t i = 0; i < kNumAllpasses; ++i)
    {
        allpassL_[i].buffer.assign (len (kAllpassTunings[i]), 0.0f);
        allpassR_[i].buffer.assign (len (kAllpassTunings[i] + kStereoSpread), 0.0f);
    }
    clear();
}

void Reverb::clear() noexcept
{
    for (auto* combs : { &combL_, &combR_ })
        for (auto& c : *combs)
        {
            std::fill (c.buffer.begin(), c.buffer.end(), 0.0f);
            c.index = 0;
            c.store = 0.0f;
        }
    for (auto* aps : { &allpassL_, &allpassR_ })
        for (auto& a : *aps)
        {
            std::fill (a.buffer.begin(), a.buffer.end(), 0.0f);
            a.index = 0;
        }
}

void Reverb::setParameters (float roomSize, float damping, float width) noexcept
{
    roomSize = std::clamp (roomSize, 0.0f, 1.0f);
    damping = std::clamp (damping, 0.0f, 1.0f);
    width = std::clamp (width, 0.0f, 1.0f);

    feedback_ = roomSize * 0.28f + 0.7f;
    damp1_ = damping * 0.4f;
    damp2_ = 1.0f - damp1_;
    wet1_ = width * 0.5f + 0.5f;
    wet2_ = (1.0f - width) * 0.5f;
}

} // namespace Sound::dsp
