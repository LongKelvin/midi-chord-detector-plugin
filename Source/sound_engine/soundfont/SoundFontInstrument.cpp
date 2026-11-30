#include "SoundFontInstrument.h"
#include "../dsp/DspUtils.h"

#include <algorithm>
#include <array>
#include <cmath>

namespace Sound {

namespace {

constexpr float kSilence = 3.1622777e-5f;   // -90 dB: envelope considered finished
constexpr int kFilterUpdateInterval = 16;    // samples between modulated filter updates

inline float timecentsToSeconds (float tc) noexcept
{
    return std::pow (2.0f, std::clamp (tc, -12000.0f, 8000.0f) / 1200.0f);
}

/** SF2 default modulator: velocity → attenuation (negative concave, 960 cB). */
inline float velocityAttenuationCb (int velocity) noexcept
{
    if (velocity <= 0)
        return 960.0f;
    const float x = -(20.0f / 48.0f) * std::log10 (static_cast<float> (velocity) / 127.0f);
    return 960.0f * std::min (1.0f, x);
}

/** DAHDSR envelope. Volume flavour: decay/release exponential (linear in dB),
    100 dB per decay/release time. Modulation flavour: linear segments. */
class Envelope
{
public:
    enum Stage : uint8_t { Delay, Attack, Hold, Decay, Sustain, Release, Done };

    void startVolume (float delayS, float attackS, float holdS, float decayS, float sustainGain, float releaseS, double sr) noexcept
    {
        exponential_ = true;
        sustain_ = std::clamp (sustainGain, 0.0f, 1.0f);
        decayCoef_ = static_cast<float> (std::pow (10.0, -5.0 / (std::max (0.001f, decayS) * sr)));
        releaseCoef_ = static_cast<float> (std::pow (10.0, -5.0 / (std::max (0.005f, releaseS) * sr)));
        begin (delayS, attackS, holdS, sr);
    }

    void startModulation (float delayS, float attackS, float holdS, float decayS, float sustainLevel, float releaseS, double sr) noexcept
    {
        exponential_ = false;
        sustain_ = std::clamp (sustainLevel, 0.0f, 1.0f);
        decayCoef_ = static_cast<float> (1.0 / (std::max (0.001f, decayS) * sr));     // linear step
        releaseCoef_ = static_cast<float> (1.0 / (std::max (0.001f, releaseS) * sr)); // linear step
        begin (delayS, attackS, holdS, sr);
    }

    void release() noexcept
    {
        if (stage_ != Done)
            stage_ = Release;
    }

    /** Returns the current level, then advances one sample. */
    float next() noexcept
    {
        const float out = level_;
        switch (stage_)
        {
            case Delay:
                if (--counter_ <= 0) { stage_ = Attack; counter_ = attackSamples_; }
                break;
            case Attack:
                level_ += attackStep_;
                if (--counter_ <= 0) { level_ = 1.0f; stage_ = Hold; counter_ = holdSamples_; }
                break;
            case Hold:
                if (--counter_ <= 0) stage_ = Decay;
                break;
            case Decay:
                if (exponential_) level_ *= decayCoef_; else level_ -= decayCoef_;
                if (level_ <= sustain_)
                {
                    level_ = sustain_;
                    stage_ = (exponential_ && sustain_ < kSilence) ? Done : Sustain;
                }
                break;
            case Sustain:
                break;
            case Release:
                if (exponential_)
                {
                    level_ *= releaseCoef_;
                    if (level_ < kSilence) { level_ = 0.0f; stage_ = Done; }
                }
                else
                {
                    level_ -= releaseCoef_;
                    if (level_ <= 0.0f) { level_ = 0.0f; stage_ = Done; }
                }
                break;
            case Done:
                level_ = 0.0f;
                break;
        }
        return out;
    }

    bool isDone() const noexcept { return stage_ == Done; }
    float level() const noexcept { return level_; }

private:
    void begin (float delayS, float attackS, float holdS, double sr) noexcept
    {
        attackSamples_ = std::max (1, static_cast<int> (attackS * sr));
        attackStep_ = 1.0f / static_cast<float> (attackSamples_);
        holdSamples_ = std::max (1, static_cast<int> (holdS * sr));
        counter_ = std::max (1, static_cast<int> (delayS * sr));
        level_ = 0.0f;
        stage_ = Delay;
    }

