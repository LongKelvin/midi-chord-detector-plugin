#pragma once

#include <array>
#include <vector>

namespace Sound::dsp {

/**
 * Small stereo room reverb (Schroeder/Moorer topology as popularised by
 * Freeverb: 8 damped feedback combs + 4 allpasses per channel, delay lengths
 * scaled to the sample rate). Returns the wet signal only; the caller mixes.
 *
 * prepare() allocates; everything else is real-time safe.
 */
class Reverb
{
public:
    void prepare (double sampleRate);
    void clear() noexcept;

    /** roomSize 0..1 (decay), damping 0..1 (high-frequency absorption), width 0..1. */
    void setParameters (float roomSize, float damping, float width) noexcept;

    /** Wet output for one stereo input sample. */
    void process (float inL, float inR, float& wetL, float& wetR) noexcept
    {
        const float input = (inL + inR) * kInputGain;
        float outL = 0.0f, outR = 0.0f;

        for (size_t i = 0; i < kNumCombs; ++i)
        {
            outL += combL_[i].process (input, feedback_, damp1_, damp2_);
            outR += combR_[i].process (input, feedback_, damp1_, damp2_);
        }
        for (size_t i = 0; i < kNumAllpasses; ++i)
        {
            outL = allpassL_[i].process (outL);
            outR = allpassR_[i].process (outR);
        }

        wetL = outL * wet1_ + outR * wet2_;
        wetR = outR * wet1_ + outL * wet2_;
    }

private:
    static constexpr size_t kNumCombs = 8;
    static constexpr size_t kNumAllpasses = 4;
    static constexpr float kInputGain = 0.015f;

    struct Comb
    {
        std::vector<float> buffer;
        size_t index = 0;
        float store = 0.0f;

        float process (float input, float feedback, float damp1, float damp2) noexcept
        {
            const float out = buffer[index];
            store = out * damp2 + store * damp1;
            buffer[index] = input + store * feedback;
            if (++index >= buffer.size())
                index = 0;
            return out;
        }
    };

    struct Allpass
    {
        std::vector<float> buffer;
        size_t index = 0;

        float process (float input) noexcept
        {
            const float bufOut = buffer[index];
            buffer[index] = input + bufOut * 0.5f;
            if (++index >= buffer.size())
                index = 0;
            return bufOut - input;
        }
    };

    std::array<Comb, kNumCombs> combL_, combR_;
    std::array<Allpass, kNumAllpasses> allpassL_, allpassR_;

    float feedback_ = 0.84f;
    float damp1_ = 0.2f, damp2_ = 0.8f;
    float wet1_ = 1.0f, wet2_ = 0.0f;
};

} // namespace Sound::dsp
