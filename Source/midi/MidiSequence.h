#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace Midi {

/** One channel-voice event of a parsed MIDI file, with both clock domains. */
struct SequenceEvent
{
    double  seconds = 0.0;   ///< tempo-map time from the start of the file
    double  ticks   = 0.0;   ///< musical time (file ticks)
    uint8_t status  = 0;     ///< channel-voice status byte (note-on vel 0 already normalised to note-off)
    uint8_t data1   = 0;
    uint8_t data2   = 0;

    bool isNoteOn()  const noexcept { return (status & 0xF0) == 0x90 && data2 > 0; }
    bool isNoteOff() const noexcept { return (status & 0xF0) == 0x80 || ((status & 0xF0) == 0x90 && data2 == 0); }
    int  channel()   const noexcept { return status & 0x0F; }
};

/** Summary of one track, for the track selector UI. */
struct TrackInfo
{
    std::string name;            ///< track-name meta event, or "Track N"
    int      noteCount   = 0;
    uint16_t channelMask = 0;    ///< bit c set = channel c (0..15) used by notes
    int      lowNote     = -1;   ///< -1 if no notes
    int      highNote    = -1;

    bool hasNotes() const noexcept { return noteCount > 0; }
};

/**
 * Immutable, JUCE-free representation of a loaded MIDI file.
 *
 * Built on the message thread (see juce/MidiFileLoader), finalised with
 * finalise(), then handed to the audio thread through RealtimeHandoff and
 * never modified again.
 */
struct MidiSequence
{
    static constexpr int kAllTracks = -1;

    std::string name;                                   ///< usually the file name
    std::vector<TrackInfo> trackInfo;
    std::vector<std::vector<SequenceEvent>> tracks;     ///< per-track events, time-ordered
    std::vector<SequenceEvent> allTracks;               ///< all tracks merged (stable by time, then track order)
    double lengthSeconds   = 0.0;
    double lengthTicks     = 0.0;
    int    ticksPerQuarter = 0;                         ///< 0 for SMPTE-timed files (host sync unavailable)

    int numTracks() const noexcept { return static_cast<int> (tracks.size()); }

    /** Events for a track index, or the merged list for kAllTracks / out-of-range indices. */
    const std::vector<SequenceEvent>& getEvents (int trackIndex) const noexcept
    {
        if (trackIndex >= 0 && trackIndex < numTracks())
            return tracks[static_cast<size_t> (trackIndex)];
        return allTracks;
    }

    /**
     * Sorts each track by time (stable), fills trackInfo (keeping any names
     * already set), builds allTracks and the lengths. endSeconds/endTicks
     * (e.g. from end-of-track meta events) extend the length if later than
     * the last event.
     */
    void finalise (double endSeconds = 0.0, double endTicks = 0.0);

    /** "3: Piano RH — 412 notes, ch 1, C3–G6" */
    std::string describeTrack (int trackIndex) const;

    /** Approximate tempo-map conversion from ticks to seconds (interpolated between events). */
    double ticksToSeconds (double ticks) const noexcept;
};

} // namespace Midi