    Stage stage_ = Done;
    bool exponential_ = true;
    float level_ = 0.0f, attackStep_ = 0.0f, decayCoef_ = 1.0f, sustain_ = 1.0f, releaseCoef_ = 1.0f;
    int counter_ = 0, attackSamples_ = 1, holdSamples_ = 1;
};

class SampleVoice final : public Voice
{
public:
    explicit SampleVoice (const SoundFontInstrument& owner) : owner_ (owner) {}

    float getLevel() const noexcept override
    {
        float m = 0.0f;
        for (int i = 0; i < numLayers_; ++i)
        {
            const auto& L = layers_[static_cast<size_t> (i)];
            if (L.active)
                m = std::max (m, L.vol.level() * std::max (L.gainL, L.gainR));
        }
        return m;
    }

    bool usesExclusiveClass (int cls) const noexcept
    {
        for (int i = 0; i < numLayers_; ++i)
            if (layers_[static_cast<size_t> (i)].active && layers_[static_cast<size_t> (i)].exclusiveClass == cls)
                return true;
        return false;
    }

protected:
    void onStart (int note, float velocity, int presetIndex) noexcept override
    {
        numLayers_ = 0;
        const SoundFont* font = owner_.getFont();
        if (font == nullptr || font->getNumPresets() == 0)
            return;

        data_ = font->getSampleData();
        const int preset = std::clamp (presetIndex, 0, font->getNumPresets() - 1);
        int count = 0;
        const SoundFont::Region* regions = font->getRegions (preset, count);
        const int vel = std::clamp (static_cast<int> (std::lround (velocity * 127.0f)), 1, 127);
        const double sr = sampleRate_;
        const float trim = dsp::dbToGain (SoundFontInstrument::kOutputTrimDb);

        for (int i = 0; i < count && numLayers_ < SoundFontInstrument::kMaxLayers; ++i)
        {
            const auto& r = regions[i];
            if (note < r.keyLo || note > r.keyHi || vel < r.velLo || vel > r.velHi)
                continue;

            auto& L = layers_[static_cast<size_t> (numLayers_++)];
            const int key = r.fixedKey >= 0 ? r.fixedKey : note;
            const int v = r.fixedVelocity >= 0 ? r.fixedVelocity : vel;

            // Pitch.
            const double semis = (key - r.rootKey) * (r.scaleTuning / 100.0) + r.tuneCents / 100.0;
            L.inc = std::min (64.0, std::pow (2.0, semis / 12.0) * r.sampleRate / sr);
            L.pos = r.start;
            L.start = r.start;
            L.end = r.end;
            L.loopStart = r.loopStart;
            L.loopEnd = r.loopEnd;
            L.loopUntilRelease = r.loopMode == 3;
            L.looping = r.loopMode == 1 || r.loopMode == 3;
            L.exclusiveClass = r.exclusiveClass;

            // Level and pan (constant power).
            const float gain = std::pow (10.0f, -(r.attenuationCb + velocityAttenuationCb (v)) / 200.0f) * trim;
            const double angle = (std::clamp (r.pan, -0.5f, 0.5f) + 0.5) * dsp::kPi * 0.5;
            L.gainL = gain * static_cast<float> (std::cos (angle));
            L.gainR = gain * static_cast<float> (std::sin (angle));

            // Envelopes.
            const float keyOffset = static_cast<float> (60 - key);
            L.vol.startVolume (timecentsToSeconds (r.volDelay), timecentsToSeconds (r.volAttack),
                               timecentsToSeconds (r.volHold + r.keyToVolHold * keyOffset),
                               timecentsToSeconds (r.volDecay + r.keyToVolDecay * keyOffset),
                               std::pow (10.0f, -r.volSustainCb / 200.0f),
                               timecentsToSeconds (r.volRelease), sr);

            // Filter (with the SF2 default velocity → cutoff modulator).
            L.fcCents = r.filterFc;
            if (r.filterFc < 13500.0f)
                L.fcCents -= 2400.0f * (1.0f - static_cast<float> (v) / 127.0f);
            L.modToFc = r.modEnvToFilterFc;
            L.filterOn = L.fcCents < 13500.0f || L.modToFc != 0.0f;
            L.filterDynamic = L.modToFc != 0.0f;
            L.q = static_cast<float> (std::max (0.5, std::pow (10.0, (r.filterQ / 10.0 - 3.01) / 20.0)));
            L.filter.reset();
            L.filterCounter = 0;
            if (L.filterDynamic)
                L.mod.startModulation (timecentsToSeconds (r.modDelay), timecentsToSeconds (r.modAttack),
                                       timecentsToSeconds (r.modHold + r.keyToModHold * keyOffset),
                                       timecentsToSeconds (r.modDecay + r.keyToModDecay * keyOffset),
                                       1.0f - r.modSustain / 1000.0f, timecentsToSeconds (r.modRelease), sr);
            if (L.filterOn && ! L.filterDynamic)
                updateFilter (L, 0.0f);

            L.active = true;
        }
    }

