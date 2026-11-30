#pragma once

#include "../midi/MidiEvent.h"
#include "Instrument.h"
#include "dsp/DspUtils.h"
#include "dsp/Reverb.h"
#include <memory>
#include <vector>

namespace Sound {

/**
 * SoundEngine — the built-in instrument (JUCE-free).
 *
 * Owns every instrument (created up front, all prepared, so switching sounds
 * never allocates). A "sound" is a flat index over (instrument, preset):
 *
 *   0 Concert Grand        4 Classic Tine EP
 *   1 Bright Grand         5 Suitcase Tremolo EP
 *   2 Mellow Grand         6 Bright FM EP
 *   3 Upright Piano        7 Reed EP
 *
 * The order is fixed: it is stored as a host parameter.
 *
 * Event handling is sample-accurate: the block is rendered in segments
 * between event offsets. New notes go to the selected instrument; note-offs,
 * sustain and CC120/123 go to every instrument, so a switch never leaves
 * hanging notes and sounding notes keep their tails.
 *
 * Master chain: smoothed gain → stereo reverb (send) → DC blocker → safety clip.
 *
 * Threading: prepare() on a non-real-time thread; everything else on the
 * audio thread, no allocation/locks/IO.
 */
class SoundEngine
{
public:
    SoundEngine();
    ~SoundEngine();

    SoundEngine (const SoundEngine&) = delete;
    SoundEngine& operator= (const SoundEngine&) = delete;

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    void setEnabled (bool enabled) noexcept;
    void setSound (int soundIndex) noexcept;
    void setVolumeDb (float dB) noexcept;
    void setReverbMix (float mix01) noexcept;

    /** Overwrites left/right with the engine output. Events must be sorted by sampleOffset. */
    void process (const Midi::MidiEvent* events, int numEvents, float* left, float* right, int numSamples) noexcept;

    int  getActiveVoiceCount() const noexcept;
    bool isSilent() const noexcept;
    bool isEnabled() const noexcept { return enabled_; }
    int  getSound() const noexcept { return sound_; }

    static int getNumSounds() noexcept;
    static const char* getSoundName (int soundIndex) noexcept;
    static int getDefaultSound() noexcept { return 0; }

private:
    void handleEvent (const Midi::MidiEvent& e) noexcept;
    void renderInstruments (float* left, float* right, int numSamples) noexcept;
    bool anyInstrumentActive() const noexcept;

    std::vector<std::unique_ptr<Instrument>> instruments_;

    double sampleRate_ = 44100.0;
    bool prepared_ = false;
    bool enabled_ = true;
    int sound_ = 0;
    int currentInstrument_ = 0;

    dsp::Smoother gain_, reverbMix_;
    dsp::Reverb reverb_;
    dsp::DcBlocker dcL_, dcR_;

    bool tailSilent_ = true;     // no voices and FX tail has decayed → skip master processing
    int quietSamples_ = 0;
};

} // namespace Sound
