#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "../chord_detection/detector/ChordDetector.h"
#include <memory>
#include <vector>

/**
 * ChordDisplayComponent — the hero of the window.
 *
 * Shows the detected chord as a lead-sheet chord symbol, a plain-language
 * description ("C major 9 · E in the bass"), and one chip per sounding note
 * coloured by its function in the chord (root / 3rd / 5th / 7th / extension).
 */
class ChordDisplayComponent : public juce::Component
{
public:
    ChordDisplayComponent();
    ~ChordDisplayComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void setMidiActivity (bool active);

    /** Update the displayed chord (UI thread). */
    void setChord (const std::shared_ptr<ChordDetection::ChordCandidate>& chord);

    /** Update the sounding notes (UI thread), ascending MIDI note numbers. */
    void setNotes (const std::vector<int>& notes);

    /** Clear the display. */
    void clearChord();

    /** Show detection score/confidence (technical info). */
    void setDebugMode (bool show);

private:
    std::shared_ptr<ChordDetection::ChordCandidate> currentChord_;
    std::vector<int> notes_;
    juce::String chordNameString_;
    juce::String descriptionString_;
    juce::String alternativesString_;
    juce::String confidenceString_;
    bool midiActivity_ = false;
    int activityHold_ = 0;
    bool showDebugPanel_ = false;

    void updateDisplayStrings();
    void paintChips (juce::Graphics& g, juce::Rectangle<float> area);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChordDisplayComponent)
};
