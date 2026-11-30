#pragma once

#include "../Instrument.h"

namespace Sound {

/**
 * Acoustic piano — modal/additive synthesis, no samples.
 *
 * Each note is a bank of inharmonic partials (f_k = k f0 sqrt(1 + B k^2)),
 * each realised by two slightly detuned "strings" with different decay rates
 * (prompt sound + after-sound → beating and the characteristic two-stage
 * decay). Partials are complex rotating phasors with the decay folded into
 * the multiplier. Hammer hardness shapes the spectrum with velocity, the
 * strike position adds the comb-like spectral notches, dampers shorten the
 * decay on key release (no dampers above F6), and a short noise/thump
 * transient models the hammer and soundboard knock.
 */
class PianoInstrument : public Instrument
{
public:
    PianoInstrument();

    const char* getName() const noexcept override { return "Acoustic Piano"; }
    int getNumPresets() const noexcept override;
    const char* getPresetName (int index) const noexcept override;

    static constexpr int kPolyphony = 48;
    static constexpr int kReserveVoices = 8;

protected:
    std::unique_ptr<Voice> createVoice() override;
};

} // namespace Sound
