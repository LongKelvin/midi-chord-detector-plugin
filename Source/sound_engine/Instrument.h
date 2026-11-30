#pragma once

#include "VoicePool.h"
#include <memory>
#include <vector>

namespace Sound {

/**
 * Instrument — abstract sound source with presets.
 *
 * Owns a VoicePool of its own voice type and an internal stereo bus, so it can
 * apply instrument-level processing (e.g. tremolo) in postProcess() before
 * its output is mixed into the engine.
 *
 * Adding a new instrument = subclass, implement createVoice() + preset
 * metadata, register it in SoundEngine.cpp. Sample-based instruments follow
 * the same pattern (see design doc §10).
 *
 * prepare() is NOT real-time safe; everything else is.
 */
class Instrument
{
public:
    virtual ~Instrument() = default;

    virtual const char* getName() const noexcept = 0;
    virtual int getNumPresets() const noexcept = 0;
    virtual const char* getPresetName (int index) const noexcept = 0;

    /** NOT real-time safe: creates the voices on first call, sizes buffers. */
    void prepare (double sampleRate, int maxBlockSize);

    /** Selects the preset used by subsequently started notes (and instrument FX). */
    virtual void setPreset (int index) noexcept;
    int  getPreset() const noexcept { return preset_; }

    void noteOn (int slot, int note, float velocity) noexcept { beforeNoteOn (slot, note, velocity); pool_.noteOn (slot, note, velocity, preset_); }
    void noteOff (int slot, int note) noexcept               { pool_.noteOff (slot, note); }
    void setSustain (int slot, bool down) noexcept           { pool_.setSustain (slot, down); }
    void allNotesOff (int slot) noexcept                     { pool_.allNotesOff (slot); }
    void allSoundOff (int slot) noexcept                     { pool_.allSoundOff (slot); }
    void releaseAll() noexcept                               { pool_.releaseAll(); }
    void reset() noexcept;

    /** ADD this instrument's output into left/right. Cheap no-op when no voice is active. */
    void render (float* left, float* right, int numSamples) noexcept;

    bool isActive() const noexcept { return pool_.hasActiveVoices(); }
    int  getActiveVoiceCount() const noexcept { return pool_.getActiveVoiceCount(); }

    const VoicePool& getPool() const noexcept { return pool_; }

protected:
    Instrument (int polyphony, int reserveVoices) : polyphony_ (polyphony), reserve_ (reserveVoices) {}

    virtual std::unique_ptr<Voice> createVoice() = 0;
    virtual void onPrepare (double sampleRate, int maxBlockSize) { (void) sampleRate; (void) maxBlockSize; }
    virtual void onReset() noexcept {}
    /** Called before a note is allocated (e.g. to fade voices of the same exclusive class). */
    virtual void beforeNoteOn (int slot, int note, float velocity) noexcept { (void) slot; (void) note; (void) velocity; }
    VoicePool& pool() noexcept { return pool_; }
    /** Instrument-level processing of the instrument bus (in place). */
    virtual void postProcess (float* left, float* right, int numSamples) noexcept { (void) left; (void) right; (void) numSamples; }

    double sampleRate_ = 44100.0;
    int preset_ = 0;

private:
    VoicePool pool_;
    std::vector<float> busL_, busR_;
    int polyphony_;
    int reserve_;
    bool voicesCreated_ = false;
};

} // namespace Sound
