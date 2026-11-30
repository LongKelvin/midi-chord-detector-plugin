#pragma once

// Small real-time-safe DSP helpers shared by the instruments and the engine.
// All header-only, no allocation, no JUCE.

#include <cmath>
#include <cstdint>

namespace Sound::dsp {

constexpr double kPi    = 3.14159265358979323846;
constexpr double kTwoPi = 6.28318530717958647692;

inline double midiToHz (double note) noexcept { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
inline float  dbToGain (float dB) noexcept    { return std::pow (10.0f, dB / 20.0f); }

/** Per-sample multiplier for an exponential decay with time constant tau (seconds). */
inline float decayCoef (double tauSeconds, double sampleRate) noexcept
{
    return tauSeconds <= 0.0 ? 0.0f : static_cast<float> (std::exp (-1.0 / (tauSeconds * sampleRate)));
}

/** Rational tanh approximation, exact at 0, saturates to +-1 beyond |x| = 3. */
inline float fastTanh (float x) noexcept
{
    if (x > 3.0f)  return 1.0f;
    if (x < -3.0f) return -1.0f;
    const float x2 = x * x;
    return x * (27.0f + x2) / (27.0f + 9.0f * x2);
}

/** xorshift32 white noise in [-1, 1). */
class Random
{
public:
    explicit Random (uint32_t seed = 0x12345678u) noexcept : state_ (seed != 0 ? seed : 1u) {}
    void seed (uint32_t s) noexcept { state_ = s != 0 ? s : 1u; }

    uint32_t nextU32() noexcept
    {
        state_ ^= state_ << 13;
        state_ ^= state_ >> 17;
        state_ ^= state_ << 5;
        return state_;
    }

    float nextBipolar() noexcept
    {
        return static_cast<float> (nextU32() >> 8) * (2.0f / 16777216.0f) - 1.0f;
    }

private:
    uint32_t state_;
};

/** Deterministic hash → [0, 1) (for reproducible per-note/per-partial variation). */
inline float hash01 (uint32_t a, uint32_t b) noexcept
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return static_cast<float> (h >> 8) / 16777216.0f;
}

/** RBJ biquad (transposed direct form II). */
class Biquad
{
public:
    void reset() noexcept { z1_ = z2_ = 0.0f; }

    void setBandPass (double freq, double q, double sampleRate) noexcept
    {
        const double w0 = kTwoPi * freq / sampleRate;
        const double alpha = std::sin (w0) / (2.0 * q);
        const double a0 = 1.0 + alpha;
        b0_ = static_cast<float> (alpha / a0);
        b1_ = 0.0f;
        b2_ = static_cast<float> (-alpha / a0);
        a1_ = static_cast<float> (-2.0 * std::cos (w0) / a0);
        a2_ = static_cast<float> ((1.0 - alpha) / a0);
    }

    void setLowPass (double freq, double q, double sampleRate) noexcept
    {
        const double w0 = kTwoPi * freq / sampleRate;
        const double alpha = std::sin (w0) / (2.0 * q);
        const double cw = std::cos (w0);
        const double a0 = 1.0 + alpha;
        b0_ = static_cast<float> ((1.0 - cw) * 0.5 / a0);
        b1_ = static_cast<float> ((1.0 - cw) / a0);
        b2_ = b0_;
        a1_ = static_cast<float> (-2.0 * cw / a0);
        a2_ = static_cast<float> ((1.0 - alpha) / a0);
    }

    float process (float x) noexcept
    {
        const float y = b0_ * x + z1_;
        z1_ = b1_ * x - a1_ * y + z2_;
        z2_ = b2_ * x - a2_ * y;
        return y;
    }

private:
    float b0_ = 1.0f, b1_ = 0.0f, b2_ = 0.0f, a1_ = 0.0f, a2_ = 0.0f;
    float z1_ = 0.0f, z2_ = 0.0f;
};

/** One-pole parameter smoother (exponential approach to target). */
class Smoother
{
public:
    void prepare (double sampleRate, double timeSeconds) noexcept { coef_ = decayCoef (timeSeconds, sampleRate); }
    void setTarget (float t) noexcept { target_ = t; }
    void snap() noexcept { value_ = target_; }
    void snapTo (float v) noexcept { value_ = target_ = v; }
    float next() noexcept { value_ = target_ + (value_ - target_) * coef_; return value_; }
    float getTarget() const noexcept { return target_; }
    float getValue() const noexcept { return value_; }
    bool isSettled() const noexcept { return std::abs (value_ - target_) < 1.0e-6f; }

private:
    float coef_ = 0.0f, value_ = 0.0f, target_ = 0.0f;
};

/** First-order DC blocker (~10 Hz). */
class DcBlocker
{
public:
    void prepare (double sampleRate) noexcept { r_ = static_cast<float> (1.0 - kTwoPi * 10.0 / sampleRate); reset(); }
    void reset() noexcept { x1_ = y1_ = 0.0f; }
    float process (float x) noexcept
    {
        const float y = x - x1_ + r_ * y1_;
        x1_ = x;
        y1_ = y;
        return y;
    }

private:
    float r_ = 0.999f, x1_ = 0.0f, y1_ = 0.0f;
};

/** Transparent below 0.9, smoothly approaches (never exceeds) +-1.0 above. */
inline float safetyClip (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.9f)
        return x;
    const float y = 0.9f + 0.1f * fastTanh ((a - 0.9f) * 10.0f);
    return x < 0.0f ? -y : y;
}

} // namespace Sound::dsp
