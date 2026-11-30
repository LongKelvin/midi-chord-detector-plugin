#pragma once

#include "../Instrument.h"

namespace Sound {

/**
 * Electric piano — two 2-operator phase-modulation pairs per voice.
 *
 *  - body pair (1:1) with a velocity-scaled, decaying modulation index (tine "bark"),
 *  - "tine ping" pair with a high modulator ratio and fast decay (attack bell),
 *    gated so its sidebands stay below ~0.45 * sample rate,
 *  - two-stage amplitude envelope, fast damper release,
 *  - velocity-driven pickup saturation (asymmetric → even harmonics, or
 *    symmetric for the reed model),
 *  - instrument-level tremolo / stereo auto-pan (postProcess).
 */
class ElectricPianoInstrument : public Instrument
{
public:
    ElectricPianoInstrument();

    const char* getName() const noexcept override { return "Electric Piano"; }
    int getNumPresets() const noexcept override;
    const char* getPresetName (int index) const noexcept override;

    static constexpr int kPolyphony = 32;
    static constexpr int kReserveVoices = 8;

protected:
    std::unique_ptr<Voice> createVoice() override;
    void onReset() noexcept override { lfoPhase_ = 0.0; }
    void postProcess (float* left, float* right, int numSamples) noexcept override;

private:
    double lfoPhase_ = 0.0;
};

} // namespace Sound
