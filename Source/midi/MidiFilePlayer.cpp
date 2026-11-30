#include "MidiFilePlayer.h"
#include <algorithm>
#include <cmath>

namespace Midi {

// =============================================================================
// Message thread
// =============================================================================

void MidiFilePlayer::setSequence (std::unique_ptr<MidiSequence> sequence)
{
    if (sequence == nullptr)
        sequence = std::make_unique<MidiSequence>();   // empty sequence = unloaded
    handoff_.post (std::move (sequence));
}

void MidiFilePlayer::seek (double seconds) noexcept
{
    seekTarget_.store (std::max (0.0, seconds), std::memory_order_release);
    seekCounter_.fetch_add (1, std::memory_order_acq_rel);
}

// =============================================================================
// Audio thread
// =============================================================================

void MidiFilePlayer::prepare (double sampleRate) noexcept
{
    if (sampleRate <= 0.0)
        return;

    const double seconds = static_cast<double> (positionSamples_) / sampleRate_;
    sampleRate_ = sampleRate;
    positionSamples_ = toSamples (seconds);
    repositionToSample (positionSamples_);
}

int64_t MidiFilePlayer::toSamples (double seconds) const noexcept
{
    return static_cast<int64_t> (std::floor (seconds * sampleRate_ + 0.5));
}

int64_t MidiFilePlayer::lengthInSamples() const noexcept
{
    // +1 so that events stamped exactly at the end are still inside [0, length)
    return sequence_ != nullptr ? toSamples (sequence_->lengthSeconds) + 1 : 0;
}

void MidiFilePlayer::repositionToSample (int64_t samplePos) noexcept
{
    if (events_ == nullptr)
    {
        cursor_ = 0;
        return;
    }
    auto it = std::lower_bound (events_->begin(), events_->end(), samplePos,
                                [this] (const SequenceEvent& e, int64_t pos) { return toSamples (e.seconds) < pos; });
    cursor_ = static_cast<int> (it - events_->begin());
}

void MidiFilePlayer::repositionToTick (double tick) noexcept
{
    if (events_ == nullptr)
    {
        cursor_ = 0;
        return;
    }
    auto it = std::lower_bound (events_->begin(), events_->end(), tick,
                                [] (const SequenceEvent& e, double t) { return e.ticks < t; });
    cursor_ = static_cast<int> (it - events_->begin());
}

void MidiFilePlayer::releaseAllNotes (MidiEventBuffer& out, int offset) noexcept
{
    for (int ch = 0; ch < 16; ++ch)
    {
        auto& notes = activeNotes_[static_cast<size_t> (ch)];
        notes.forEach ([&] (int n) { out.add (MidiEvent::noteOff (ch, n, offset, Source::File)); });
        notes.clear();

        if ((pedalDown_ >> ch) & 1u)
            out.add (MidiEvent::controller (ch, 64, 0, offset, Source::File));
    }
    pedalDown_ = 0;
}

void MidiFilePlayer::emit (const SequenceEvent& ev, int offset, MidiEventBuffer& out) noexcept
{
    MidiEvent e;
    const uint8_t bytes[3] = { ev.status, ev.data1, ev.data2 };
    if (! MidiEvent::fromBytes (bytes, 3, offset, Source::File, e))
        return;

    auto& notes = activeNotes_[static_cast<size_t> (e.channel())];
    const auto chBit = static_cast<uint16_t> (1u << e.channel());

    if (e.isNoteOn())
        notes.set (e.note());
    else if (e.isNoteOff())
        notes.reset (e.note());
    else if (e.isSustain())
        pedalDown_ = e.isSustainDown() ? static_cast<uint16_t> (pedalDown_ | chBit)
                                       : static_cast<uint16_t> (pedalDown_ & ~chBit);
    else if (e.isAllNotesOff() || e.isAllSoundOff())
    {
        notes.clear();
        pedalDown_ = static_cast<uint16_t> (pedalDown_ & ~chBit);
    }

    out.add (e);
}

void MidiFilePlayer::process (int numSamples, const HostPosition& host, MidiEventBuffer& out) noexcept
{
    if (numSamples <= 0)
        return;

    // 1. Sequence change
    if (handoff_.update())
    {
        releaseAllNotes (out, 0);
        sequence_ = handoff_.get();
        currentTrack_ = track_.load (std::memory_order_acquire);
        events_ = sequence_ != nullptr ? &sequence_->getEvents (currentTrack_) : nullptr;
        positionSamples_ = 0;
        playing_ = false;
        hostWasPlaying_ = false;
        repositionToSample (0);
    }

    // 2. Track change
    const int track = track_.load (std::memory_order_acquire);
    if (track != currentTrack_)
    {
        releaseAllNotes (out, 0);
        currentTrack_ = track;
        events_ = sequence_ != nullptr ? &sequence_->getEvents (currentTrack_) : nullptr;
        repositionToSample (positionSamples_);
        hostWasPlaying_ = false;   // forces a tick reposition in host-sync mode
    }

    // 3. Seek
    const uint32_t seekCount = seekCounter_.load (std::memory_order_acquire);
    if (seekCount != lastSeekCounter_)
    {
        lastSeekCounter_ = seekCount;
        releaseAllNotes (out, 0);
        positionSamples_ = toSamples (seekTarget_.load (std::memory_order_acquire));
        if (sequence_ != nullptr)
            positionSamples_ = std::min (positionSamples_, std::max<int64_t> (0, lengthInSamples() - 1));
        repositionToSample (positionSamples_);
    }

    const bool canSync = sequence_ != nullptr && sequence_->ticksPerQuarter > 0;
    if (syncToHost_.load (std::memory_order_acquire) && canSync)
        processHostSync (numSamples, host, out);
    else
    {
        if (hostWasPlaying_)
        {
            // switched from host sync to internal: start clean
            releaseAllNotes (out, 0);
            hostWasPlaying_ = false;
            playing_ = false;
        }
        processInternal (numSamples, out);
    }

    reportedPlaying_.store (playing_, std::memory_order_release);
}

void MidiFilePlayer::processInternal (int numSamples, MidiEventBuffer& out) noexcept
{
    const int64_t length = lengthInSamples();
    const bool want = wantPlaying_.load (std::memory_order_acquire);

    if (! want || events_ == nullptr || length <= 1)
    {
        if (playing_)
        {
            releaseAllNotes (out, 0);
            playing_ = false;
        }
        reportedPosition_.store (static_cast<double> (positionSamples_) / sampleRate_, std::memory_order_release);
        return;
    }

    if (! playing_)
    {
        playing_ = true;
        if (positionSamples_ >= length - 1)   // pressing play at the end restarts
        {
            positionSamples_ = 0;
            repositionToSample (0);
        }
    }

    const bool loop = looping_.load (std::memory_order_acquire);
    const int count = numEvents();
    int done = 0;

    for (int guard = 0; done < numSamples && guard < 64; ++guard)
    {
        const int64_t segStart = positionSamples_;
        int64_t segEnd = segStart + (numSamples - done);
        const bool reachesEnd = segEnd >= length;
        if (reachesEnd)
            segEnd = std::max (segStart, length);

        while (cursor_ < count)
        {
            const auto& ev = (*events_)[static_cast<size_t> (cursor_)];
            const int64_t t = toSamples (ev.seconds);
            if (t >= segEnd)
                break;
            if (t >= segStart)
                emit (ev, done + static_cast<int> (t - segStart), out);
            ++cursor_;
        }

        const int segLen = static_cast<int> (segEnd - segStart);

        if (! reachesEnd)
        {
            positionSamples_ = segEnd;
            done = numSamples;
            break;
        }

        const int endOffset = std::min (numSamples - 1, done + segLen);
        releaseAllNotes (out, endOffset);
        done += segLen;

        if (loop)
        {
            positionSamples_ = 0;
            cursor_ = 0;
        }
        else
        {
            positionSamples_ = length - 1;
            playing_ = false;
            wantPlaying_.store (false, std::memory_order_release);
            break;
        }
    }

    reportedPosition_.store (static_cast<double> (positionSamples_) / sampleRate_, std::memory_order_release);
}

void MidiFilePlayer::processHostSync (int numSamples, const HostPosition& host, MidiEventBuffer& out) noexcept
{
    const bool hostPlaying = host.valid && host.playing && host.bpm > 0.0;
    if (! hostPlaying)
    {
        if (playing_)
            releaseAllNotes (out, 0);
        playing_ = false;
        hostWasPlaying_ = false;
        return;
    }

    const double tpq = static_cast<double> (sequence_->ticksPerQuarter);
    const double ticksPerSample = host.bpm / 60.0 / sampleRate_ * tpq;
    const double tickStart = host.ppq * tpq;
    const double tolerance = std::max (8.0 * ticksPerSample, tpq * 0.02);

    if (! hostWasPlaying_ || std::abs (tickStart - expectedTick_) > tolerance)
    {
        releaseAllNotes (out, 0);
        repositionToTick (tickStart);
    }

    playing_ = true;
    hostWasPlaying_ = true;

    const double tickEnd = tickStart + numSamples * ticksPerSample;
    const int count = numEvents();

    while (cursor_ < count)
    {
        const auto& ev = (*events_)[static_cast<size_t> (cursor_)];
        if (ev.ticks >= tickEnd)
            break;
        const int offset = std::clamp (static_cast<int> (std::floor ((ev.ticks - tickStart) / ticksPerSample)), 0, numSamples - 1);
        emit (ev, offset, out);
        ++cursor_;
    }

    expectedTick_ = tickEnd;
    reportedPosition_.store (sequence_->ticksToSeconds (std::max (0.0, tickStart)), std::memory_order_release);
}

} // namespace Midi
