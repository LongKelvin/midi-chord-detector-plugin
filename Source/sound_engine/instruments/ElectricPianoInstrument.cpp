#include "ElectricPianoInstrument.h"
#include "../dsp/DspUtils.h"
#include "../dsp/SineTable.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace Sound {

namespace {

struct EPianoPreset
{
    const char* name;
    float bodyIndex;          ///< body pair modulation index at full velocity
    float bodyIndexSustain;   ///< index floor the body settles to
    float bodyIndexDecay;     ///< seconds
    float tineLevel;          ///< tine ping level relative to body
    float tineRatio;          ///< tine modulator frequency ratio
    float tineIndex;          ///< tine modulation index
    float tineDecay;          ///< seconds
    float decayScale;         ///< > 1 = longer sustain
    float fastPortion;        ///< part of the envelope that drops quickly after the attack
    float fastDecay;          ///< seconds
    float drive;              ///< pickup saturation drive
    float asymmetry;          ///< saturation bias (0 = symmetric/odd harmonics)
    float release;            ///< damper release time constant, seconds
    float gain;
    float tremoloRate;        ///< Hz
    float tremoloDepth;       ///< 0..1
    bool  autoPan;            ///< stereo auto-pan instead of mono tremolo
};

constexpr std::array<EPianoPreset, 4> kPresets {{
    // name                  bIdx  bSus  bDec  tLvl  tRat   tIdx  tDec   dScl  fast  fDec  drive asym  rel    gain  tRate tDepth pan
    { "Classic Tine EP",     2.0f, 0.35f, 0.35f, 0.30f, 14.0f, 1.4f, 0.050f, 1.00f, 0.35f, 0.25f, 1.3f, 0.35f, 0.12f, 1.00f, 0.0f, 0.00f, false },
    { "Suitcase Tremolo EP", 2.3f, 0.40f, 0.35f, 0.28f, 14.0f, 1.4f, 0.050f, 1.00f, 0.35f, 0.25f, 1.7f, 0.40f, 0.12f, 1.19f, 4.2f, 0.65f, true  },
    { "Bright FM EP",        1.2f, 0.25f, 0.60f, 0.55f, 14.0f, 2.4f, 0.120f, 0.90f, 0.40f, 0.30f, 0.6f, 0.15f, 0.15f, 0.89f, 0.0f, 0.00f, false },
    { "Reed EP",             2.8f, 0.90f, 0.22f, 0.06f,  9.0f, 1.0f, 0.030f, 0.55f, 0.25f, 0.15f, 2.6f, 0.00f, 0.08f, 2.40f, 5.5f, 0.30f, false },
}};

/** Calibrated so a ff 6-note chord peaks around -6 dBFS at 0 dB master volume. */
constexpr float kEPianoLevel = 0.106f;

const EPianoPreset& presetAt (int index) noexcept
{
    return kPresets[static_cast<size_t> (std::clamp (index, 0, static_cast<int> (kPresets.size()) - 1))];
}

class EPianoVoice final : public Voice
{
public:
    float getLevel() const noexcept override { return (ampFast_ + ampSlow_) * releaseGain_ * velAmp_; }

protected:
    void onStart (int note, float velocity, int presetIndex) noexcept override
    {
        const auto& p = presetAt (presetIndex);
        const double sr = sampleRate_;
        const double f0 = dsp::midiToHz (note);
        const double limit = 0.45 * sr;
        const float v = std::clamp (velocity, 0.001f, 1.0f);

        phase_ = 0.0f;
        inc_ = static_cast<float> (f0 / sr);

        // Body pair: keep the dominant sidebands (~ (I + 2) * f0) below the limit.
        const double maxBodyIndex = std::max (0.0, limit / f0 - 2.0);
        idxDyn_ = static_cast<float> (std::min (static_cast<double> (p.bodyIndex) * std::pow (v, 1.2), maxBodyIndex));
        idxSus_ = static_cast<float> (std::min (static_cast<double> (p.bodyIndexSustain), maxBodyIndex));
        idxCoef_ = dsp::decayCoef (p.bodyIndexDecay, sr);

        // Tine pair: carrier f0, modulator tineRatio * f0. Upper sideband ~ f0 (1 + ratio (I + 1)).
        tinePhase_ = 0.0f;
        tineInc_ = static_cast<float> (f0 * p.tineRatio / sr);
        double tineIdx = p.tineIndex;
        double tineLvl = p.tineLevel * (0.3 + 0.7 * v);
        if (f0 * (1.0 + p.tineRatio) >= limit)
        {
            tineLvl = 0.0;
            tineIdx = 0.0;
        }
        else
        {
            const double maxIdx = (limit / f0 - 1.0) / p.tineRatio - 1.0;
            tineIdx = std::clamp (tineIdx, 0.0, std::max (0.0, maxIdx));
        }
        tineIdx_ = static_cast<float> (tineIdx / dsp::kTwoPi);
        tineEnv_ = static_cast<float> (tineLvl);
        tineCoef_ = dsp::decayCoef (p.tineDecay, sr);

        // Amplitude: fast initial drop + long, pitch-dependent decay.
        const double slowTau = std::clamp (p.decayScale * 3.5 * std::pow (2.0, -(note - 36) / 28.0), 0.3, 8.0);
        ampFast_ = p.fastPortion;
        ampSlow_ = 1.0f - p.fastPortion;
        fastCoef_ = dsp::decayCoef (p.fastDecay, sr);
        slowCoef_ = dsp::decayCoef (slowTau, sr);
        releaseGain_ = 1.0f;
        releaseCoef_ = 1.0f;
        releaseTarget_ = dsp::decayCoef (p.release, sr);

        attackLen_ = std::max (1, static_cast<int> (0.0015 * sr));
        attackPos_ = 0;

        velAmp_ = static_cast<float> (std::pow (10.0, -std::pow (1.0 - v, 1.5) * 36.0 / 20.0));   // ~36 dB range

        // Pickup saturation, normalised to unity small-signal gain.
        drive_ = p.drive;
        bias_ = p.asymmetry;
        satOffset_ = dsp::fastTanh (drive_ * bias_);
        const float eps = 1.0e-3f;
        const float slope = (dsp::fastTanh (drive_ * (bias_ + eps)) - dsp::fastTanh (drive_ * (bias_ - eps))) / (2.0f * eps);
        satNorm_ = slope > 1.0e-6f ? 1.0f / slope : 1.0f;

        outGain_ = p.gain * kEPianoLevel;

        const double pos = std::clamp ((note - 60.0) / 48.0, -1.0, 1.0) * 0.15;
        const double angle = (pos + 1.0) * dsp::kPi * 0.25;
        panL_ = static_cast<float> (std::cos (angle) * 1.41421356);
        panR_ = static_cast<float> (std::sin (angle) * 1.41421356);
    }

