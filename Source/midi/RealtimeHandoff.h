#pragma once

#include <atomic>
#include <memory>

namespace Midi {

/**
 * RealtimeHandoff<T> — hands heap objects built on a non-real-time thread
 * to the audio thread without locks, and gets them back for deletion.
 *
 *   message thread:  post (std::make_unique<T> (...));   // also deletes retired objects
 *                    collectGarbage();                     // call periodically (timer)
 *   audio thread:    if (handoff.update()) { ...new object active... }
 *                    T* obj = handoff.get();
 *
 * Slots: pending (posted, not yet seen by audio), current (owned by audio),
 * retired (released by audio, deleted by message thread).
 * The audio thread only swaps when the retired slot is empty, so it never
 * deletes anything and never waits. Posting twice before the audio thread
 * picks the first one up simply replaces (and deletes) the first.
 *
 * The destructor deletes all slots — only destroy when audio is not running.
 */
template <typename T>
class RealtimeHandoff
{
public:
    RealtimeHandoff() = default;
    RealtimeHandoff (const RealtimeHandoff&) = delete;
    RealtimeHandoff& operator= (const RealtimeHandoff&) = delete;

    ~RealtimeHandoff()
    {
        delete pending_.exchange (nullptr);
        delete retired_.exchange (nullptr);
        delete current_;
    }

    // ------------------------------------------------------- message thread
    void post (std::unique_ptr<T> object)
    {
        collectGarbage();
        delete pending_.exchange (object.release(), std::memory_order_acq_rel);
    }

    void collectGarbage()
    {
        delete retired_.exchange (nullptr, std::memory_order_acq_rel);
    }

    bool hasPending() const noexcept { return pending_.load (std::memory_order_acquire) != nullptr; }

    // --------------------------------------------------------- audio thread
    /** Adopt a pending object if possible. Returns true if current changed. */
    bool update() noexcept
    {
        if (pending_.load (std::memory_order_acquire) == nullptr)
            return false;
        if (retired_.load (std::memory_order_acquire) != nullptr)
            return false;   // wait until the message thread collected the last one

        T* next = pending_.exchange (nullptr, std::memory_order_acq_rel);
        if (next == nullptr)
            return false;

        retired_.store (current_, std::memory_order_release);
        current_ = next;
        return true;
    }

    /** Audio thread only. */
    T* get() const noexcept { return current_; }

private:
    std::atomic<T*> pending_ { nullptr };
    std::atomic<T*> retired_ { nullptr };
    T* current_ = nullptr;
};

} // namespace Midi
