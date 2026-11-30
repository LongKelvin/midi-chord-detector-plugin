#pragma once

#include "MidiEvent.h"
#include "NoteMask.h"
#include <array>

namespace Midi {

/**
 * Which events reach chord detection: a set of sources plus a channel
 * (0 = omni, 1..16). Plain value type; the processor rebuilds it per block
 * from parameters.
 */
struct MidiFilter
{
    static constexpr uint8_t kHost   = 1u << static_cast<int> (Source::Host);
    static constexpr uint8_t kFile   = 1u << static_cast<int> (Source::File);
    static constexpr uint8_t kDevice = 1u << static_cast<int> (Source::Device);
    static constexpr uint8_t kAll    = kHost | kFile | kDevice;

    uint8_t sourceMask = kAll;
    int     channel    = 0;    ///< 0 = omni, otherwise 1..16

    bool passes (Source source, int channelIndex) const noexcept
    {
        if ((sourceMask & (1u << static_cast<int> (source))) == 0)
            return false;
        return channel == 0 || channelIndex == channel - 1;
    }

    bool passes (const MidiEvent& e) const noexcept { return passes (e.source, e.channel()); }

    friend bool operator== (const MidiFilter& a, const MidiFilter& b) noexcept
    {
        return a.sourceMask == b.sourceMask && a.channel == b.channel;
    }
    friend bool operator!= (const MidiFilter& a, const MidiFilter& b) noexcept { return ! (a == b); }
};

/**
 * NoteStateTracker — the single interpretation of MIDI note state used for
 * chord detection, shared by every input source.
 *
 * State is kept per (source, channel) slot so that a note-off on one channel
 * (or from one source) never cancels the same note held elsewhere, and the
 * sustain pedal (CC64) applies only to its own slot:
 *  - note-off while the slot's pedal is down → note becomes "sustained";
 *  - pedal up → sustained notes are released;
 *  - note-on cancels a pending sustained release;
 *  - CC120 / CC123 → clears the slot (notes, sustained notes and pedal).
 *
 * The output is the union over all slots — getSoundingNotes() — or over the
 * slots a MidiFilter selects — getSoundingNotes (filter). Because every slot
 * is always tracked, changing the filter takes effect immediately, including
 * for notes that are already sounding.
 *
 * Real-time safe: fixed-size storage, no allocation, O(1) per event
 * (pedal-up is O(notes sustained)).
 */
class NoteStateTracker
{
public:
    NoteStateTracker() { reset(); }

    /** Clear all state. Marks the state as changed if anything was sounding. */
    void reset() noexcept;

    /** Apply one event. Non-note/CC64/CC120/CC123 events are ignored. */
    void handleEvent (const MidiEvent& e) noexcept;

    /** Union of held + sustained notes over all slots. */
    const NoteMask& getSoundingNotes() const noexcept { return sounding_; }

    /** Union of held + sustained notes over the slots accepted by `filter`. O(slots). */
    NoteMask getSoundingNotes (const MidiFilter& filter) const noexcept;

    /** Notes physically held (key down) in a given slot. */
    const NoteMask& getHeldNotes (int slot) const noexcept { return held_[static_cast<size_t> (slot)]; }

    bool isSustainDown (int slot) const noexcept { return pedal_[static_cast<size_t> (slot)]; }

    /** True if getSoundingNotes() changed since the last call; clears the flag. */
    bool consumeChanged() noexcept
    {
        const bool c = changed_;
        changed_ = false;
        return c;
    }

    static constexpr int kNumSlots = kNumSources * kNumChannels;

private:
    void noteOn  (int slot, int note) noexcept;
    void noteOff (int slot, int note) noexcept;
    void pedalUp (int slot) noexcept;
    void clearSlot (int slot) noexcept;
    void activate (int note) noexcept;
    void deactivate (int note) noexcept;

    std::array<NoteMask, kNumSlots> held_;
    std::array<NoteMask, kNumSlots> sustained_;
    std::array<bool, kNumSlots>     pedal_ {};
    std::array<uint8_t, 128>        refCount_ {};  ///< number of slots in which a note is held or sustained
    NoteMask sounding_;
    bool changed_ = false;
};

} // namespace Midi