    void onRelease() noexcept override { releaseCoef_ = releaseTarget_; }

    void onKill() noexcept override
    {
        ampFast_ = ampSlow_ = 0.0f;
        releaseGain_ = 0.0f;
    }

    bool renderVoice (float* left, float* right, int numSamples) noexcept override
    {
        constexpr float kInvTwoPi = 0.15915494309f;

        for (int n = 0; n < numSamples; ++n)
        {
            const float mod = dsp::sin01 (phase_);
            const float body = dsp::sin01 (phase_ + (idxDyn_ + idxSus_) * kInvTwoPi * mod);
            const float tine = tineEnv_ > 1.0e-6f
                                 ? tineEnv_ * dsp::sin01 (phase_ + tineIdx_ * dsp::sin01 (tinePhase_))
                                 : 0.0f;

            float att = 1.0f;
            if (attackPos_ < attackLen_)
                att = static_cast<float> (++attackPos_) / static_cast<float> (attackLen_);

            const float env = (ampFast_ + ampSlow_) * releaseGain_ * att;
            const float x = env * (body + tine) * velAmp_;
            const float y = (dsp::fastTanh (drive_ * (x + bias_)) - satOffset_) * satNorm_;
            const float out = y * outGain_;

            left[n] += out * panL_;
            right[n] += out * panR_;

            phase_ += inc_;
            if (phase_ >= 1.0f) phase_ -= 1.0f;
            tinePhase_ += tineInc_;
            if (tinePhase_ >= 1.0f) tinePhase_ -= std::floor (tinePhase_);

            idxDyn_ *= idxCoef_;
            tineEnv_ *= tineCoef_;
            ampFast_ *= fastCoef_;
            ampSlow_ *= slowCoef_;
            releaseGain_ *= releaseCoef_;
        }

        // Flush decayed envelopes to exact zero (avoids denormal slow-down).
        if (idxDyn_ < 1.0e-7f)  idxDyn_ = 0.0f;
        if (tineEnv_ < 1.0e-7f) tineEnv_ = 0.0f;
        if (ampFast_ < 1.0e-7f) ampFast_ = 0.0f;

        return (ampFast_ + ampSlow_) * releaseGain_ > 1.0e-4f;   // -80 dB
    }

private:
    float phase_ = 0.0f, inc_ = 0.0f;
    float idxDyn_ = 0.0f, idxSus_ = 0.0f, idxCoef_ = 1.0f;
    float tinePhase_ = 0.0f, tineInc_ = 0.0f, tineIdx_ = 0.0f, tineEnv_ = 0.0f, tineCoef_ = 0.0f;
    float ampFast_ = 0.0f, ampSlow_ = 0.0f, fastCoef_ = 0.0f, slowCoef_ = 0.0f;
    float releaseGain_ = 0.0f, releaseCoef_ = 1.0f, releaseTarget_ = 0.0f;
    int attackLen_ = 1, attackPos_ = 0;
    float velAmp_ = 1.0f;
    float drive_ = 1.0f, bias_ = 0.0f, satOffset_ = 0.0f, satNorm_ = 1.0f;
    float outGain_ = 1.0f, panL_ = 1.0f, panR_ = 1.0f;
};

} // namespace

