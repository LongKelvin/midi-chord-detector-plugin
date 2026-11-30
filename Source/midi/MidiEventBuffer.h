#pragma once

#include "MidiEvent.h"
#include <algorithm>
#include <vector>

namespace Midi {

/**
 * Fixed-capacity list of MidiEvents for one audio block.
 *
 * Storage is reserved once (reserve(), called from prepareToPlay); add() never
 * allocates and silently drops events beyond capacity (counted in droppedCount()).
 * Real-time safe after reserve().
 */
class MidiEventBuffer
{
public:
    explicit MidiEventBuffer (int capacity = 0) { reserve (capacity); }

    /** NOT real-time safe. */
    void reserve (int capacity)
    {
        if (capacity > static_cast<int> (events_.size()))
            events_.resize (static_cast<size_t> (capacity));
    }

    void clear() noexcept { size_ = 0; dropped_ = 0; sorted_ = true; }

    bool add (const MidiEvent& e) noexcept
    {
        if (size_ >= static_cast<int> (events_.size()))
        {
            ++dropped_;
            return false;
        }
        events_[static_cast<size_t> (size_++)] = e;
        if (size_ > 1 && events_[static_cast<size_t> (size_ - 2)].sampleOffset > e.sampleOffset)
            sorted_ = false;
        return true;
    }

    /**
     * Stable sort by sampleOffset (keeps the relative order of events with the
     * same offset — essential for note-off/note-on pairs). Insertion sort:
     * allocation-free, and O(n) for the common already-sorted / nearly-sorted case.
     */
    void sortStable() noexcept
    {
        if (sorted_)
            return;

        for (int i = 1; i < size_; ++i)
        {
            const MidiEvent key = events_[static_cast<size_t> (i)];
            int j = i - 1;
            while (j >= 0 && events_[static_cast<size_t> (j)].sampleOffset > key.sampleOffset)
            {
                events_[static_cast<size_t> (j + 1)] = events_[static_cast<size_t> (j)];
                --j;
            }
            events_[static_cast<size_t> (j + 1)] = key;
        }
        sorted_ = true;
    }

    int  size()         const noexcept { return size_; }
    bool empty()        const noexcept { return size_ == 0; }
    int  capacity()     const noexcept { return static_cast<int> (events_.size()); }
    int  droppedCount() const noexcept { return dropped_; }

    const MidiEvent& operator[] (int i) const noexcept { return events_[static_cast<size_t> (i)]; }

    const MidiEvent* data()  const noexcept { return events_.data(); }
    const MidiEvent* begin() const noexcept { return events_.data(); }
    const MidiEvent* end()   const noexcept { return events_.data() + size_; }

private:
    std::vector<MidiEvent> events_;
    int  size_    = 0;
    int  dropped_ = 0;
    bool sorted_  = true;
};

} // namespace Midi
