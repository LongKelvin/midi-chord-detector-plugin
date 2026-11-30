#pragma once

#include "../detector/ChordDetector.h"
#include <bitset>
#include <memory>
#include <vector>

namespace ChordDetection {

/**
 * ChordAnalyzer — snapshot-driven chord analysis (JUCE-free).
 *
 * The single place where "which notes are sounding" is turned into a chord,
 * for every MIDI source (host, device, file). It is fed a 128-bit note set
 * (published by the audio thread's NoteStateTracker) and re-runs detection
 * only when that set or a setting changed.
 *
 * Thread-safety: NOT thread-safe; owned and used by one (non-real-time)
 * thread — the message/UI thread in the plugin. It allocates.
 */
class ChordAnalyzer
{
public:
    explicit ChordAnalyzer (SlashChordMode mode = SlashChordMode::Auto);

    /** Update with the currently sounding notes. Returns true if the notes changed. */
    bool update (const std::bitset<128>& notes);

    /** Detected chord, or nullptr (fewer than minimum notes / no match). */
    [[nodiscard]] std::shared_ptr<ChordCandidate> getChord() const noexcept { return chord_; }

    /** Sounding notes, ascending. */
    [[nodiscard]] const std::vector<int>& getNotes() const noexcept { return notes_; }

    void setSlashChordMode (SlashChordMode mode);
    [[nodiscard]] SlashChordMode getSlashChordMode() const noexcept { return detector_.getSlashChordMode(); }

    /** Minimum distinct MIDI notes before detection runs (clamped to >= 2, like the previous wrapper). */
    void setMinimumNotes (int minNotes);
    [[nodiscard]] int getMinimumNotes() const noexcept { return minimumNotes_; }

    /** Forget notes and chord. */
    void clear();

    /** Detector access (e.g. pattern table for quality lookups). */
    [[nodiscard]] const ChordDetector& getDetector() const noexcept { return detector_; }

private:
    void detect();

    ChordDetector detector_;
    std::bitset<128> mask_;
    std::vector<int> notes_;
    std::shared_ptr<ChordCandidate> chord_;
    int minimumNotes_ = 2;
};

} // namespace ChordDetection
