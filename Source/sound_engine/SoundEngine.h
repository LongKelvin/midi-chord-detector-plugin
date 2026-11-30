#pragma once

#include "../midi/MidiEvent.h"
#include "Instrument.h"
#include "dsp/DspUtils.h"
#include "dsp/Reverb.h"
#include "soundfont/SoundFont.h"
#include "sfz/SfzPlayer.h"
#include <array>
#include <memory>
#include <vector>

namespace Sound {

class SoundFontInstrument;

/**
 * SoundEngine — the built-in instrument (JUCE-free).
 *
 * Instruments: two synthesized ones (acoustic piano, electric piano) and
 * kNumSoundFontSlots SF2 sample players. All are created up front and all are
 * prepared, so switching sounds never allocates. Sound list (fixed order —
 * saved as a host parameter, append-only):
 *
 *   0 Grand Piano (SF2)     → SoundFont slot 0, fallback Synth Concert Grand
 *   1 Upright Piano (SF2)   → slot 1, fallback Synth Upright Piano
 *   2 Electric Piano (SF2)  → slot 2, fallback Synth Classic Tine EP
 *   3 Custom SoundFont      → slot 3, fallback Synth Concert Grand
 *   4..11 Synth Concert Grand, Bright Grand, Mellow Grand, Upright Piano,
 *         Classic Tine EP, Suitcase Tremolo EP, Bright FM EP, Reed EP
 *   12 Grand Piano (SFZ)     → SFZ slot 0 (Salamander), fallback Synth Concert Grand
 *   13 Electric Piano (SFZ)  → SFZ slot 1 (Greg Sullivan E-Pianos), fallback Synth Classic Tine EP
 *   14 Custom SFZ            → SFZ slot 2, fallback Synth Concert Grand
 *
 * SFZ slots are played by sfizz (SfzPlayer, disk streaming). While an SFZ slot
 * is loading or empty its fallback synth plays new notes.
 *
 * When the selected sound's slot has no active font (not loaded yet, missing
 * file, unloaded) new notes are played by its fallback synth sound, so there
 * is always sound.
 *
 * Event handling is sample-accurate (segments between event offsets). New
 * notes go to the resolved instrument; note-offs, sustain and CC120/123 go to
 * every instrument, so switching never leaves hanging notes and sounding
 * notes keep their tails.
 *
 * Master chain: smoothed gain → stereo reverb (send) → DC blocker → safety clip.
 *
 * Threading: prepare(), setSoundFont(), collectGarbage() on the message
 * thread; loadSfz()/unloadSfz() on one control thread (blocking, may take
 * seconds — e.g. a loader thread); isSoundFontActive()/isSfzLoaded() on any
 * thread; everything else on the audio thread (no allocation/locks/IO; the
 * audio thread only *tries* each SFZ player's lock).
 * prepare() blocks while an SFZ load is in progress.
 */
class SoundEngine
{
public:
    static constexpr int kNumSoundFontSlots = 4;
    static constexpr int kNumSfzSlots = 3;

    SoundEngine();
    ~SoundEngine();

    SoundEngine (const SoundEngine&) = delete;
    SoundEngine& operator= (const SoundEngine&) = delete;

    void prepare (double sampleRate, int maxBlockSize);
    void reset() noexcept;

    // ---------------------------------------------------------- audio thread, block rate
    void setEnabled (bool enabled) noexcept;
    void setSound (int soundIndex) noexcept;
    void setVolumeDb (float dB) noexcept;
    void setReverbMix (float mix01) noexcept;
    void setSoundFontPreset (int slot, int presetIndex) noexcept;
    /** Offline rendering (host bounce): SFZ streaming switches to synchronous loading. */
    void setNonRealtime (bool offline) noexcept { nonRealtime_ = offline; }

    /** Overwrites left/right with the engine output. Events must be sorted by sampleOffset. */
    void process (const Midi::MidiEvent* events, int numEvents, float* left, float* right, int numSamples) noexcept;

    // ---------------------------------------------------------------- message thread
    /** Install (or with nullptr, unload) the font of a slot. Takes effect at the next process(). */
    void setSoundFont (int slot, std::shared_ptr<const SoundFont> font);
    /** Releases font holders retired by the audio thread. Call periodically (timer). */
    void collectGarbage();

    // ------------------------------------------------------- control thread (blocking)
    /** Load an .sfz file (UTF-8 path) into an SFZ slot. */
    bool loadSfz (int slot, const std::string& utf8Path, std::string& error);
    void unloadSfz (int slot);
    static bool isSfzSupported() noexcept { return SfzPlayer::isSupported(); }

    // ------------------------------------------------------------------------ any thread
    /** True once the audio thread has adopted a (non-null) font for this slot. */
    bool isSoundFontActive (int slot) const noexcept;
    bool isSfzLoaded (int slot) const noexcept;

    int  getActiveVoiceCount() const noexcept;
    bool isSilent() const noexcept;
    bool isEnabled() const noexcept { return enabled_; }
    int  getSound() const noexcept { return sound_; }

    static int getNumSounds() noexcept;
    static const char* getSoundName (int soundIndex) noexcept;
    static int getDefaultSound() noexcept { return 0; }
    /** SoundFont slot used by a sound, or -1 for synth sounds. */
    static int getSoundFontSlot (int soundIndex) noexcept;
    /** SFZ slot used by a sound, or -1. */
    static int getSfzSlot (int soundIndex) noexcept;

private:
    void handleEvent (const Midi::MidiEvent& e) noexcept;
    void noteOn (int slot, int note, float velocity) noexcept;
    void selectSynth (int synthIndex, Instrument*& instrument) noexcept;
    void renderInstruments (float* left, float* right, int numSamples) noexcept;
    bool anyInstrumentActive() const noexcept;

    std::vector<std::unique_ptr<Instrument>> instruments_;
    std::array<SoundFontInstrument*, kNumSoundFontSlots> soundFonts_ {};
    std::array<std::unique_ptr<SfzPlayer>, kNumSfzSlots> sfz_;
    std::array<bool, kNumSfzSlots> sfzLocked_ {};     ///< audio thread: lock held for the current block
    bool sfzWasActive_ = false;                        ///< audio thread: any SFZ voice active (last block)
    bool sfzReleasePending_ = false;                   ///< audio thread: release SFZ notes once locked
    bool nonRealtime_ = false;

    double sampleRate_ = 44100.0;
    bool prepared_ = false;
    bool enabled_ = true;
    int sound_ = 0;

    dsp::Smoother gain_, reverbMix_;
    dsp::Reverb reverb_;
    dsp::DcBlocker dcL_, dcR_;

    bool tailSilent_ = true;     // no voices and FX tail has decayed → skip master processing
    int quietSamples_ = 0;
};

} // namespace Sound
