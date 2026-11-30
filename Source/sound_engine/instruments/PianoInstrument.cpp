#include "PianoInstrument.h"
#include "../dsp/DspUtils.h"
#include "../dsp/SineTable.h"
#include <algorithm>
#include <array>
#include <cmath>

namespace Sound {

namespace {

struct PianoPreset
{
    const char* name;
    float hardness;       ///< hammer hardness: scales the brightness cutoff
    float rolloff;        ///< spectral rolloff exponent (amplitude ~ 1/k^p)
    float strikePos;      ///< hammer strike position (fraction of string length)
    float detuneCents;    ///< mistuning between the two strings of a partial
    float decayScale;     ///< > 1 = longer sustain
    float promptWeight;   ///< share of energy in the fast "prompt" decay (bass end)
    float promptRate;     ///< prompt decay rate = slow rate * promptRate + 1.5/s
    float inharmonicity;  ///< scales the string stiffness coefficient B
    float bassBody;       ///< level of the lowest octave relative to the middle
    float hammerNoise;    ///< hammer noise transient level
    float thump;          ///< soundboard knock level
    float width;          ///< stereo spread across the keyboard (0..1)
    float gain;
};

constexpr std::array<PianoPreset, 4> kPresets {{
    // name             hard  roll  strike detune decay prompt pRate inharm bass  noise  thump width gain
    { "Concert Grand",  1.00f, 1.00f, 0.120f, 0.55f, 1.00f, 0.60f, 4.0f, 1.00f, 1.00f, 0.050f, 0.040f, 0.75f, 1.00f },
    { "Bright Grand",   1.70f, 0.85f, 0.110f, 0.65f, 0.95f, 0.62f, 4.5f, 1.05f, 0.95f, 0.070f, 0.040f, 0.75f, 0.95f },
    { "Mellow Grand",   0.50f, 1.25f, 0.130f, 0.45f, 1.10f, 0.55f, 3.5f, 0.95f, 1.05f, 0.025f, 0.050f, 0.80f, 1.10f },
    { "Upright Piano",  1.15f, 1.00f, 0.140f, 2.20f, 0.60f, 0.70f, 5.0f, 1.60f, 0.60f, 0.060f, 0.080f, 0.45f, 1.07f },
}};

/** Calibrated so a ff 6-note chord peaks around -6 dBFS at 0 dB master volume. */
constexpr float kPianoLevel = 0.055f;

constexpr int kMaxPartials = 40;

class PianoVoice final : public Voice
{
public:
    float getLevel() const noexcept override { return level_; }

protected:
    void onStart (int note, float velocity, int presetIndex) noexcept override
    {
        const auto& p = kPresets[static_cast<size_t> (std::clamp (presetIndex, 0, static_cast<int> (kPresets.size()) - 1))];
        const double sr = sampleRate_;
        const double f0 = dsp::midiToHz (note);
        const float v = std::clamp (velocity, 0.001f, 1.0f);
        const double treble = std::clamp ((note - 21) / 87.0, 0.0, 1.0);

        // --- spectrum -------------------------------------------------------
        const double B = 5.0e-5 * std::exp (0.06 * (note - 21)) * p.inharmonicity;
        const double fc = p.hardness * (400.0 + 4500.0 * v * v) + f0 * (1.0 + 6.0 * v * v);
        const double nyquistLimit = 0.45 * sr;
        const double detune = std::pow (2.0, p.detuneCents / 1200.0) - 1.0;

        std::array<double, kMaxPartials> amp {};
        std::array<double, kMaxPartials> freq {};
        int numPartials = 0;
        double sumSq = 0.0;

        for (int k = 1; k <= kMaxPartials; ++k)
        {
            const double fk = k * f0 * std::sqrt (1.0 + B * k * k);
            if (fk * (1.0 + detune) >= nyquistLimit)
                break;

            const double comb = std::max (0.1, std::abs (std::sin (dsp::kPi * k * p.strikePos)));
            const double ratio = fk / fc;
            const double a = std::pow (static_cast<double> (k), -static_cast<double> (p.rolloff)) * comb / (1.0 + ratio * ratio);

            amp[static_cast<size_t> (numPartials)] = a;
            freq[static_cast<size_t> (numPartials)] = fk;
            sumSq += a * a;
            ++numPartials;
        }

        if (numPartials == 0)   // only possible at absurdly low sample rates
        {
            amp[0] = 1.0;
            freq[0] = std::min (f0, 0.4 * sr);
            sumSq = 1.0;
            numPartials = 1;
        }

        // --- loudness -------------------------------------------------------
        const double velGain = std::pow (10.0, -std::pow (1.0 - v, 1.6) * 40.0 / 20.0);   // ~40 dB range
        const double bassAmount = std::clamp ((48.0 - note) / 27.0, 0.0, 1.0);
        const double trebleAmount = std::clamp ((note - 84.0) / 24.0, 0.0, 1.0);
        const double keyGain = (1.0 + (p.bassBody - 1.0) * bassAmount) * (1.0 - 0.3 * trebleAmount);
        const double loud = p.gain * kPianoLevel * velGain * keyGain;
        const double G = loud / std::sqrt (sumSq);

        // --- decay model: 1/tau = b1(f0) + b3 f^2 ------------------------------
        const double b1 = 0.25 + 4.0e-4 * f0 + 2.4e-7 * f0 * f0;
        const double b3 = 2.0e-7;
        const bool hasDamper = note <= 89;
        const double dampRate = 1.0 / (0.25 - 0.18 * std::clamp ((note - 21) / 68.0, 0.0, 1.0));
        const double w = p.promptWeight * (1.0 - 0.5 * treble);

        bankA_.count = bankB_.count = 0;
        double startLevel = 0.0;

        for (int i = 0; i < numPartials; ++i)
        {
            const int k = i + 1;
            const double a = amp[static_cast<size_t> (i)] * G;
            const double fk = freq[static_cast<size_t> (i)];
            const double slowRate = (b1 + b3 * fk * fk) / p.decayScale;
            const double fastRate = slowRate * p.promptRate + 1.5;
            const double dk = detune * (0.4 + 1.2 * dsp::hash01 (static_cast<uint32_t> (note), static_cast<uint32_t> (k)));

            // Alternate which string carries the prompt sound so the stereo
            // image stays balanced as the prompt part dies away.
            const bool aIsFast = (k % 2) == 1;
            addPartial (bankA_, a * (aIsFast ? w : 1.0 - w), fk * (1.0 - 0.5 * dk), aIsFast ? fastRate : slowRate, dampRate, hasDamper);
            addPartial (bankB_, a * (aIsFast ? 1.0 - w : w), fk * (1.0 + 0.5 * dk), aIsFast ? slowRate : fastRate, dampRate, hasDamper);
            startLevel += a;
        }

        startLevel_ = static_cast<float> (startLevel);
        level_ = startLevel_;
        cullThreshold2_ = static_cast<float> ((3.0e-5 * loud) * (3.0e-5 * loud));   // ~ -90 dB per partial
        endThreshold_ = 1.0e-4f * startLevel_;                                         // -80 dB voice

        // --- stereo -------------------------------------------------------------
        const double pos = std::clamp ((note - 64.0) / 44.0, -1.0, 1.0) * p.width;
        setPan (pos - 0.12 * p.width, panAL_, panAR_);
        setPan (pos + 0.12 * p.width, panBL_, panBR_);
        setPan (pos, panNL_, panNR_);

        // --- attack & hammer transient ---------------------------------------
        attackLen_ = std::max (1, static_cast<int> ((0.0005 + 0.0015 * (1.0 - v)) * sr));
        attackPos_ = 0;

        const double vNoise = std::pow (v, 1.5);
        noiseLevel_ = static_cast<float> (p.hammerNoise * vNoise * p.gain * kPianoLevel * velGain);
        noiseCoef_ = dsp::decayCoef (0.004 + 0.012 * (1.0 - treble), sr);
        noiseFilter_.setBandPass (std::clamp (f0 * 3.0, 300.0, 5000.0), 0.9, sr);
        noiseFilter_.reset();
        rng_.seed (0x9E3779B9u ^ static_cast<uint32_t> (note * 7919));

        thumpLevel_ = static_cast<float> (p.thump * v * p.gain * kPianoLevel * velGain);
        thumpCoef_ = dsp::decayCoef (0.035, sr);
        thumpPhase_ = 0.0f;
        thumpInc_ = static_cast<float> (75.0 / sr);
        transientActive_ = noiseLevel_ > 0.0f || thumpLevel_ > 0.0f;
    }

