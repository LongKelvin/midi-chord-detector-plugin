// ChordDetector.h
// MIDI chord detection engine.
//
// For every sounding pitch class taken as a candidate root, ChordSpeller
// reads the 3rd / 5th / 7th and the remaining tensions and builds a
// lead-sheet symbol (e.g. "13♯11", "m9♭5", "9sus4"); each reading carries a
// cost, inversions cost extra, and the cheapest reading wins.

#pragma once

#include "ChordTypes.h"
#include "ChordCandidate.h"
#include "NoteUtils.h"
#include "ChordSpeller.h"
#include "VoicingAnalyzer.h"
#include "ChordFormatter.h"

#include <vector>
#include <string>
#include <memory>

namespace ChordDetection {

/**
 * Chord detection engine.
 *
 * Thread-safety: NOT thread-safe. Use separate instances per thread or
 * synchronize externally. Allocates — never call from the audio thread.
 *
 * Example usage:
 * @code
 *     ChordDetector detector;
 *     auto result = detector.detectChord({60, 64, 67});  // C major
 *     if (result) {
 *         std::cout << result->chordName << std::endl;
 *     }
 * @endcode
 */
class ChordDetector {
public:
    explicit ChordDetector(bool enableContext = false,
                           SlashChordMode slashMode = SlashChordMode::Auto);
    ~ChordDetector();

    ChordDetector(const ChordDetector&) = delete;
    ChordDetector& operator=(const ChordDetector&) = delete;
    ChordDetector(ChordDetector&&) noexcept = default;
    ChordDetector& operator=(ChordDetector&&) noexcept = default;

    /**
     * Detect chord from MIDI note numbers.
     *
     * @param midiNotes Vector of MIDI note numbers (0-127)
     * @return Detected chord or nullptr if fewer than two pitch classes
     */
    [[nodiscard]] std::shared_ptr<ChordCandidate> detectChord(const std::vector<int>& midiNotes);

    void setSlashChordMode(SlashChordMode mode) noexcept { slashChordMode_ = mode; }
    [[nodiscard]] SlashChordMode getSlashChordMode() const noexcept { return slashChordMode_; }

    void setEnableContext(bool enable) noexcept { enableContext_ = enable; }
    [[nodiscard]] bool isContextEnabled() const noexcept { return enableContext_; }

    /** Parse note string to MIDI number (e.g., "C4" -> 60). @throws std::runtime_error */
    [[nodiscard]] static int parseNoteInput(const std::string& noteStr) {
        return NoteUtils::parseNoteString(noteStr);
    }

    [[nodiscard]] static std::string getNoteName(int pitchClass, bool preferSharp = true) {
        return NoteUtils::getNoteName(pitchClass, preferSharp);
    }

    /** Format detection result for display/logging. */
    [[nodiscard]] std::string formatOutput(const std::shared_ptr<ChordCandidate>& result) const {
        return ChordFormatter::formatDetailed(result);
    }

    void clearHistory() noexcept { chordHistory_.clear(); }

private:
    bool enableContext_;
    SlashChordMode slashChordMode_;
    std::vector<std::shared_ptr<ChordCandidate>> chordHistory_;
};

using OptimizedChordDetector = ChordDetector;

} // namespace ChordDetection