    void onRelease() noexcept override
    {
        for (int i = 0; i < numLayers_; ++i)
        {
            auto& L = layers_[static_cast<size_t> (i)];
            L.vol.release();
            if (L.filterDynamic)
                L.mod.release();
            if (L.loopUntilRelease)
                L.looping = false;
        }
    }

    void onKill() noexcept override
    {
        numLayers_ = 0;
    }

    bool renderVoice (float* left, float* right, int numSamples) noexcept override
    {
        bool anyActive = false;
        for (int i = 0; i < numLayers_; ++i)
        {
            auto& L = layers_[static_cast<size_t> (i)];
            if (L.active)
                renderLayer (L, left, right, numSamples);
            anyActive = anyActive || L.active;
        }
        return anyActive;
    }

private:
    struct Layer
    {
        double pos = 0.0, inc = 1.0;
        uint32_t start = 0, end = 0, loopStart = 0, loopEnd = 0;
        bool looping = false, loopUntilRelease = false, active = false;
        int exclusiveClass = 0;
        float gainL = 0.0f, gainR = 0.0f;
        Envelope vol, mod;
        bool filterOn = false, filterDynamic = false;
        float fcCents = 13500.0f, modToFc = 0.0f, q = 0.707f;
        int filterCounter = 0;
        dsp::Biquad filter;
    };

    void updateFilter (Layer& L, float modLevel) const noexcept
    {
        const double cents = L.fcCents + modLevel * L.modToFc;
        const double hz = std::clamp (8.176 * std::pow (2.0, cents / 1200.0), 20.0, std::min (20000.0, 0.45 * sampleRate_));
        L.filter.setLowPass (hz, L.q, sampleRate_);
    }

    float at (const Layer& L, int64_t idx) const noexcept
    {
        if (L.looping && idx >= static_cast<int64_t> (L.loopEnd))
            idx -= static_cast<int64_t> (L.loopEnd - L.loopStart);
        if (idx < static_cast<int64_t> (L.start))
            idx = L.start;
        if (idx >= static_cast<int64_t> (L.end))
            return 0.0f;
        return static_cast<float> (data_[idx]) * (1.0f / 32768.0f);
    }

    void renderLayer (Layer& L, float* left, float* right, int numSamples) noexcept
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const auto i = static_cast<int64_t> (L.pos);
            const float t = static_cast<float> (L.pos - static_cast<double> (i));

            float xm1, x0, x1, x2;
            const int64_t limit = L.looping ? static_cast<int64_t> (L.loopEnd) : static_cast<int64_t> (L.end);
            if (i - 1 >= static_cast<int64_t> (L.start) && i + 2 < limit)
            {
                const int16_t* p = data_ + i;
                constexpr float k = 1.0f / 32768.0f;
                xm1 = p[-1] * k; x0 = p[0] * k; x1 = p[1] * k; x2 = p[2] * k;
            }
            else
            {
                xm1 = at (L, i - 1); x0 = at (L, i); x1 = at (L, i + 1); x2 = at (L, i + 2);
            }