ElectricPianoInstrument::ElectricPianoInstrument() : Instrument (kPolyphony, kReserveVoices) {}

int ElectricPianoInstrument::getNumPresets() const noexcept { return static_cast<int> (kPresets.size()); }

const char* ElectricPianoInstrument::getPresetName (int index) const noexcept
{
    return (index >= 0 && index < getNumPresets()) ? kPresets[static_cast<size_t> (index)].name : "";
}

std::unique_ptr<Voice> ElectricPianoInstrument::createVoice() { return std::make_unique<EPianoVoice>(); }

void ElectricPianoInstrument::postProcess (float* left, float* right, int numSamples) noexcept
{
    const auto& p = presetAt (preset_);
    if (p.tremoloDepth <= 0.0f || p.tremoloRate <= 0.0f)
        return;

    const double inc = p.tremoloRate / sampleRate_;
    const float depth = p.tremoloDepth;

    for (int i = 0; i < numSamples; ++i)
    {
        const float lfo = dsp::sin01 (static_cast<float> (lfoPhase_));
        if (p.autoPan)
        {
            left[i]  *= 1.0f - depth * 0.5f * (1.0f + lfo);
            right[i] *= 1.0f - depth * 0.5f * (1.0f - lfo);
        }
        else
        {
            const float g = 1.0f - depth * 0.5f * (1.0f + lfo);
            left[i] *= g;
            right[i] *= g;
        }
        lfoPhase_ += inc;
        if (lfoPhase_ >= 1.0)
            lfoPhase_ -= 1.0;
    }
}

} // namespace Sound