    void onRelease() noexcept override
    {
        releaseBank (bankA_);
        releaseBank (bankB_);
    }

    void onKill() noexcept override
    {
        bankA_.count = bankB_.count = 0;
        level_ = 0.0f;
        transientActive_ = false;
    }

    bool renderVoice (float* left, float* right, int numSamples) noexcept override
    {
        for (int n = 0; n < numSamples; ++n)
        {
            const float sA = tick (bankA_);
            const float sB = tick (bankB_);

            float att = 1.0f;
            if (attackPos_ < attackLen_)
                att = static_cast<float> (++attackPos_) / static_cast<float> (attackLen_);

            float l = att * (sA * panAL_ + sB * panBL_);
            float r = att * (sA * panAR_ + sB * panBR_);

            if (transientActive_)
            {
                const float t = noiseFilter_.process (rng_.nextBipolar()) * noiseLevel_
                              + dsp::sin01 (thumpPhase_) * thumpLevel_;
                noiseLevel_ *= noiseCoef_;
                thumpLevel_ *= thumpCoef_;
                thumpPhase_ += thumpInc_;
                if (thumpPhase_ >= 1.0f)
                    thumpPhase_ -= 1.0f;
                l += t * panNL_;
                r += t * panNR_;
            }

            left[n] += l;
            right[n] += r;
        }

        if (transientActive_ && noiseLevel_ < 1.0e-6f && thumpLevel_ < 1.0e-6f)
            transientActive_ = false;

        level_ = cull (bankA_) + cull (bankB_);
        return transientActive_ || level_ > endThreshold_;
    }

private:
    struct Bank
    {
        int count = 0;
        std::array<float, kMaxPartials> re {}, im {}, mr {}, mi {}, c {}, s {}, rDamp {};
    };

