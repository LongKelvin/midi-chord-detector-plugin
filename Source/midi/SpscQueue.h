#pragma once

#include <array>
#include <atomic>
#include <cstddef>

namespace Midi {

/**
 * Bounded lock-free single-producer / single-consumer queue.
 *
 * Used to move MIDI events from a device callback thread (producer) to the
 * audio thread (consumer). push() and pop() are wait-free and never allocate.
 * Capacity must be a power of two; one slot is kept free.
 */
template <typename T, size_t Capacity>
class SpscQueue
{
    static_assert (Capacity >= 2 && (Capacity & (Capacity - 1)) == 0, "Capacity must be a power of two");

public:
    /** Producer thread only. Returns false (and drops the item) when full. */
    bool push (const T& item) noexcept
    {
        const size_t head = head_.load (std::memory_order_relaxed);
        const size_t next = (head + 1) & (Capacity - 1);
        if (next == tail_.load (std::memory_order_acquire))
        {
            dropped_.fetch_add (1, std::memory_order_relaxed);
            return false;
        }
        buffer_[head] = item;
        head_.store (next, std::memory_order_release);
        return true;
    }

    /** Consumer thread only. */
    bool pop (T& item) noexcept
    {
        const size_t tail = tail_.load (std::memory_order_relaxed);
        if (tail == head_.load (std::memory_order_acquire))
            return false;
        item = buffer_[tail];
        tail_.store ((tail + 1) & (Capacity - 1), std::memory_order_release);
        return true;
    }

    /** Consumer thread only: discard everything currently queued. */
    void clear() noexcept
    {
        T dummy;
        while (pop (dummy)) {}
    }

    bool empty() const noexcept
    {
        return head_.load (std::memory_order_acquire) == tail_.load (std::memory_order_acquire);
    }

    size_t droppedCount() const noexcept { return dropped_.load (std::memory_order_relaxed); }

    static constexpr size_t capacity() noexcept { return Capacity - 1; }

private:
    std::array<T, Capacity> buffer_ {};
    std::atomic<size_t> head_ { 0 };
    std::atomic<size_t> tail_ { 0 };
    std::atomic<size_t> dropped_ { 0 };
};

} // namespace Midi
