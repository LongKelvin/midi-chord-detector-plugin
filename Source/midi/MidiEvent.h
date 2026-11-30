#pragma once

#include <cstdint>

namespace Midi {

/** Where an event came from. Used for detection filtering and voice/sustain separation. */
enum class Source : uint8_t
{
    Host   = 0,   ///< MIDI delivered by the host/DAW (or the standalone wrapper's device)
    File   = 1,   ///< MIDI file playback
    Device = 2    ///< MIDI device opened directly by the plugin
};

constexpr int kNumSources  = 3;
constexpr int kNumChannels = 16;

/**
 * Compact, JUCE-free MIDI channel-voice event.
 *
 * This is the only event type that crosses module boundaries (MIDI sources,
 * note tracking, sound engine). Only channel-voice messages are represented;
 * SysEx and meta events never enter the pipeline. A note-on with velocity 0
 * is always normalised to a note-off by the factory functions/converters.
 */
struct MidiEvent
{
    int32_t sampleOffset = 0;   ///< position inside the current audio block
    uint8_t status       = 0;   ///< status byte incl. channel (0x80..0xEF)
    uint8_t data1        = 0;
    uint8_t data2        = 0;
    Source  source       = Source::Host;

    // ---------------------------------------------------------------- queries
    constexpr uint8_t type()    const noexcept { return static_cast<uint8_t> (status & 0xF0); }
    constexpr int     channel() const noexcept { return status & 0x0F; }   ///< 0..15

    constexpr bool isNoteOn()  const noexcept { return type() == 0x90 && data2 > 0; }
    constexpr bool isNoteOff() const noexcept { return type() == 0x80 || (type() == 0x90 && data2 == 0); }
    constexpr bool isController() const noexcept { return type() == 0xB0; }
    constexpr bool isController (int cc) const noexcept { return isController() && data1 == cc; }
    constexpr bool isSustain()  const noexcept { return isController (64); }
    constexpr bool isSustainDown() const noexcept { return isSustain() && data2 >= 64; }
    constexpr bool isPitchBend() const noexcept { return type() == 0xE0; }

    /** CC120 (all sound off) or CC123 (all notes off) — also CC121 is *not* included. */
    constexpr bool isAllNotesOff() const noexcept { return isController (123); }
    constexpr bool isAllSoundOff() const noexcept { return isController (120); }

    constexpr int   note()      const noexcept { return data1; }
    constexpr int   velocity()  const noexcept { return data2; }
    constexpr float velocityNormalised() const noexcept { return static_cast<float> (data2) / 127.0f; }

    /** Combined (source, channel) slot index, 0 .. kNumSources*kNumChannels-1. */
    constexpr int slot() const noexcept { return static_cast<int> (source) * kNumChannels + channel(); }

    /** Number of data bytes this event's status implies (1 for program change / channel pressure). */
    constexpr int numBytes() const noexcept
    {
        return (type() == 0xC0 || type() == 0xD0) ? 2 : 3;
    }

    // -------------------------------------------------------------- factories
    static constexpr MidiEvent noteOn (int channel, int note, int velocity, int32_t offset = 0,
                                       Source src = Source::Host) noexcept
    {
        return velocity <= 0 ? noteOff (channel, note, offset, src)
                             : make (static_cast<uint8_t> (0x90 | (channel & 0x0F)), note, velocity, offset, src);
    }

    static constexpr MidiEvent noteOff (int channel, int note, int32_t offset = 0,
                                        Source src = Source::Host) noexcept
    {
        return make (static_cast<uint8_t> (0x80 | (channel & 0x0F)), note, 0, offset, src);
    }

    static constexpr MidiEvent controller (int channel, int cc, int value, int32_t offset = 0,
                                           Source src = Source::Host) noexcept
    {
        return make (static_cast<uint8_t> (0xB0 | (channel & 0x0F)), cc, value, offset, src);
    }

    /**
     * Build from raw bytes. Returns false for anything that is not a
     * channel-voice message. Note-on velocity 0 becomes note-off.
     */
    static bool fromBytes (const uint8_t* bytes, int numBytes, int32_t offset, Source src, MidiEvent& out) noexcept
    {
        if (bytes == nullptr || numBytes < 1)
            return false;

        const uint8_t st = bytes[0];
        if (st < 0x80 || st >= 0xF0)
            return false;

        const uint8_t d1 = numBytes > 1 ? static_cast<uint8_t> (bytes[1] & 0x7F) : 0;
        const uint8_t d2 = numBytes > 2 ? static_cast<uint8_t> (bytes[2] & 0x7F) : 0;

        if ((st & 0xF0) == 0x90 && d2 == 0)
            out = noteOff (st & 0x0F, d1, offset, src);
        else
            out = make (st, d1, d2, offset, src);

        return true;
    }

private:
    static constexpr MidiEvent make (uint8_t st, int d1, int d2, int32_t offset, Source src) noexcept
    {
        MidiEvent e;
        e.sampleOffset = offset;
        e.status = st;
        e.data1  = static_cast<uint8_t> (d1 & 0x7F);
        e.data2  = static_cast<uint8_t> (d2 & 0x7F);
        e.source = src;
        return e;
    }
};

} // namespace Midi
