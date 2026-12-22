// ChordSpeller.h
// Compositional chord spelling: names ANY set of intervals above a root.
//
// Instead of matching against a fixed list of chord patterns, the speller
// reads the interval set the way a musician does:
//
//   1. 3rd     — major 3, minor 3, sus4, sus2 or none
//   2. 5th     — perfect, ♭5, ♯5 or omitted
//   3. 7th/6th — maj7, ♭7, 𝄫7 (dim7), 6 or none
//   4. every remaining note is a tension: ♭9 9 ♯9 11 ♯11 ♭13 13
//
// and builds a lead-sheet symbol from those parts ("13♯11", "m9♭5",
// "9sus4", "maj7♯5", "6/9", "m(add9)" ...). Every combination of extensions
// and alterations gets a correct name, with no table of chords to keep in sync.
//
// Each spelling also carries a cost (lower = more idiomatic reading). The
// detector spells the notes from every candidate root and keeps the cheapest
// reading, adding an inversion cost when the root is not in the bass.
//
// Pure C++17, no JUCE. Not used on the audio thread (allocates strings).

#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace ChordDetection {
namespace ChordSpeller {

enum class Third   : uint8_t { Major, Minor, Sus4, Sus2, None };
enum class Fifth   : uint8_t { Perfect, Flat, Sharp, None };
enum class Seventh : uint8_t { None, Sixth, Major, Minor, Diminished };

/** Interval masks: bit i set = a note i semitones above the root (0..11). */
using IntervalMask = uint16_t;

struct Spelling
{
    /// Symbol after the root, e.g. "" (major triad), "m7♭5", "13♯11", "6/9".
    std::string symbol;

    /// Human-readable type, e.g. "dominant 13 #11", "half-diminished 9".
    std::string description;

    /// Family: major, minor, dominant, diminished, half-diminished, augmented,
    /// suspended, power.
    std::string quality;

    /// Degree label for each semitone above the root ("R", "3", "♭7", "♯11" ...);
    /// empty when that interval is not in the chord.
    std::array<std::string, 12> degree{};

    /// True for structural tones (root, 3rd/sus, 5th, 7th/6th), false for tensions.
    std::array<bool, 12> chordTone{};

    Third   third   = Third::None;
    Fifth   fifth   = Fifth::None;
    Seventh seventh = Seventh::None;

    /// How unusual this reading is (0 = textbook chord). Inversion cost is
    /// added by the caller, not here.
    float cost = 0.0f;
};

/** Spell an interval set above a root. Bit 0 (the root) is assumed present. */
[[nodiscard]] Spelling spell (IntervalMask mask);

/** Rotate a pitch-class mask (bit = pitch class) so `root` becomes bit 0. */
[[nodiscard]] constexpr IntervalMask relativeMask (IntervalMask pitchClassMask, int root) noexcept
{
    const unsigned m = pitchClassMask & 0x0FFFu;
    const unsigned r = static_cast<unsigned> (root) % 12u;
    return static_cast<IntervalMask> (((m >> r) | (m << (12u - r))) & 0x0FFFu);
}

/** Scale-degree number of a degree label ("♭13" → 13, "R" → 1, "𝄫7" → 7). */
[[nodiscard]] int degreeNumber (const std::string& label) noexcept;

} // namespace ChordSpeller
} // namespace ChordDetection
