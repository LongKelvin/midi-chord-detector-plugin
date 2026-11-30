#pragma once

#include "NoteMask.h"
#include <atomic>
#include <cstdint>
#include <thread>

namespace Midi {

/**
 * Lock-free single-writer publication of a NoteMask (seqlock).
 *
 * Writer (audio thread): publish() — wait-free, never blocks.
 * Readers (UI thread):   read()    — retries while a write is in progress.
 *
 * version() increases by one per publish, so readers can cheaply skip work
 * when nothing changed.
 */
class NoteStatePublisher
{
public:
    void publish (const NoteMask& mask) noexcept
    {
        const uint32_t s = seq_.load (std::memory_order_relaxed);
        seq_.store (s + 1, std::memory_order_relaxed);          // odd: write in progress
        std::atomic_thread_fence (std::memory_order_release);
        words_[0].store (mask.words[0], std::memory_order_relaxed);
        words_[1].store (mask.words[1], std::memory_order_relaxed);
        seq_.store (s + 2, std::memory_order_release);          // even: stable
    }

    NoteMask read() const noexcept
    {
        NoteMask m;
        for (int attempt = 0;; ++attempt)
        {
            const uint32_t s1 = seq_.load (std::memory_order_acquire);
            if ((s1 & 1u) == 0)
            {
                m.words[0] = words_[0].load (std::memory_order_relaxed);
                m.words[1] = words_[1].load (std::memory_order_relaxed);
                std::atomic_thread_fence (std::memory_order_acquire);
                if (seq_.load (std::memory_order_relaxed) == s1)
                    return m;
            }
            if (attempt > 64)
                std::this_thread::yield();
        }
    }

    /** Number of completed publishes. */
    uint32_t version() const noexcept { return seq_.load (std::memory_order_acquire) >> 1; }

private:
    std::atomic<uint32_t> seq_ { 0 };
    std::atomic<uint64_t> words_[2] { { 0 }, { 0 } };
};

} // namespace Midi
