#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include "../MidiSequence.h"
#include <memory>

namespace Midi {

struct MidiFileLoadResult
{
    std::unique_ptr<MidiSequence> sequence;   ///< nullptr on failure
    juce::String error;

    bool ok() const noexcept { return sequence != nullptr; }
};

/**
 * Parses Standard MIDI Files (type 0/1/2, PPQ or SMPTE timing) with
 * juce::MidiFile and converts them into an immutable MidiSequence.
 *
 * Keeps only channel-voice events, records both tick and tempo-mapped
 * seconds for each, reads track names, and adds matching note-offs for
 * unterminated notes. NOT real-time safe — call from the message thread.
 */
class MidiFileLoader
{
public:
    static constexpr juce::int64 kMaxFileBytes = 32 * 1024 * 1024;

    static MidiFileLoadResult load (const juce::File& file);
    static MidiFileLoadResult load (juce::InputStream& stream, const juce::String& name);
};

} // namespace Midi
