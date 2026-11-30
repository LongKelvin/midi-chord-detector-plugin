#include "MidiFileLoader.h"
#include "../MidiEvent.h"

namespace Midi {

MidiFileLoadResult MidiFileLoader::load (const juce::File& file)
{
    MidiFileLoadResult result;

    if (! file.existsAsFile())
    {
        result.error = "File not found: " + file.getFullPathName();
        return result;
    }
    if (file.getSize() > kMaxFileBytes)
    {
        result.error = "File is too large to be a MIDI file: " + file.getFileName();
        return result;
    }

    juce::FileInputStream stream (file);
    if (! stream.openedOk())
    {
        result.error = "Could not open " + file.getFileName() + ": " + stream.getStatus().getErrorMessage();
        return result;
    }

    return load (stream, file.getFileName());
}

MidiFileLoadResult MidiFileLoader::load (juce::InputStream& stream, const juce::String& name)
{
    MidiFileLoadResult result;

    juce::MidiFile midiFile;
    int fileType = 0;
    if (! midiFile.readFrom (stream, true, &fileType))
    {
        result.error = "Not a valid Standard MIDI File: " + name;
        return result;
    }

    auto seq = std::make_unique<MidiSequence>();
    seq->name = name.toStdString();

    const short timeFormat = midiFile.getTimeFormat();
    seq->ticksPerQuarter = timeFormat > 0 ? timeFormat : 0;

    const int numTracks = midiFile.getNumTracks();
    seq->tracks.resize (static_cast<size_t> (numTracks));
    seq->trackInfo.resize (static_cast<size_t> (numTracks));

    auto isWanted = [] (const juce::MidiMessage& m) {
        const auto* raw = m.getRawData();
        return m.getRawDataSize() >= 2 && raw[0] >= 0x80 && raw[0] < 0xF0;
    };

    // Pass 1 — timestamps are still in ticks.
    double endTicks = 0.0;
    for (int t = 0; t < numTracks; ++t)
    {
        const auto* track = midiFile.getTrack (t);
        auto& events = seq->tracks[static_cast<size_t> (t)];
        events.reserve (static_cast<size_t> (track->getNumEvents()));

        for (const auto* holder : *track)
        {
            const auto& m = holder->message;

            if (m.isTrackNameEvent() && seq->trackInfo[static_cast<size_t> (t)].name.empty())
                seq->trackInfo[static_cast<size_t> (t)].name = m.getTextFromTextMetaEvent().trim().toStdString();

            if (m.isEndOfTrackMetaEvent())
                endTicks = std::max (endTicks, m.getTimeStamp());

            if (! isWanted (m))
                continue;

            MidiEvent e;
            if (! MidiEvent::fromBytes (m.getRawData(), m.getRawDataSize(), 0, Source::File, e))
                continue;

            SequenceEvent se;
            se.ticks  = m.getTimeStamp();
            se.status = e.status;
            se.data1  = e.data1;
            se.data2  = e.data2;
            events.push_back (se);
        }
    }

    // Pass 2 — same iteration order, timestamps converted through the tempo map.
    midiFile.convertTimestampTicksToSeconds();
    double endSeconds = 0.0;
    for (int t = 0; t < numTracks; ++t)
    {
        const auto* track = midiFile.getTrack (t);
        auto& events = seq->tracks[static_cast<size_t> (t)];
        size_t index = 0;

        for (const auto* holder : *track)
        {
            const auto& m = holder->message;
            if (m.isEndOfTrackMetaEvent())
                endSeconds = std::max (endSeconds, m.getTimeStamp());

            if (! isWanted (m))
                continue;

            MidiEvent e;
            if (! MidiEvent::fromBytes (m.getRawData(), m.getRawDataSize(), 0, Source::File, e))
                continue;

            if (index < events.size())
                events[index++].seconds = m.getTimeStamp();
        }
    }

    seq->finalise (endSeconds, endTicks);

    bool anyNotes = false;
    for (const auto& info : seq->trackInfo)
        anyNotes = anyNotes || info.hasNotes();

    if (! anyNotes)
    {
        result.error = "The MIDI file contains no notes: " + name;
        return result;
    }

    result.sequence = std::move (seq);
    return result;
}

} // namespace Midi