            // 4-point, 3rd-order Hermite interpolation.
            const float c1 = 0.5f * (x1 - xm1);
            const float c2 = xm1 - 2.5f * x0 + 2.0f * x1 - 0.5f * x2;
            const float c3 = 0.5f * (x2 - xm1) + 1.5f * (x0 - x1);
            float x = ((c3 * t + c2) * t + c1) * t + x0;

            if (L.filterOn)
            {
                if (L.filterDynamic)
                {
                    const float m = L.mod.next();
                    if (--L.filterCounter <= 0)
                    {
                        updateFilter (L, m);
                        L.filterCounter = kFilterUpdateInterval;
                    }
                }
                x = L.filter.process (x);
            }

            const float env = L.vol.next();
            left[n] += x * env * L.gainL;
            right[n] += x * env * L.gainR;

            L.pos += L.inc;
            if (L.looping)
            {
                const double loopEnd = L.loopEnd;
                const double loopLen = static_cast<double> (L.loopEnd - L.loopStart);
                while (L.pos >= loopEnd)
                    L.pos -= loopLen;
            }
            else if (L.pos >= static_cast<double> (L.end))
            {
                L.active = false;
                return;
            }

            if (L.vol.isDone())
            {
                L.active = false;
                return;
            }
        }
    }

    const SoundFontInstrument& owner_;
    const int16_t* data_ = nullptr;
    std::array<Layer, SoundFontInstrument::kMaxLayers> layers_ {};
    int numLayers_ = 0;
};

} // namespace

SoundFontInstrument::SoundFontInstrument() : Instrument (kPolyphony, kReserveVoices) {}

SoundFontInstrument::~SoundFontInstrument() = default;

int SoundFontInstrument::getNumPresets() const noexcept
{
    return font_ != nullptr ? font_->getNumPresets() : 0;
}

const char* SoundFontInstrument::getPresetName (int index) const noexcept
{
    return font_ != nullptr ? font_->getPresetName (index).c_str() : "";
}

void SoundFontInstrument::setPreset (int index) noexcept
{
    preset_ = std::max (0, index);
}

void SoundFontInstrument::setSoundFont (std::shared_ptr<const SoundFont> font)
{
    handoff_.post (std::make_unique<Holder> (Holder { std::move (font) }));
}

void SoundFontInstrument::collectGarbage()
{
    handoff_.collectGarbage();
}

bool SoundFontInstrument::updateFont() noexcept
{
    if (! handoff_.hasPending())
        return false;

    if (! handoff_.update())
        return false;   // retired slot still occupied; try again next block

    // Voices point into the old font's sample data, which the message thread
    // may now free at any time: silence them before anything renders again.
    // (kill() never dereferences sample data.)
    pool().killVoices();

    const Holder* holder = handoff_.get();
    font_ = holder != nullptr ? holder->font.get() : nullptr;
    fontActive_.store (font_ != nullptr, std::memory_order_release);
    return true;
}

std::unique_ptr<Voice> SoundFontInstrument::createVoice()
{
    return std::make_unique<SampleVoice> (*this);
}

void SoundFontInstrument::beforeNoteOn (int slot, int note, float velocity) noexcept
{
    if (font_ == nullptr || font_->getNumPresets() == 0)
        return;

    int count = 0;
    const auto* regions = font_->getRegions (std::min (preset_, font_->getNumPresets() - 1), count);
    const int vel = std::clamp (static_cast<int> (std::lround (velocity * 127.0f)), 1, 127);

    for (int i = 0; i < count; ++i)
    {
        const auto& r = regions[i];
        if (r.exclusiveClass == 0 || note < r.keyLo || note > r.keyHi || vel < r.velLo || vel > r.velHi)
            continue;

        auto& p = pool();
        for (int v = 0; v < p.getNumVoices(); ++v)
        {
            auto* voice = static_cast<SampleVoice*> (p.getVoice (v));
            if (voice->isActive() && ! voice->isFading() && voice->getSlot() == slot && voice->usesExclusiveClass (r.exclusiveClass))
                voice->fadeOut (0.005);
        }
    }
}

} // namespace Sound
