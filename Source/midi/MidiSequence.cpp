#include "MidiSequence.h"
#include <algorithm>
#include <sstream>

namespace Midi {

namespace {

const char* const kNoteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };

std::string noteName (int note)
{
    return std::string (kNoteNames[note % 12]) + std::to_string (note / 12 - 1);
}

bool earlier (const SequenceEvent& a, const SequenceEvent& b) noexcept
{
    return a.seconds < b.seconds;
}

} // namespace

void MidiSequence::finalise (double endSeconds, double endTicks)
{
    trackInfo.resize (tracks.size());

    lengthSeconds = std::max (0.0, endSeconds);
    lengthTicks   = std::max (0.0, endTicks);

    size_t total = 0;
    for (size_t t = 0; t < tracks.size(); ++t)
    {
        auto& events = tracks[t];
        std::stable_sort (events.begin(), events.end(), earlier);

        auto& info = trackInfo[t];
        if (info.name.empty())
            info.name = "Track " + std::to_string (t + 1);

        info.noteCount = 0;
        info.channelMask = 0;
        info.lowNote = info.highNote = -1;

        for (const auto& e : events)
        {
            if (e.isNoteOn())
            {
                ++info.noteCount;
                info.channelMask = static_cast<uint16_t> (info.channelMask | (1u << e.channel()));
                info.lowNote  = info.lowNote  < 0 ? e.data1 : std::min<int> (info.lowNote,  e.data1);
                info.highNote = info.highNote < 0 ? e.data1 : std::max<int> (info.highNote, e.data1);
            }
        }

        if (! events.empty())
        {
            lengthSeconds = std::max (lengthSeconds, events.back().seconds);
            lengthTicks   = std::max (lengthTicks,   events.back().ticks);
        }
        total += events.size();
    }

    allTracks.clear();
    allTracks.reserve (total);
    for (const auto& events : tracks)
        allTracks.insert (allTracks.end(), events.begin(), events.end());
    std::stable_sort (allTracks.begin(), allTracks.end(), earlier);
}

std::string MidiSequence::describeTrack (int trackIndex) const
{
    if (trackIndex < 0 || trackIndex >= static_cast<int> (trackInfo.size()))
        return "All tracks";

    const auto& info = trackInfo[static_cast<size_t> (trackIndex)];
    std::ostringstream os;
    os << (trackIndex + 1) << ": " << info.name;

    if (! info.hasNotes())
    {
        os << " (no notes)";
        return os.str();
    }

    os << " - " << info.noteCount << " notes, ch ";
    bool first = true;
    for (int c = 0; c < 16; ++c)
        if ((info.channelMask >> c) & 1u)
        {
            os << (first ? "" : ",") << (c + 1);
            first = false;
        }
    os << ", " << noteName (info.lowNote) << "-" << noteName (info.highNote);
    return os.str();
}

double MidiSequence::ticksToSeconds (double ticks) const noexcept
{
    const auto& ev = allTracks;
    if (ev.empty() || ticks <= 0.0)
        return 0.0;

    auto it = std::lower_bound (ev.begin(), ev.end(), ticks,
                                [] (const SequenceEvent& e, double t) { return e.ticks < t; });

    if (it == ev.end())
    {
        const auto& last = ev.back();
        if (lengthTicks > last.ticks)
            return last.seconds + (ticks - last.ticks) / (lengthTicks - last.ticks) * (lengthSeconds - last.seconds);
        return last.seconds;
    }

    if (it == ev.begin())
        return it->ticks > 0.0 ? ticks / it->ticks * it->seconds : it->seconds;

    const auto& b = *it;
    const auto& a = *(it - 1);
    if (b.ticks <= a.ticks)
        return a.seconds;
    return a.seconds + (ticks - a.ticks) / (b.ticks - a.ticks) * (b.seconds - a.seconds);
}

} // namespace Midi
