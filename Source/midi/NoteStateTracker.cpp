#include "NoteStateTracker.h"

namespace Midi {

void NoteStateTracker::reset() noexcept
{
    if (sounding_.any())
        changed_ = true;

    for (auto& m : held_)      m.clear();
    for (auto& m : sustained_) m.clear();
    pedal_.fill (false);
    refCount_.fill (0);
    sounding_.clear();
}

NoteMask NoteStateTracker::getSoundingNotes (const MidiFilter& filter) const noexcept
{
    NoteMask result;
    for (int slot = 0; slot < kNumSlots; ++slot)
    {
        if (! filter.passes (static_cast<Source> (slot / kNumChannels), slot % kNumChannels))
            continue;
        const auto& held = held_[static_cast<size_t> (slot)];
        const auto& sus  = sustained_[static_cast<size_t> (slot)];
        result.words[0] |= held.words[0] | sus.words[0];
        result.words[1] |= held.words[1] | sus.words[1];
    }
    return result;
}

void NoteStateTracker::handleEvent (const MidiEvent& e) noexcept
{
    const int slot = e.slot();
    if (slot < 0 || slot >= kNumSlots)
        return;

    if (e.isNoteOn())
        noteOn (slot, e.note());
    else if (e.isNoteOff())
        noteOff (slot, e.note());
    else if (e.isSustain())
    {
        const bool down = e.isSustainDown();
        const bool wasDown = pedal_[static_cast<size_t> (slot)];
        pedal_[static_cast<size_t> (slot)] = down;
        if (wasDown && ! down)
            pedalUp (slot);
    }
    else if (e.isAllNotesOff() || e.isAllSoundOff())
        clearSlot (slot);
}

void NoteStateTracker::noteOn (int slot, int note) noexcept
{
    auto& held = held_[static_cast<size_t> (slot)];
    auto& sus  = sustained_[static_cast<size_t> (slot)];

    const bool wasActive = held.test (note) || sus.test (note);
    held.set (note);
    sus.reset (note);

    if (! wasActive)
        activate (note);
}

void NoteStateTracker::noteOff (int slot, int note) noexcept
{
    auto& held = held_[static_cast<size_t> (slot)];
    if (! held.test (note))
        return;

    held.reset (note);

    if (pedal_[static_cast<size_t> (slot)])
        sustained_[static_cast<size_t> (slot)].set (note);
    else
        deactivate (note);
}

void NoteStateTracker::pedalUp (int slot) noexcept
{
    auto& sus = sustained_[static_cast<size_t> (slot)];
    const NoteMask released = sus;
    sus.clear();
    released.forEach ([this] (int n) { deactivate (n); });
}

void NoteStateTracker::clearSlot (int slot) noexcept
{
    NoteMask active = held_[static_cast<size_t> (slot)];
    active.words[0] |= sustained_[static_cast<size_t> (slot)].words[0];
    active.words[1] |= sustained_[static_cast<size_t> (slot)].words[1];

    held_[static_cast<size_t> (slot)].clear();
    sustained_[static_cast<size_t> (slot)].clear();
    pedal_[static_cast<size_t> (slot)] = false;

    active.forEach ([this] (int n) { deactivate (n); });
}

void NoteStateTracker::activate (int note) noexcept
{
    auto& rc = refCount_[static_cast<size_t> (note)];
    if (rc++ == 0)
    {
        sounding_.set (note);
        changed_ = true;
    }
}

void NoteStateTracker::deactivate (int note) noexcept
{
    auto& rc = refCount_[static_cast<size_t> (note)];
    if (rc == 0)
        return;
    if (--rc == 0)
    {
        sounding_.reset (note);
        changed_ = true;
    }
}

} // namespace Midi
