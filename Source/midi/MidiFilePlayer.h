#pragma once

#include "MidiEventBuffer.h"
#include "MidiSequence.h"
#include "NoteMask.h"
#include "RealtimeHandoff.h"
#include <array>
#include <atomic>
#include <memory>

namespace Midi {

/**
 * MidiFilePlayer — turns a MidiSequence into sample-accurate MidiEvents
 * (Source::File) on the audio thread.
 *
 * Two clocks:
 *  - Internal (default): the file's own tempo map; position kept as an
 *    integer sample count, so event offsets are exact and drift-free.
 *    Play/pause/stop/seek/loop are controlled from the UI.
 *  - Host sync: follows the host's PPQ position (file tick = ppq × TPQ), so
 *    the file plays at the DAW's tempo with bar 1 = file start. Host stop or
 *    a position jump (loop/locate) flushes notes. Needs a PPQ-timed file.
 *
 * Every note the player starts is tracked; stop, seek, loop wrap, track
 * change and sequence change emit note-offs (and sustain-off) for them so
 * nothing hangs downstream.
 *
 * Threading: setters/getters marked "message thread" use atomics only;
 * prepare() is non-real-time; process() is real-time safe.
 */
class MidiFilePlayer
{
public:
    struct HostPosition
    {
        bool   valid   = false;
        bool   playing = false;
        double ppq     = 0.0;
        double bpm     = 120.0;
    };

    MidiFilePlayer() = default;

    // ---------------------------------------------------------------- message thread
    /** Hand a new sequence to the audio thread (nullptr = unload). */
    void setSequence (std::unique_ptr<MidiSequence> sequence);
    /** Delete sequences the audio thread has released. Call periodically. */
    void collectGarbage() { handoff_.collectGarbage(); }

    void play()  noexcept { wantPlaying_.store (true, std::memory_order_release); }
    void pause() noexcept { wantPlaying_.store (false, std::memory_order_release); }
    void stop()  noexcept { pause(); seek (0.0); }
    void seek (double seconds) noexcept;

    void setLooping (bool shouldLoop) noexcept  { looping_.store (shouldLoop, std::memory_order_release); }
    bool isLooping() const noexcept             { return looping_.load (std::memory_order_acquire); }

    /** Track index, or MidiSequence::kAllTracks. */
    void setTrack (int trackIndex) noexcept     { track_.store (trackIndex, std::memory_order_release); }
    int  getTrack() const noexcept              { return track_.load (std::memory_order_acquire); }

    void setSyncToHost (bool sync) noexcept     { syncToHost_.store (sync, std::memory_order_release); }
    bool isSyncToHost() const noexcept          { return syncToHost_.load (std::memory_order_acquire); }

    /** State reported by the audio thread. */
    bool   isPlaying() const noexcept           { return reportedPlaying_.load (std::memory_order_acquire); }
    double getPositionSeconds() const noexcept  { return reportedPosition_.load (std::memory_order_acquire); }

    // ---------------------------------------------------------------- audio thread
    void prepare (double sampleRate) noexcept;

    /** Appends this block's file events to `out` (offsets in [0, numSamples)). */
    void process (int numSamples, const HostPosition& host, MidiEventBuffer& out) noexcept;

    /** Note-offs for everything the player is currently sounding. */
    void releaseAllNotes (MidiEventBuffer& out, int offset) noexcept;

private:
    void processInternal (int numSamples, MidiEventBuffer& out) noexcept;
    void processHostSync (int numSamples, const HostPosition& host, MidiEventBuffer& out) noexcept;
    void emit (const SequenceEvent& ev, int offset, MidiEventBuffer& out) noexcept;
    void repositionToSample (int64_t samplePos) noexcept;
    void repositionToTick (double tick) noexcept;
    int64_t toSamples (double seconds) const noexcept;
    int64_t lengthInSamples() const noexcept;
    int numEvents() const noexcept { return events_ != nullptr ? static_cast<int> (events_->size()) : 0; }

    RealtimeHandoff<MidiSequence> handoff_;

    // message → audio
    std::atomic<bool>     wantPlaying_ { false };
    std::atomic<bool>     looping_     { false };
    std::atomic<bool>     syncToHost_  { false };
    std::atomic<int>      track_       { MidiSequence::kAllTracks };
    std::atomic<double>   seekTarget_  { 0.0 };
    std::atomic<uint32_t> seekCounter_ { 0 };

    // audio → message
    std::atomic<bool>   reportedPlaying_  { false };
    std::atomic<double> reportedPosition_ { 0.0 };

    // audio-thread state
    const MidiSequence* sequence_ = nullptr;
    const std::vector<SequenceEvent>* events_ = nullptr;
    double   sampleRate_       = 44100.0;
    int      currentTrack_     = MidiSequence::kAllTracks;
    uint32_t lastSeekCounter_  = 0;
    int      cursor_           = 0;
    int64_t  positionSamples_  = 0;
    bool     playing_          = false;
    bool     hostWasPlaying_   = false;
    double   expectedTick_     = 0.0;
    std::array<NoteMask, 16> activeNotes_ {};
    uint16_t pedalDown_ = 0;
};

} // namespace Midi
