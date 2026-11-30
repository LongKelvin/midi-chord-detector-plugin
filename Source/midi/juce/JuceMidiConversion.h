#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "../MidiEvent.h"

namespace Midi {

/** juce::MidiMessage → MidiEvent. Returns false for non channel-voice messages. RT-safe. */
inline bool toMidiEvent (const juce::MidiMessage& message, int sampleOffset, Source source, MidiEvent& out) noexcept
{
    return MidiEvent::fromBytes (message.getRawData(), message.getRawDataSize(), sampleOffset, source, out);
}

/** Raw MidiBuffer metadata → MidiEvent. RT-safe. */
inline bool toMidiEvent (const juce::MidiMessageMetadata& metadata, Source source, MidiEvent& out) noexcept
{
    return MidiEvent::fromBytes (metadata.data, metadata.numBytes, metadata.samplePosition, source, out);
}

/** Append a MidiEvent to a juce::MidiBuffer (may allocate if the buffer has to grow). */
inline void addToMidiBuffer (juce::MidiBuffer& buffer, const MidiEvent& e)
{
    const juce::uint8 bytes[3] = { e.status, e.data1, e.data2 };
    buffer.addEvent (bytes, e.numBytes(), e.sampleOffset);
}

inline juce::MidiMessage toJuceMessage (const MidiEvent& e)
{
    return e.numBytes() == 2 ? juce::MidiMessage (e.status, e.data1)
                             : juce::MidiMessage (e.status, e.data1, e.data2);
}

} // namespace Midi