    void addPartial (Bank& b, double amplitude, double frequency, double rate, double dampRate, bool hasDamper) noexcept
    {
        const auto i = static_cast<size_t> (b.count++);
        const double omega = dsp::kTwoPi * frequency / sampleRate_;
        const double r = std::exp (-rate / sampleRate_);
        const double rd = hasDamper ? std::exp (-(rate + dampRate) / sampleRate_) : r;
        const double c = std::cos (omega), s = std::sin (omega);
        b.re[i] = static_cast<float> (amplitude);
        b.im[i] = 0.0f;
        b.c[i] = static_cast<float> (c);
        b.s[i] = static_cast<float> (s);
        b.mr[i] = static_cast<float> (r * c);
        b.mi[i] = static_cast<float> (r * s);
        b.rDamp[i] = static_cast<float> (rd);
    }

    static void releaseBank (Bank& b) noexcept
    {
        for (int i = 0; i < b.count; ++i)
        {
            const auto k = static_cast<size_t> (i);
            b.mr[k] = b.rDamp[k] * b.c[k];
            b.mi[k] = b.rDamp[k] * b.s[k];
        }
    }

    static float tick (Bank& b) noexcept
    {
        float sum = 0.0f;
        const int count = b.count;
        for (int i = 0; i < count; ++i)
        {
            const auto k = static_cast<size_t> (i);
            const float re = b.re[k], im = b.im[k];
            const float nr = re * b.mr[k] - im * b.mi[k];
            const float ni = re * b.mi[k] + im * b.mr[k];
            b.re[k] = nr;
            b.im[k] = ni;
            sum += ni;
        }
        return sum;
    }

    /** Remove partials below threshold; returns the summed magnitude of the rest. */
    float cull (Bank& b) const noexcept
    {
        float total = 0.0f;
        for (int i = 0; i < b.count;)
        {
            const auto k = static_cast<size_t> (i);
            const float m2 = b.re[k] * b.re[k] + b.im[k] * b.im[k];
            if (m2 < cullThreshold2_)
            {
                const auto last = static_cast<size_t> (--b.count);
                b.re[k] = b.re[last]; b.im[k] = b.im[last];
                b.mr[k] = b.mr[last]; b.mi[k] = b.mi[last];
                b.c[k] = b.c[last];   b.s[k] = b.s[last];
                b.rDamp[k] = b.rDamp[last];
                continue;
            }
            total += std::sqrt (m2);
            ++i;
        }
        return total;
    }

    static void setPan (double position, float& gl, float& gr) noexcept
    {
        const double angle = (std::clamp (position, -1.0, 1.0) + 1.0) * dsp::kPi * 0.25;
        gl = static_cast<float> (std::cos (angle) * 1.41421356);
        gr = static_cast<float> (std::sin (angle) * 1.41421356);
    }

    Bank bankA_, bankB_;
    float panAL_ = 1.0f, panAR_ = 1.0f, panBL_ = 1.0f, panBR_ = 1.0f, panNL_ = 1.0f, panNR_ = 1.0f;

    int attackLen_ = 1, attackPos_ = 0;

    bool transientActive_ = false;
    dsp::Random rng_;
    dsp::Biquad noiseFilter_;
    float noiseLevel_ = 0.0f, noiseCoef_ = 0.0f;
    float thumpLevel_ = 0.0f, thumpCoef_ = 0.0f, thumpPhase_ = 0.0f, thumpInc_ = 0.0f;

    float level_ = 0.0f, startLevel_ = 0.0f, endThreshold_ = 0.0f, cullThreshold2_ = 0.0f;
};

} // namespace

PianoInstrument::PianoInstrument() : Instrument (kPolyphony, kReserveVoices) {}

int PianoInstrument::getNumPresets() const noexcept { return static_cast<int> (kPresets.size()); }

const char* PianoInstrument::getPresetName (int index) const noexcept
{
    return (index >= 0 && index < getNumPresets()) ? kPresets[static_cast<size_t> (index)].name : "";
}

std::unique_ptr<Voice> PianoInstrument::createVoice() { return std::make_unique<PianoVoice>(); }

} // namespace Sound
