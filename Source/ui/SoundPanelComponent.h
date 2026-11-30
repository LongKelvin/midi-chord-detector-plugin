#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_gui_basics/juce_gui_basics.h>

class MidiChordDetectorAudioProcessor;

/**
 * SoundPanelComponent — controls for the built-in instrument:
 * on/off, sound (bundled SoundFonts, custom SoundFont, synthesized sounds),
 * SoundFont preset, LOAD SF2 (also drag & drop), volume and reverb, plus a
 * status line (loading / missing file / fallback in use).
 *
 * Parameter controls use APVTS attachments; the SoundFont preset and custom
 * file live in the processor's (non-parameter) state.
 */
class SoundPanelComponent : public juce::Component,
                            public juce::FileDragAndDropTarget,
                            private juce::Timer
{
public:
    explicit SoundPanelComponent (MidiChordDetectorAudioProcessor& processor);
    ~SoundPanelComponent() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray& files) override;
    void fileDragEnter (const juce::StringArray&, int, int) override { dragOver_ = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override              { dragOver_ = false; repaint(); }
    void filesDropped (const juce::StringArray& files, int, int) override;

    static constexpr int kPreferredHeight = 150;

private:
    void timerCallback() override;
    void updatePowerButton();
    void refreshSoundFontControls();
    void chooseSoundFont();
    void loadSoundFile (const juce::File& file);

    MidiChordDetectorAudioProcessor& processor_;

    juce::TextButton powerButton_;
    juce::Label soundLabel_, presetLabel_, volumeLabel_, reverbLabel_, statusLabel_;
    juce::ComboBox soundBox_, presetBox_;
    juce::TextButton loadButton_ { "Load .sf2 / .sfz..." };
    juce::Slider volumeSlider_, reverbSlider_;

    using ButtonAttachment = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAttachment  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using SliderAttachment = juce::AudioProcessorValueTreeState::SliderAttachment;

    std::unique_ptr<ButtonAttachment> powerAttachment_;
    std::unique_ptr<ComboAttachment>  soundAttachment_;
    std::unique_ptr<SliderAttachment> volumeAttachment_, reverbAttachment_;

    std::unique_ptr<juce::FileChooser> fileChooser_;
    int shownSlot_ = -2;
    int shownState_ = -1;
    int shownPresetCount_ = -1;
    bool dragOver_ = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SoundPanelComponent)
};
