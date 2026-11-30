#pragma once

#include "Voice.h"
#include <array>
#include <memory>
#include <vector>

namespace Sound {

/**
 * VoicePool — generic polyphonic voice allocator (instrument-agnostic).
 *
 * Voices are keyed by (slot, note); a slot is an opaque 0..kMaxSlots-1 id
 * (the engine uses MidiEvent::slot() = source*16 + channel), and the sustain
 * pedal state is tracked per slot.
 *
 *  - Re-strike of a sounding key: the old voice fades out (~30 ms), a new voice starts.
 *  - Polyphony limit: when `polyphony` non-fading voices are sounding, a victim
 *    (released & quietest, then sustained & quietest, then oldest) fades out
 *    over 5 ms while one of the reserve voices plays the new note. Only if no
 *    voice at all is free is the quietest voice cut immediately.
 *
 * All methods except setVoices()/prepare() are real-time safe.
 */
class VoicePool
{
public:
    static constexpr int kMaxSlots = 48;
    static constexpr double kRestrikeFadeSeconds = 0.030;
    static constexpr double kStealFadeSeconds    = 0.005;

    /** NOT real-time safe. Total voices = voices.size(); `polyphony` <= that. */
    void setVoices (std::vector<std::unique_ptr<Voice>> voices, int polyphony);

    /** NOT real-time safe. */
    void prepare (double sampleRate, int maxBlockSize);

    void noteOn (int slot, int note, float velocity, int presetIndex) noexcept;
    void noteOff (int slot, int note) noexcept;
    void setSustain (int slot, bool down) noexcept;
    bool isSustainDown (int slot) const noexcept;

    /** Release every held/sustained note of a slot and lift its pedal (CC123). */
    void allNotesOff (int slot) noexcept;
    /** Release every note of every slot and lift all pedals. */
    void releaseAll() noexcept;
    /** Fast fade of every voice of a slot (CC120). */
    void allSoundOff (int slot) noexcept;
    /** Fast fade of every voice. */
    void fadeAll() noexcept;
    /** Immediate silence of every voice; pedal state is kept. */
    void killVoices() noexcept;
    /** Immediate silence, pedals up. */
    void killAll() noexcept;

    /** ADD all active voices into left/right. */
    void render (float* left, float* right, int numSamples) noexcept;

    int  getActiveVoiceCount() const noexcept;
    bool hasActiveVoices() const noexcept { return getActiveVoiceCount() > 0; }
    int  getNumVoices() const noexcept { return static_cast<int> (voices_.size()); }
    int  getPolyphony() const noexcept { return polyphony_; }

    /** For tests / introspection. */
    const Voice* getVoice (int index) const noexcept { return voices_[static_cast<size_t> (index)].get(); }
    Voice* getVoice (int index) noexcept { return voices_[static_cast<size_t> (index)].get(); }

private:
    Voice* findFreeVoice() noexcept;
    Voice* chooseVictim (bool includeFading) noexcept;
    int countSoundingNonFading() const noexcept;
    static bool validSlot (int slot) noexcept { return slot >= 0 && slot < kMaxSlots; }

    std::vector<std::unique_ptr<Voice>> voices_;
    std::array<bool, kMaxSlots> sustain_ {};
    int polyphony_ = 0;
    uint64_t ageCounter_ = 0;
};

} // namespace Sound
