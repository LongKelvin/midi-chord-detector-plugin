// ChordCandidate.h
// Chord detection result data structure
//
// Contains all information about a detected chord.

#pragma once

#include "ChordTypes.h"
#include <vector>
#include <string>

namespace ChordDetection {

/**
 * Result of chord detection - contains all analysis data.
 * 
 * This structure holds the complete information about a detected chord,
 * including the chord name, root, intervals, confidence, and note data.
 */
struct ChordCandidate {
    // ========================================================================
    // PRIMARY IDENTIFICATION
    // ========================================================================
    
    /// Full display name (e.g., "Cmaj7/E")
    std::string chordName;
    
    /// Root pitch class (0-11, where 0=C)
    int root = 0;
    
    /// Root note name (e.g., "C", "F♯")
    std::string rootName;
    
    /// Human-readable chord type (e.g., "major 7", "dominant 13 #11", "half-diminished 9")
    std::string chordType;

    /// Chord family: major, minor, dominant, diminished, half-diminished,
    /// augmented, suspended, power
    std::string quality;

    // ========================================================================
    // ANALYSIS DATA
    // ========================================================================

    /// Structural chord tones present (root, 3rd/sus, 5th, 7th/6th), semitones above the root
    std::vector<int> pattern;

    /// All sounding intervals above the root (0-11, ascending); parallel to `degrees`
    std::vector<int> intervals;
    
    /// Raw detection score (higher = better match)
    float score = 0.0f;
    
    /// Normalized confidence (0.0 - 1.0)
    float confidence = 0.0f;
    
    /// Other plausible names, best first (e.g. "Am7/C", "Dm9 (rootless)")
    std::vector<std::string> alternatives;

    /// Position description (e.g., "Root Position", "1st Inversion", "Slash/E")
    std::string position;
    
    /// Voicing classification
    VoicingType voicingType = VoicingType::Unknown;
    
    // ========================================================================
    // NOTE INFORMATION
    // ========================================================================
    
    /// Degree label per entry of `intervals` (e.g., "R", "♭3", "5", "♭7", "♯11")
    std::vector<std::string> degrees;
    
    /// Pitch class names for each note (e.g., "C", "E", "G")
    std::vector<std::string> noteNames;
    
    /// Original MIDI note numbers as played
    std::vector<int> noteNumbers;
    
    /// Unique pitch classes (0-11)
    std::vector<int> pitchClasses;
    
    // ========================================================================
    // CONSTRUCTORS
    // ========================================================================
    
    ChordCandidate() = default;
    
    // ========================================================================
    // QUERIES
    // ========================================================================
    
    /// Check if this is a valid detection result
    [[nodiscard]] bool isValid() const noexcept { 
        return confidence > 0.0f && !chordName.empty(); 
    }
    
    /// Check if chord is in root position
    [[nodiscard]] bool isRootPosition() const noexcept {
        return position == "Root Position";
    }
    
    /// Get the bass pitch class (lowest note)
    [[nodiscard]] int getBassPitchClass() const noexcept {
        return pitchClasses.empty() ? 0 : pitchClasses.front();
    }
    
    /// Get number of unique pitch classes
    [[nodiscard]] size_t noteCount() const noexcept {
        return pitchClasses.size();
    }
    
    /// Check if confidence is high (> 80%)
    [[nodiscard]] bool isHighConfidence() const noexcept {
        return confidence > 0.8f;
    }
    
    /// Check if confidence is medium (60-80%)
    [[nodiscard]] bool isMediumConfidence() const noexcept {
        return confidence > 0.6f && confidence <= 0.8f;
    }
    
    /// Check if confidence is low (<= 60%)
    [[nodiscard]] bool isLowConfidence() const noexcept {
        return confidence <= 0.6f;
    }
};

} // namespace ChordDetection
