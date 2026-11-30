#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "ui/ChordDisplayComponent.h"
#include "ui/PianoKeyboardView.h"
#include "ui/NotationComponent.h"
#include "ui/PlayedNotesComponent.h"
#include "ui/SoundPanelComponent.h"
#include "ui/MidiSourcePanelComponent.h"

//==============================================================================
/**
 * MidiChordDetectorAudioProcessorEditor
 *
 * Plugin UI window with modern modular, toggleable workstation sections.
 */
class MidiChordDetectorAudioProcessorEditor : public juce::AudioProcessorEditor,
                                               private juce::Timer
{
public:
    MidiChordDetectorAudioProcessorEditor (MidiChordDetectorAudioProcessor&);
    ~MidiChordDetectorAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    // Timer callback for polling chord updates
    void timerCallback() override;

    // Helper to style buttons in synth-style
    void styleToggle (juce::TextButton& button, bool active);

    // Wires a toolbar toggle to a panel visibility flag
    void setupToggle (juce::TextButton& button, bool& flag, std::function<void (bool)> onChange = nullptr);

    // Reference to processor
    MidiChordDetectorAudioProcessor& audioProcessor;

    // UI components
    ChordDisplayComponent chordDisplay_;
    NotationComponent notation_;
    PlayedNotesComponent playedNotes_;
    PianoKeyboardView pianoKeyboard_;
    SoundPanelComponent soundPanel_;
    MidiSourcePanelComponent sourcePanel_;
    juce::TooltipWindow tooltipWindow_ { this };

    // Toolbar toggle buttons
    juce::TextButton sourceToggle_{ "SOURCES" };
    juce::TextButton soundToggle_{ "SOUND" };
    juce::TextButton keyboardToggle_{ "KEYBOARD" };
    juce::TextButton notationToggle_{ "NOTATION" };
    juce::TextButton playedNotesToggle_{ "MONITOR" };
    juce::TextButton debugToggle_{ "DEBUG" };

    // Toggle States
    bool showSourcePanel_ = true;
    bool showSoundPanel_ = true;
    bool showKeyboard_ = true;
    bool showNotation_ = true;
    bool showPlayedNotes_ = true;
    bool showDebugPanel_ = false;

    std::vector<int> previousNotes_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiChordDetectorAudioProcessorEditor)
};
