#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "ui/Theme.h"
#include "ui/ChordDisplayComponent.h"
#include "ui/ChordHistoryComponent.h"
#include "ui/ChordKeyboardComponent.h"
#include "ui/NotationComponent.h"
#include "ui/SoundPanelComponent.h"
#include "ui/MidiSourcePanelComponent.h"
#include "ui/SourceBarComponent.h"
#include "ui/RoutingHelpComponent.h"

//==============================================================================
/**
 * MidiChordDetectorAudioProcessorEditor
 *
 *  ┌ header: title · Listening to [DAW track|Keyboard|MIDI file|All] · Sources Sound View ┐
 *  │ (drawer: Sources or Sound setup, when open)                                          │
 *  │ chord symbol + note chips                      │ grand staff                         │
 *  │ recent chords                                                                         │
 *  └ keyboard ─────────────────────────────────────────────────────────────────────────────┘
 *
 * Setup lives in drawers so the playing view stays uncluttered. View options
 * (staff, keyboard, recent chords, detection details) are in the View menu.
 */
class MidiChordDetectorAudioProcessorEditor : public juce::AudioProcessorEditor,
                                               public juce::FileDragAndDropTarget,
                                               private juce::Timer
{
public:
    explicit MidiChordDetectorAudioProcessorEditor (MidiChordDetectorAudioProcessor&);
    ~MidiChordDetectorAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    enum class Drawer { None, Sources, Sound };

    void timerCallback() override;
    void setDrawer (Drawer d);
    void showViewMenu();
    void updateHeaderButtons();

    MidiChordDetectorAudioProcessor& audioProcessor;
    Theme::LookAndFeel lookAndFeel_;

    ChordDisplayComponent chordDisplay_;
    NotationComponent notation_;
    ChordHistoryComponent history_;
    ChordKeyboardComponent keyboard_;
    SourceBarComponent sourceBar_;
    MidiSourcePanelComponent sourcePanel_;
    SoundPanelComponent soundPanel_;
    RoutingHelpComponent help_;
    juce::TooltipWindow tooltipWindow_ { this, 600 };

    juce::TextButton sourcesButton_ { "Sources" }, soundButton_ { "Sound" }, viewButton_ { "View" };
    juce::HyperlinkButton websiteLink_;
    std::unique_ptr<juce::Drawable> logo_;

    Drawer drawer_ = Drawer::None;
    bool showStaff_ = true, showKeyboard_ = true, showHistory_ = true, showDetails_ = false;

    std::shared_ptr<ChordDetection::ChordCandidate> shownChord_;
    std::vector<int> shownNotes_;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MidiChordDetectorAudioProcessorEditor)
};
